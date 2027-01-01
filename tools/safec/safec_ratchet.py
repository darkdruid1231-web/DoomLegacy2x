#!/usr/bin/env python3
"""Safe C / Safe C++ diagnostic ratchet for Doom Legacy 2.x.

Analysis only. Existing unique sites are tolerated; a pull request fails only
when a (file, diagnostic-code) count of unique sites goes up.

Unique site = file:line:col:code. Headers repeat per translation unit, so sites
are deduplicated. Counts are compared per (file, code) because line numbers move.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

PINNED_VERSION = "0.5.32"
SAFEC_TAG = "safe-c-v0.5.32"

DROP_FLAGS = {
    "-c",
    "-fpermissive",  # GCC-only; Safe C's Clang rejects or ignores it
}
SOURCE_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx"}
HEADER_EXTS = {".h", ".hh", ".hpp", ".hxx"}
FULL_SCAN_NAMES = {
    "CMakeLists.txt",
    "ntexture.lexer.flex",
    "ntexture.parser.y",
}

# Project sources only. Tests, thirdparty, GoogleTest, and generated grammars
# stay out of the baseline (see README).
PROJECT_TOPS = {
    "engine",
    "video",
    "audio",
    "net",
    "util",
    "util_base",
    "interface",
    "include",
    "include_stubs",
    "grammars",
    "tnl",
    "lnet",
}
SKIP_TU_SUBSTR = (
    "/_deps/googletest",
    "/googletest/",
    "/tests/",
    "/thirdparty/",
    "ntexture.lexer.c",
    "ntexture.parser.c",
    "/thirdparty/zdbsp/main.cpp",
)

DIAG_RE = re.compile(
    r"^(?P<file>.*?):(?P<line>\d+):(?P<col>\d+): "
    r"(?P<kind>fatal error|error|warning): "
    r"(?P<msg>.*?)(?: \[(?P<code>SCX?\d+)\])?\s*$"
)
CODE_RE = re.compile(r"\[(SCX?\d+)\]")
VERSION_RE = re.compile(r"Safe C ([0-9][0-9.]*)")

# Safe C++ reports a call as SCX0028 (callee not on the library list) or
# SCX0030 (raw pointer passed to an unchecked library function) depending on
# whether the callee's declaration is treated as a trusted library header.
# That classification follows include-path kind (user -I vs system / -isystem),
# so the same source can swap codes across machines. Compare them as one bucket.
CODE_BUCKETS = {
    "SCX0028": "SCX0028+SCX0030",
    "SCX0030": "SCX0028+SCX0030",
}
INCLUDE_FLAGS_JOINED = ("-I", "-isystem", "-iquote", "-idirafter")
INCLUDE_FLAGS_SEPARATE = {"-I", "-isystem", "-iquote", "-idirafter"}
SDL_STAGE_DIRNAME = "safec-ratchet-sdl-user-include"

# Filled by prepare_sdl_user_includes() before a scan.
_SDL_SCAN: dict | None = None

REPO_ROOT = Path(__file__).resolve().parents[2]
SRC_ROOT = REPO_ROOT / "src"
DEFAULT_BUILD = SRC_ROOT / "build"
DEFAULT_BASELINE = Path(__file__).resolve().parent / "baseline.json"
TOOL_DIR = Path(__file__).resolve().parent


def eprint(*args: object) -> None:
    print(*args, file=sys.stderr, flush=True)


def safec_version() -> str | None:
    try:
        proc = subprocess.run(
            ["safec++", "--version"],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            check=False,
        )
    except FileNotFoundError:
        return None
    m = VERSION_RE.search(proc.stdout or "")
    return m.group(1) if m else None


def classify_source(path: str) -> str:
    return "c" if path.lower().endswith(".c") else "cxx"


def _norm_include(path: str) -> str:
    try:
        return str(Path(path).resolve())
    except OSError:
        return os.path.abspath(path)


def sdl_root_from_dir(path: str | Path) -> Path | None:
    """Return the include root that holds SDL3/SDL.h, if this path is one."""
    raw = Path(path)
    try:
        resolved = raw.resolve()
    except OSError:
        resolved = raw
    if (resolved / "SDL3" / "SDL.h").is_file():
        return resolved
    if resolved.name == "SDL3" and (resolved / "SDL.h").is_file():
        return resolved.parent
    return None


def iter_include_dirs(args: list[str]) -> list[str]:
    dirs: list[str] = []
    skip_next = False
    for i, a in enumerate(args):
        if skip_next:
            dirs.append(a)
            skip_next = False
            continue
        if a in INCLUDE_FLAGS_SEPARATE:
            skip_next = True
            continue
        for pfx in INCLUDE_FLAGS_JOINED:
            if a.startswith(pfx) and a != pfx:
                dirs.append(a[len(pfx) :])
                break
    return dirs


def find_sdl_include_root(entries: list[dict] | None = None) -> Path | None:
    candidates: list[str] = []
    if entries:
        for entry in entries[:12]:
            candidates.extend(iter_include_dirs(shlex.split(entry["command"])))
    pkg = os.environ.get("PKG_CONFIG_PATH", "")
    try:
        proc = subprocess.run(
            ["pkg-config", "--variable=includedir", "sdl3"],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            check=False,
        )
        if proc.returncode == 0 and proc.stdout.strip():
            candidates.append(proc.stdout.strip())
    except FileNotFoundError:
        pass
    home = Path.home()
    candidates.extend(
        [
            str(home / "sdl3" / "include"),
            "/usr/local/include",
            "/usr/include",
        ]
    )
    if pkg:
        for part in pkg.split(os.pathsep):
            pc = Path(part)
            candidates.append(str(pc.parent.parent / "include"))
    seen: set[str] = set()
    for cand in candidates:
        if not cand or cand in seen:
            continue
        seen.add(cand)
        root = sdl_root_from_dir(cand)
        if root is not None:
            return root
    return None


def stage_sdl_user_includes(root: Path) -> Path:
    """Expose SDL3 headers from a directory Clang will not treat as a system path.

    Headers found under /usr/include or /usr/local/include are system headers
    even when the same directory is also passed with -I. Safe C++ then treats
    SDL calls as library calls. Staging the same headers under a non-system
    -I path keeps that classification stable.
    """
    staging = Path(tempfile.gettempdir()) / SDL_STAGE_DIRNAME
    staging.mkdir(parents=True, exist_ok=True)
    for name in ("SDL3", "SDL3_mixer"):
        src = root / name
        if not src.is_dir():
            continue
        dst = staging / name
        try:
            src_res = src.resolve()
        except OSError:
            src_res = src
        if dst.is_symlink():
            try:
                if dst.resolve() == src_res:
                    continue
            except OSError:
                pass
            dst.unlink()
        elif dst.exists():
            if dst.is_dir():
                shutil.rmtree(dst)
            else:
                dst.unlink()
        try:
            dst.symlink_to(src_res, target_is_directory=True)
        except OSError:
            shutil.copytree(src_res, dst)
    return staging


def prepare_sdl_user_includes(entries: list[dict]) -> dict | None:
    global _SDL_SCAN
    root = find_sdl_include_root(entries)
    if root is None:
        _SDL_SCAN = None
        eprint("SDL3 headers not found; scanning with the build's include flags")
        return None
    staging = stage_sdl_user_includes(root)
    drop = {_norm_include(str(root)), _norm_include(str(staging))}
    sdl3 = root / "SDL3"
    mixer = root / "SDL3_mixer"
    if sdl3.is_dir():
        drop.add(_norm_include(str(sdl3)))
    if mixer.is_dir():
        drop.add(_norm_include(str(mixer)))
    _SDL_SCAN = {
        "root": str(root),
        "staged": str(staging),
        "drop": drop,
    }
    eprint(f"SDL3 includes: {root} staged as user headers in {staging}")
    return _SDL_SCAN


def _is_dropped_sdl_include(path: str) -> bool:
    if not _SDL_SCAN:
        return False
    return _norm_include(path) in _SDL_SCAN["drop"]


def rewrite_command(entry: dict, extra: list[str]) -> list[str]:
    args = shlex.split(entry["command"])
    src = entry["file"]
    tool = "safecc" if classify_source(src) == "c" else "safec++"
    out: list[str] = [tool]
    if _SDL_SCAN:
        out.append("-I" + _SDL_SCAN["staged"])
    skip_next = False
    skip_include_value = False
    for i, a in enumerate(args):
        if i == 0:
            continue
        if skip_next:
            skip_next = False
            continue
        if skip_include_value:
            skip_include_value = False
            continue
        if a == "-o":
            skip_next = True
            continue
        if a in DROP_FLAGS:
            continue
        if a == src or os.path.abspath(a) == os.path.abspath(src):
            continue
        if a in INCLUDE_FLAGS_SEPARATE:
            nxt = args[i + 1] if i + 1 < len(args) else ""
            if nxt and _is_dropped_sdl_include(nxt):
                skip_include_value = True
                continue
        dropped = False
        for pfx in INCLUDE_FLAGS_JOINED:
            if a.startswith(pfx) and a != pfx and _is_dropped_sdl_include(a[len(pfx) :]):
                dropped = True
                break
        if dropped:
            continue
        out.append(a)
    out.extend(extra)
    out.append(src)
    return out


def skip_tu(path: str) -> bool:
    norm = path.replace("\\", "/")
    return any(s in norm for s in SKIP_TU_SUBSTR)


def rel_to_repo(path: str, cwd: str | None = None) -> str | None:
    raw = Path(path)
    candidates = []
    if raw.is_absolute():
        candidates.append(raw)
    else:
        if cwd:
            candidates.append(Path(cwd) / raw)
        candidates.append(REPO_ROOT / raw)
        candidates.append(SRC_ROOT / raw)
        candidates.append(Path.cwd() / raw)
    for cand in candidates:
        try:
            resolved = cand.resolve()
        except OSError:
            resolved = cand
        try:
            return resolved.relative_to(REPO_ROOT).as_posix()
        except ValueError:
            continue
    return None


def is_project_file(rel: str) -> bool:
    if not rel.startswith("src/"):
        return False
    rest = rel[4:]
    top = rest.split("/", 1)[0]
    if top not in PROJECT_TOPS:
        return False
    name = Path(rel).name
    if name in {"ntexture.lexer.c", "ntexture.parser.c"}:
        return False
    return Path(rel).suffix.lower() in SOURCE_EXTS or top in PROJECT_TOPS


def load_compile_commands(build_dir: Path) -> list[dict]:
    path = build_dir / "compile_commands.json"
    if not path.is_file():
        raise SystemExit(
            f"missing {path}\n"
            "configure with: cmake -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON "
            "-DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF .."
        )
    entries = json.loads(path.read_text())
    seen: set[tuple[str, str]] = set()
    unique: list[dict] = []
    for e in entries:
        src = e["file"]
        if skip_tu(src):
            continue
        rel = rel_to_repo(src)
        if rel is None or not is_project_file(rel):
            continue
        key = (os.path.abspath(src), e["command"])
        if key in seen:
            continue
        seen.add(key)
        unique.append(e)
    # One command per source file is enough for analysis.
    by_file: dict[str, dict] = {}
    for e in unique:
        by_file.setdefault(os.path.abspath(e["file"]), e)
    return list(by_file.values())


def parse_diagnostics(text: str) -> list[dict]:
    diags = []
    for line in text.splitlines():
        m = DIAG_RE.match(line)
        if not m:
            continue
        kind = m.group("kind")
        if kind == "warning":
            continue
        msg = m.group("msg")
        code = m.group("code")
        if not code:
            cm = CODE_RE.search(msg)
            code = cm.group(1) if cm else "(none)"
            if code != "(none)":
                msg = CODE_RE.sub("", msg).strip()
        diags.append(
            {
                "file": m.group("file"),
                "line": int(m.group("line")),
                "col": int(m.group("col")),
                "kind": kind,
                "msg": msg,
                "code": code,
            }
        )
    return diags


def run_one(entry: dict, extra: list[str], timeout: int) -> dict:
    src = entry["file"]
    cmd = rewrite_command(entry, extra)
    t0 = time.time()
    try:
        proc = subprocess.run(
            cmd,
            cwd=entry["directory"],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=timeout,
            text=True,
            errors="replace",
        )
        elapsed = time.time() - t0
        text = proc.stdout or ""
        rc = proc.returncode
        status = "ok" if rc == 0 else "diagnostics"
    except subprocess.TimeoutExpired as e:
        elapsed = time.time() - t0
        text = (e.stdout or "") + f"\nTIMEOUT after {timeout}s\n"
        rc = 124
        status = "timeout"
    except Exception as e:
        elapsed = time.time() - t0
        text = f"RUNNER ERROR: {e}\n"
        rc = 125
        status = "runner_error"
    crashed = (
        status in {"timeout", "runner_error"}
        or "failed due to signal" in text
        or "PLEASE submit a bug report" in text
        or rc not in (0, 1)
    )
    return {
        "file": src,
        "rel": rel_to_repo(src) or src,
        "cwd": entry["directory"],
        "exit": rc,
        "status": "crash" if crashed else status,
        "elapsed_s": round(elapsed, 3),
        "crashed": crashed,
        "output": text,
        "cmd": cmd,
    }


def scan_entries(
    entries: list[dict], jobs: int, timeout: int, keep_dir: Path | None
) -> tuple[list[dict], dict]:
    extra = [
        "-fsyntax-only",
        "-fsafe-c-bounds=proven",
        "-ferror-limit=0",
        "-fno-color-diagnostics",
        "-stdlib=libc++",
    ]
    prepare_sdl_user_includes(entries)
    results: list[dict] = []
    t0 = time.time()
    with ThreadPoolExecutor(max_workers=max(1, jobs)) as pool:
        futs = {pool.submit(run_one, e, extra, timeout): e for e in entries}
        done = 0
        for fut in as_completed(futs):
            rec = fut.result()
            results.append(rec)
            done += 1
            if done % 25 == 0 or done == len(entries):
                eprint(
                    f"[{done}/{len(entries)}] last={rec['rel']} "
                    f"exit={rec['exit']} {rec['elapsed_s']}s"
                )
    if keep_dir is not None:
        keep_dir.mkdir(parents=True, exist_ok=True)
        slim = []
        for rec in results:
            log_name = rec["rel"].replace("/", "_") + ".log"
            (keep_dir / log_name).write_text(rec["output"], encoding="utf-8", errors="replace")
            slim.append({k: rec[k] for k in rec if k != "output"})
        (keep_dir / "tu_results.json").write_text(json.dumps(slim, indent=2))
    stats = {
        "elapsed_s": round(time.time() - t0, 3),
        "tu_count": len(results),
        "crashes": [r["rel"] for r in results if r["crashed"]],
    }
    return results, stats


def unique_sites(results: list[dict]) -> dict[tuple[str, int, int, str], dict]:
    sites: dict[tuple[str, int, int, str], dict] = {}
    for rec in results:
        cwd = rec.get("cwd")
        for d in parse_diagnostics(rec["output"]):
            rel = rel_to_repo(d["file"], cwd)
            if rel is None or not is_project_file(rel):
                continue
            key = (rel, d["line"], d["col"], d["code"])
            if key not in sites:
                sites[key] = {
                    "file": rel,
                    "line": d["line"],
                    "col": d["col"],
                    "code": d["code"],
                    "msg": d["msg"],
                }
    return sites


def counts_from_sites(
    sites: dict[tuple[str, int, int, str], dict],
    files: set[str] | None = None,
) -> dict[str, dict[str, int]]:
    counts: dict[str, dict[str, int]] = defaultdict(lambda: defaultdict(int))
    for (rel, _line, _col, code), _diag in sites.items():
        if files is not None and rel not in files:
            continue
        counts[rel][code] += 1
    return {f: dict(sorted(codes.items())) for f, codes in sorted(counts.items())}


def total_sites(counts: dict[str, dict[str, int]]) -> int:
    return sum(n for codes in counts.values() for n in codes.values())


def load_baseline(path: Path) -> dict:
    if not path.is_file():
        raise SystemExit(f"missing baseline {path}")
    data = json.loads(path.read_text())
    if data.get("safec_version") != PINNED_VERSION:
        raise SystemExit(
            f"baseline Safe C version {data.get('safec_version')} "
            f"!= pinned {PINNED_VERSION}"
        )
    return data


def write_baseline(path: Path, counts: dict[str, dict[str, int]], extra: dict) -> None:
    payload = {
        "safec_version": PINNED_VERSION,
        "safec_tag": SAFEC_TAG,
        "scope": "project sources (tests, thirdparty, generated grammars excluded)",
        "unique_site": "file:line:col:code",
        "compare": "per-file unique-site counts; SCX0028 and SCX0030 share one bucket",
        "unique_sites": total_sites(counts),
        "files": counts,
        **extra,
    }
    path.write_text(json.dumps(payload, indent=2, sort_keys=False) + "\n")


def gcc_deps(entry: dict) -> set[str]:
    args = shlex.split(entry["command"])
    src = entry["file"]
    out = [args[0]]
    skip_next = False
    for i, a in enumerate(args):
        if i == 0:
            continue
        if skip_next:
            skip_next = False
            continue
        if a == "-o":
            skip_next = True
            continue
        if a in {"-c", "-MD", "-MMD", "-MP", "-MG"}:
            continue
        if a in {"-MF", "-MT", "-MQ"}:
            skip_next = True
            continue
        if a == src or os.path.abspath(a) == os.path.abspath(src):
            continue
        out.append(a)
    out.extend(["-MM", src])
    try:
        proc = subprocess.run(
            out,
            cwd=entry["directory"],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            errors="replace",
            timeout=60,
        )
    except (subprocess.TimeoutExpired, FileNotFoundError):
        return set()
    text = (proc.stdout or "").replace("\\\n", " ")
    deps: set[str] = set()
    if ":" not in text:
        return deps
    _, rest = text.split(":", 1)
    for tok in rest.split():
        rel = rel_to_repo(tok)
        if rel:
            deps.add(rel)
        else:
            deps.add(tok)
    return deps


def git_changed(base: str | None) -> list[str] | None:
    def run(args: list[str]) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            args,
            cwd=REPO_ROOT,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )

    if run(["git", "rev-parse", "--is-inside-work-tree"]).returncode != 0:
        return None
    names: set[str] = set()
    if base:
        probe = run(["git", "rev-parse", "--verify", base])
        if probe.returncode != 0:
            return None
        diff = run(["git", "diff", "--name-only", f"{base}...HEAD"])
        if diff.returncode != 0:
            diff = run(["git", "diff", "--name-only", base])
        if diff.returncode == 0:
            names.update(p for p in diff.stdout.splitlines() if p)
    work = run(["git", "diff", "--name-only", "HEAD"])
    if work.returncode == 0:
        names.update(p for p in work.stdout.splitlines() if p)
    staged = run(["git", "diff", "--name-only", "--cached"])
    if staged.returncode == 0:
        names.update(p for p in staged.stdout.splitlines() if p)
    untracked = run(["git", "ls-files", "--others", "--exclude-standard"])
    if untracked.returncode == 0:
        names.update(p for p in untracked.stdout.splitlines() if p)
    return sorted(names)


def needs_full_scan(changed: list[str] | None) -> bool:
    if changed is None:
        return True
    for p in changed:
        name = Path(p).name
        if name in FULL_SCAN_NAMES or p.endswith("/CMakeLists.txt"):
            return True
        if p.startswith("tools/safec/") and name != "baseline.json" and name != "README.md":
            return True
        if p.startswith(".github/workflows/safec"):
            return True
        if p.startswith("src/") and Path(p).suffix.lower() in {".flex", ".y", ".yy"}:
            return True
    return False


def select_tus(
    entries: list[dict],
    changed: list[str] | None,
    full: bool,
) -> tuple[list[dict], str, set[str] | None]:
    """Return (entries to scan, mode, files whose counts are fully observed).

    files=None means every project file from a full scan.
    """
    if full or changed is None or needs_full_scan(changed):
        return entries, "full", None

    src_changed = [
        p
        for p in changed
        if p.startswith("src/") and Path(p).suffix.lower() in SOURCE_EXTS
    ]
    if not src_changed:
        # Tooling docs or baseline-only: still need a full scan so a lowered
        # baseline cannot hide existing counts.
        if any(p.startswith("tools/safec/") for p in (changed or [])):
            return entries, "full", None
        return [], "skip", set()

    headers = {p for p in src_changed if Path(p).suffix.lower() in HEADER_EXTS}
    sources = {p for p in src_changed if Path(p).suffix.lower() not in HEADER_EXTS}

    by_rel = {}
    for e in entries:
        rel = rel_to_repo(e["file"])
        if rel:
            by_rel[rel] = e

    selected: dict[str, dict] = {}
    for rel in sources:
        if rel in by_rel:
            selected[rel] = by_rel[rel]

    fully: set[str] = set(sources)

    if headers:
        eprint(f"header change: mapping includes for {len(headers)} header(s)")
        includers: dict[str, set[str]] = defaultdict(set)
        for e in entries:
            rel = rel_to_repo(e["file"])
            if not rel:
                continue
            deps = gcc_deps(e)
            for d in deps:
                if d in headers:
                    includers[d].add(rel)

        unmatched = [h for h in headers if not includers[h]]
        if unmatched:
            eprint(
                "could not map includers for "
                + ", ".join(unmatched)
                + "; falling back to full scan"
            )
            return entries, "full", None

        affected: set[str] = set()
        for h in headers:
            affected.update(includers[h])
            fully.add(h)
        for rel in affected:
            if rel in by_rel:
                selected[rel] = by_rel[rel]
                fully.add(rel)
        # A header is fully observed only when every including TU is scanned.
        for h in headers:
            if not includers[h].issubset(selected):
                fully.discard(h)

        if len(selected) > max(40, int(0.6 * len(entries))):
            eprint(
                f"{len(selected)} TUs affected by header changes; falling back to full scan"
            )
            return entries, "full", None

    if not selected:
        # Deleted sources, or a header nothing includes: compare those files
        # at count zero rather than rescanning the world when we can.
        deleted = {p for p in src_changed if p not in by_rel}
        if deleted and deleted == set(src_changed):
            return [], "incremental", deleted
        return entries, "full", None

    # Observe a header when every TU that includes it was scanned. That
    # catches a macro in a changed .cpp that alters a private header.
    header_includers: dict[str, set[str]] = defaultdict(set)
    scanned = set(selected)
    for e in entries:
        rel = rel_to_repo(e["file"])
        if not rel:
            continue
        for d in gcc_deps(e):
            if d.startswith("src/") and Path(d).suffix.lower() in HEADER_EXTS:
                header_includers[d].add(rel)
    for header, tus in header_includers.items():
        if tus and tus.issubset(scanned):
            fully.add(header)

    return list(selected.values()), "incremental", fully


def bucket_code(code: str) -> str:
    return CODE_BUCKETS.get(code, code)


def bucket_file_counts(codes: dict[str, int]) -> dict[str, int]:
    out: dict[str, int] = defaultdict(int)
    for code, n in codes.items():
        out[bucket_code(code)] += int(n)
    return dict(out)


def compare_counts(
    baseline_files: dict[str, dict[str, int]],
    current_files: dict[str, dict[str, int]],
    observed: set[str] | None,
) -> tuple[list[dict], list[dict]]:
    increases: list[dict] = []
    decreases: list[dict] = []
    files = set(baseline_files) | set(current_files)
    if observed is not None:
        files &= observed
        # New files start at zero even if the baseline has never seen them.
        files |= {f for f in current_files if f not in baseline_files and (observed is None or f in observed)}
    for f in sorted(files):
        base_codes = bucket_file_counts(baseline_files.get(f, {}))
        cur_codes = bucket_file_counts(current_files.get(f, {}))
        for code in sorted(set(base_codes) | set(cur_codes)):
            b = int(base_codes.get(code, 0))
            c = int(cur_codes.get(code, 0))
            if c > b:
                increases.append(
                    {"file": f, "code": code, "baseline": b, "current": c, "delta": c - b}
                )
            elif c < b:
                decreases.append(
                    {"file": f, "code": code, "baseline": b, "current": c, "delta": c - b}
                )
    return increases, decreases


def examples_for(
    sites: dict[tuple[str, int, int, str], dict],
    increases: list[dict],
    limit_per: int = 3,
) -> list[str]:
    lines = []
    by_fc: dict[tuple[str, str], list[dict]] = defaultdict(list)
    for diag in sites.values():
        by_fc[(diag["file"], diag["code"])].append(diag)
    for inc in increases:
        codes = (
            ["SCX0028", "SCX0030"]
            if inc["code"] == "SCX0028+SCX0030"
            else [inc["code"]]
        )
        rows = []
        for code in codes:
            rows.extend(by_fc.get((inc["file"], code), []))
        rows = sorted(rows, key=lambda d: (d["line"], d["col"]))
        chosen = rows[:limit_per]
        # Counts ignore line numbers, so also show the last sites: a newly
        # added index often lands at the end of the file.
        for d in rows[-limit_per:]:
            if d not in chosen:
                chosen.append(d)
        for d in chosen:
            msg = d["msg"]
            if len(msg) > 100:
                msg = msg[:97] + "..."
            lines.append(f"  {d['file']}:{d['line']}:{d['col']} {d['code']} {msg}")
    return lines


def print_table(rows: list[dict], title: str) -> None:
    print(title)
    print(f"{'file':<48} {'code':<10} {'base':>6} {'now':>6} {'delta':>6}")
    for r in rows:
        print(
            f"{r['file']:<48} {r['code']:<10} {r['baseline']:>6} "
            f"{r['current']:>6} {r['delta']:>+6}"
        )


def require_toolchain() -> None:
    ver = safec_version()
    if ver is None:
        raise SystemExit(
            "safec++ not on PATH. Install the pinned toolchain:\n"
            "  tools/safec/install.sh"
        )
    if ver != PINNED_VERSION:
        raise SystemExit(
            f"Safe C {ver} is on PATH; this ratchet is pinned to {PINNED_VERSION}.\n"
            "  SAFEC_VERSION=safe-c-v0.5.32 tools/safec/install.sh"
        )


def cmd_scan_or_baseline(args: argparse.Namespace, write: bool) -> int:
    require_toolchain()
    entries = load_compile_commands(Path(args.build_dir))
    if args.limit:
        entries = entries[: args.limit]
    keep = Path(args.keep_logs) if args.keep_logs else None
    eprint(f"scanning {len(entries)} project TUs with Safe C {PINNED_VERSION}")
    results, stats = scan_entries(entries, args.jobs, args.timeout, keep)
    if stats["crashes"]:
        eprint("analyzer failed on: " + ", ".join(stats["crashes"]))
        return 2
    sites = unique_sites(results)
    counts = counts_from_sites(sites)
    eprint(
        f"done tus={stats['tu_count']} elapsed={stats['elapsed_s']}s "
        f"unique_sites={total_sites(counts)} files={len(counts)}"
    )
    if write:
        write_baseline(
            Path(args.baseline),
            counts,
            {
                "tu_count": stats["tu_count"],
                "elapsed_s": stats["elapsed_s"],
            },
        )
        print(
            f"wrote {args.baseline} unique_sites={total_sites(counts)} "
            f"files={len(counts)} tus={stats['tu_count']}"
        )
    else:
        print(
            f"unique_sites={total_sites(counts)} files={len(counts)} "
            f"tus={stats['tu_count']} elapsed={stats['elapsed_s']}s"
        )
    return 0


def cmd_check(args: argparse.Namespace) -> int:
    require_toolchain()
    baseline = load_baseline(Path(args.baseline))
    entries = load_compile_commands(Path(args.build_dir))
    changed = None if args.full else git_changed(args.base)
    selected, mode, observed = select_tus(entries, changed, args.full)
    if mode == "skip":
        print("Safe C++ ratchet: no C/C++ sources changed; skip")
        return 0
    eprint(
        f"Safe C++ ratchet mode={mode} tus={len(selected)}/{len(entries)} "
        f"base={args.base or '-'}"
    )
    keep = Path(args.keep_logs) if args.keep_logs else None
    results, stats = scan_entries(selected, args.jobs, args.timeout, keep)
    if stats["crashes"]:
        eprint("analyzer failed on: " + ", ".join(stats["crashes"]))
        return 2
    sites = unique_sites(results)
    current = counts_from_sites(sites, observed)
    increases, decreases = compare_counts(baseline.get("files", {}), current, observed)

    scanned_total = total_sites(current)
    print(
        f"Safe C++ {PINNED_VERSION} ratchet  mode={mode}  "
        f"tus={stats['tu_count']}  elapsed={stats['elapsed_s']}s"
    )
    print(
        f"observed unique sites={scanned_total}  "
        f"baseline unique sites={baseline.get('unique_sites')}  "
        f"increases={len(increases)}  decreases={len(decreases)}"
    )

    if decreases and not increases:
        print_table(decreases, "counts went down (allowed):")
        print(
            "Lower the committed baseline so later increases stay visible:\n"
            "  python3 tools/safec/safec_ratchet.py baseline"
        )
    elif decreases:
        print_table(decreases, "counts went down in some files:")

    if increases:
        print_table(increases, "FAIL: Safe C++ diagnostics increased")
        print("examples of current sites for those file/code pairs:")
        for line in examples_for(sites, increases):
            print(line)
        print(
            "Fix the new diagnostics, or if they are pre-existing on this "
            "branch after a toolchain pin bump, regenerate the baseline."
        )
        return 1

    print("PASS: no Safe C++ diagnostic counts increased")
    return 0


def cmd_selftest() -> int:
    # Unique-site dedupe, count compare, new files at zero, line shifts ignored.
    a = str(SRC_ROOT / "engine" / "m_cheat.cpp")
    h = str(SRC_ROOT / "include" / "doomdef.h")
    sites = unique_sites(
        [
            {
                "output": (
                    f"{a}:10:3: error: raw index [SCX0036]\n"
                    f"{h}:4:1: error: mutable global [SCX0024]\n"
                )
            },
            {
                "output": (
                    f"{a}:10:3: error: raw index [SCX0036]\n"
                    f"{h}:4:1: error: mutable global [SCX0024]\n"
                    f"{a}:20:5: error: raw index [SCX0036]\n"
                    f"{SRC_ROOT / 'tests' / 'unit' / 'x.cpp'}:1:1: error: skip [SCX0036]\n"
                )
            },
        ]
    )
    counts = counts_from_sites(sites)
    rel_a = "src/engine/m_cheat.cpp"
    rel_h = "src/include/doomdef.h"
    assert counts[rel_a]["SCX0036"] == 2, counts
    assert counts[rel_h]["SCX0024"] == 1, counts
    assert "src/tests/unit/x.cpp" not in counts

    baseline = {rel_a: {"SCX0036": 2}, rel_h: {"SCX0024": 1}}
    # Line numbers moved, counts unchanged.
    shifted = {rel_a: {"SCX0036": 2}, rel_h: {"SCX0024": 1}}
    inc, dec = compare_counts(baseline, shifted, None)
    assert not inc and not dec

    higher = {rel_a: {"SCX0036": 3}, rel_h: {"SCX0024": 1}}
    inc, dec = compare_counts(baseline, higher, None)
    assert inc and inc[0]["delta"] == 1

    lower = {rel_a: {"SCX0036": 1}, rel_h: {"SCX0024": 1}}
    inc, dec = compare_counts(baseline, lower, None)
    assert not inc and dec

    new_file = dict(baseline)
    new_file["src/engine/new.cpp"] = {"SCX0036": 1}
    inc, dec = compare_counts(baseline, new_file, None)
    assert inc and inc[0]["file"] == "src/engine/new.cpp" and inc[0]["baseline"] == 0

    # Incremental: unobserved header decrease must not count.
    partial = {rel_a: {"SCX0036": 2}}
    inc, dec = compare_counts(baseline, partial, {rel_a})
    assert not inc and not dec

    # SCX0028 / SCX0030 swaps are the same call classified two ways.
    swap_base = {rel_a: {"SCX0028": 4, "SCX0030": 3, "SCX0036": 2}}
    swapped = {rel_a: {"SCX0028": 6, "SCX0030": 1, "SCX0036": 2}}
    inc, dec = compare_counts(swap_base, swapped, None)
    assert not inc and not dec, (inc, dec)
    combined_up = {rel_a: {"SCX0028": 5, "SCX0030": 3, "SCX0036": 2}}
    inc, dec = compare_counts(swap_base, combined_up, None)
    assert inc and inc[0]["code"] == "SCX0028+SCX0030" and inc[0]["delta"] == 1

    # Staging keeps SDL headers on a non-system -I path.
    sdl_root = find_sdl_include_root()
    if sdl_root is not None:
        staged = stage_sdl_user_includes(sdl_root)
        assert (staged / "SDL3" / "SDL.h").is_file()
        fake = {
            "command": f"g++ -I{sdl_root} -c src.cpp",
            "file": str(SRC_ROOT / "engine" / "m_cheat.cpp"),
        }
        prepare_sdl_user_includes([fake])
        rewritten = rewrite_command(fake, [])
        assert any(
            a == "-I" + str(staged) or a.startswith("-I" + str(staged))
            for a in rewritten
        ), rewritten
        assert f"-I{sdl_root}" not in rewritten

    print("selftest ok")
    return 0


def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)

    def add_common(p: argparse.ArgumentParser) -> None:
        p.add_argument("--build-dir", default=str(DEFAULT_BUILD))
        p.add_argument("--baseline", default=str(DEFAULT_BASELINE))
        p.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
        p.add_argument("--timeout", type=int, default=180)
        p.add_argument("--keep-logs", default="", help="directory for per-TU logs")
        p.add_argument("--limit", type=int, default=0)

    p_check = sub.add_parser("check", help="scan and compare to the baseline")
    add_common(p_check)
    p_check.add_argument("--full", action="store_true", help="scan every project TU")
    p_check.add_argument(
        "--base",
        default=os.environ.get("SAFEC_BASE", "origin/main"),
        help="git ref to diff against for incremental scans",
    )

    p_base = sub.add_parser("baseline", help="full scan and rewrite baseline.json")
    add_common(p_base)

    p_scan = sub.add_parser("scan", help="full scan; print totals only")
    add_common(p_scan)

    sub.add_parser("selftest", help="unit-test the ratchet compare logic")
    return ap


def main() -> int:
    args = build_parser().parse_args()
    if args.cmd == "selftest":
        return cmd_selftest()
    if args.cmd == "baseline":
        return cmd_scan_or_baseline(args, write=True)
    if args.cmd == "scan":
        return cmd_scan_or_baseline(args, write=False)
    if args.cmd == "check":
        return cmd_check(args)
    raise SystemExit(f"unknown command {args.cmd}")


if __name__ == "__main__":
    sys.exit(main())
