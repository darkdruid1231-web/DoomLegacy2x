#!/usr/bin/env python3
"""Name inventory: every console cvar, console command, command-line option and FraggleScript
function/variable of Doom Legacy 1x must exist in 2x or be on the allow list with a reason.

  inventory.py extract1x <1x src dir>       print the 1x names ("kind name"), platform dirs excluded
  inventory.py check <2x src dir> [--names FILE] [--allow FILE]
                                            exit 1 if a 1x name is neither in 2x nor allowed

The 1x names are kept in 1x_names.txt so the check needs no 1x checkout.
"""
import os, re, sys

PLATFORM = {"macos", "win32", "djgppdos", "linux_x", "os2"}
CVAR_DECL = re.compile(r"(?:consvar_t|std::array<consvar_t, \d+>)\s+\w+\s*(?:\[[^\]]*\])?\s*=\s*\{(.*?)\n?\}\s*;", re.S)
CVAR_NAME = re.compile(r'\{\s*"([A-Za-z_0-9]+)"\s*,')
COMMAND = re.compile(r'(?:COM_AddCommand|AddCommand)\s*\(\s*"([A-Za-z_0-9]+)"')
OPTION = re.compile(r'"(-[a-z0-9_]+)"')
FS_FUNC = re.compile(r'new_function\s*\(\s*"([A-Za-z_0-9]+)"')
FS_VAR = re.compile(r'add_game_(?:int|mobj|string|fixed)\s*\(\s*"([A-Za-z_0-9]+)"')


def sources(root, exts, skip_dirs=()):
    for d, dirs, files in os.walk(root):
        dirs[:] = [x for x in dirs if x not in skip_dirs]
        for f in files:
            if f.endswith(exts):
                yield os.path.join(d, f)


def text(p):
    with open(p, errors="replace") as f:
        return f.read()


def cvars(t):
    out = set()
    for m in CVAR_DECL.finditer(t):
        body = "{" + m.group(1)
        out.update(CVAR_NAME.findall(body))
    return out


def extract(root, is2x):
    skip = {"tests", "build", "thirdparty"} if is2x else PLATFORM
    exts = (".c", ".cpp", ".h") if not is2x else (".cpp", ".c", ".h")
    names = set()
    for p in sources(root, exts, skip):
        t = text(p)
        for n in cvars(t):
            names.add(("cvar", n))
        for n in COMMAND.findall(t):
            names.add(("command", n))
        for n in OPTION.findall(t):
            names.add(("option", n))
        for n in FS_FUNC.findall(t):
            names.add(("fs_function", n))
        for n in FS_VAR.findall(t):
            names.add(("fs_variable", n))
    return names


def main(argv):
    here = os.path.dirname(os.path.abspath(__file__))
    if argv[1] == "extract1x":
        for k, n in sorted(extract(argv[2], False)):
            print(k, n)
        return 0
    if argv[1] != "check":
        print(__doc__)
        return 2
    root = argv[2]
    names_file = os.path.join(here, "1x_names.txt")
    allow_file = os.path.join(here, "allow.txt")
    for i, a in enumerate(argv):
        if a == "--names":
            names_file = argv[i + 1]
        if a == "--allow":
            allow_file = argv[i + 1]
    want = [tuple(l.split()) for l in open(names_file) if l.strip()]
    allow = {}
    for l in open(allow_file):
        l = l.strip()
        if not l or l.startswith("#"):
            continue
        body, _, why = l.partition("#")
        k, n = body.split()[:2]
        allow[(k, n)] = why.strip()
    have = extract(root, True)
    legacy = set(re.findall(r'"([A-Za-z_0-9]+)"', text(os.path.join(root, 'util', 'command.cpp'))))
    missing = []
    for k, n in want:
        if (k, n) in have or (k, n) in allow:
            continue
        # a 1x cvar the 2x console accepts through the alias and ignore tables in util/command.cpp
        if k == "cvar" and n in legacy:
            continue
        missing.append((k, n))
    stale = [a for a in allow if a in have]
    if stale:
        print("allow list entries that 2x now has (remove them):", ", ".join("%s %s" % a for a in sorted(stale)))
    if missing:
        print("1x names with no 2x equivalent and no allow-list entry (%d):" % len(missing))
        for k, n in missing:
            print("  %s %s" % (k, n))
        return 1
    print("inventory ok: %d 1x names, %d allowed deviations" % (len(want), len(allow)))
    return 0


sys.exit(main(sys.argv))
