# Safe C++ ratchet

Safe C++ (`safec++` / `safecc`, pinned at **0.5.32**) reports tens of thousands of
subset diagnostics on this engine. The CI job therefore **fails a pull request
only when a (file, diagnostic-code) count of unique sites goes up**. Existing
sites are tolerated. Counts may fall freely; when they do, lower the baseline.

Unique site = `file:line:col:code`. Header diagnostics repeat in every
translation unit that includes them, so sites are deduplicated. Comparison is
per `(file, code)` because line numbers move.

`SCX0028` (callee not on the library list) and `SCX0030` (raw pointer passed
to an unchecked library function) share one compare bucket. Safe C++ picks
one code or the other from whether the callee's header is treated as a
trusted library header, and that follows include-path kind rather than the
engine sources.

The baseline covers **project sources** (`engine`, `video`, `audio`, `net`,
`util`, `util_base`, `interface`, `include`, …). Tests, `thirdparty/`,
GoogleTest, generated `ntexture.lexer.c` / `ntexture.parser.c`, and
`thirdparty/zdbsp/main.cpp` (analyzer crash) are excluded.

## Install the toolchain

```bash
tools/safec/install.sh
export PATH="$HOME/.local/bin:$PATH"
```

The official installer unpacks into `~/.safe-c`. `SAFEC_VERSION=safe-c-v0.5.32`
is pinned so results stay stable. SDL3 itself is not installed by this
script: CI builds the version pinned in `src/build_sdl3.sh` (currently
**3.4.2**) through `.github/actions/linux-deps`.

## Configure a build that can be analyzed

Out-of-tree, same as the game, plus compile commands. Tests are not required:

```bash
cd src
mkdir -p build && cd build
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DBUILD_TESTING=OFF \
  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ ..
ninja grammars/ntexture.lexer.c grammars/ntexture.parser.c grammars/ntexture.parser.h
```

`-ferror-limit=0` is required: Clang stops after 20 errors otherwise, and this
tree hits that cap in headers before the `.cpp` body is reached.

The scan also pins `-stdlib=libc++` (Safe C++ already defaults to its own
libc++) and **re-homes SDL3 / SDL3_mixer headers**. Clang treats
`/usr/include` and `/usr/local/include` as system directories even when the
same path is passed with `-I`. A distro or `/usr/local` SDL3 is therefore a
system header, while `src/build_sdl3.sh` into `~/sdl3` is a user `-I`
header. Safe C++ then emits different call-site codes for the same sources
(hundreds of extra `SCX0028` sites when SDL is a system header). Before each
scan the ratchet finds the SDL include root (compile commands, `pkg-config`,
`~/sdl3`, `/usr/local`, `/usr`) and points the analyzer at a copy or symlink
of `SDL3` and `SDL3_mixer` under a non-system temporary directory. The
original SDL `-I` / `-isystem` flags are dropped for that run. Combined with
the `SCX0028`+`SCX0030` bucket, a pull request does not fail because SDL3
lives in a different prefix.

## Commands

Summary output only (raw per-TU logs stay off unless `--keep-logs DIR`):

```bash
python3 tools/safec/safec_ratchet.py selftest
python3 tools/safec/safec_ratchet.py check          # incremental vs origin/main
python3 tools/safec/safec_ratchet.py check --full   # every project TU
python3 tools/safec/safec_ratchet.py scan           # full scan, print totals
python3 tools/safec/safec_ratchet.py baseline       # full scan, rewrite baseline.json
```

`check` exits 0 when counts stay the same or fall, and 1 when any `(file, code)`
count rises. `SCX0028` and `SCX0030` are summed per file before that compare.
A fall prints a reminder to run `baseline`.

On a pull request, CI scans only changed translation units when it can. A
changed header pulls in every TU that includes it; CMake, grammar, or tooling
changes fall back to a full scan.

## CI

`.github/workflows/safec.yml` runs on pull requests that touch C/C++ sources
(and on manual dispatch). The Safe C tarball is cached. If the download fails,
the job warns and does not block. A real count increase fails the job.
