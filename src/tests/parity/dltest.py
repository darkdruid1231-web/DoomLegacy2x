"""What the test scripts share: finding the game, running it, and reading what it wrote.

The scripts run wherever Python does (Linux, macOS, Windows).  A test that lacks an input
(a WAD, a reference build, a tool) exits 77, which CTest shows as skipped.
"""
import atexit
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SKIP = 77
_running = []
os.environ["LEGACY_LOGDIR"] = "."  # stdout.txt and stderr.txt where the test starts the game


def skip(message="skipped"):
    print(message)
    sys.exit(SKIP)


def fail(message):
    print("FAIL: " + message)
    sys.exit(1)


def arg(number, default=None):
    """Command line argument <number> (1 is the first); the default when absent or empty."""
    if len(sys.argv) > number and sys.argv[number] != "":
        return sys.argv[number]
    if default is None:
        print("usage: see the top of " + os.path.basename(sys.argv[0]))
        sys.exit(2)
    return default


def exe(build_dir):
    """The game in a build directory."""
    path = os.path.join(os.path.abspath(build_dir), "doomlegacy")
    return path + ".exe" if os.name == "nt" else path


def copy_program(build_dir, to):
    """The game and what it needs to start, without legacy.wad, into another directory."""
    shutil.copy(exe(build_dir), to)
    for name in os.listdir(build_dir):  # the game as a library, and what a Windows build keeps beside itself
        if name.startswith("doomlegacy-game.") or name.lower().endswith(".dll"):
            shutil.copy(os.path.join(build_dir, name), to)


def one_window(build_dir):
    """Does this build keep its window when the game changes (DL_ENGINE_LIBRARY)?"""
    return any(name.startswith("doomlegacy-game.") for name in os.listdir(build_dir))


def legacy_wad(build_dir):
    return os.path.join(os.path.abspath(build_dir), "legacy.wad")


def need_game(iwad, build_dir, message="skipped: no IWAD or binary"):
    """Skip unless the IWAD, the game and its legacy.wad are there.  Returns absolute paths."""
    if not (os.path.isfile(iwad) and os.path.isfile(exe(build_dir)) and os.path.isfile(legacy_wad(build_dir))):
        skip(message)
    return os.path.abspath(iwad), os.path.abspath(build_dir)


def environment(home=None, headless=True, **extra):
    """The environment for a copy of the game: its own home, and no real screen or sound."""
    env = dict(os.environ)
    if home:
        env["HOME"] = home
    if headless:
        env["SDL_VIDEODRIVER"] = "dummy"
        env["SDL_AUDIODRIVER"] = "dummy"
        env.setdefault("XDG_RUNTIME_DIR", tempfile.gettempdir())
    env.update({key: str(value) for key, value in extra.items()})
    return env


# A build that runs slower (with sanitizers) gets more time: cmake -DTEST_TIME_FACTOR=3.
SLOW = float(os.environ.get("DL_TEST_SLOW", "1"))


class Game:
    """A program running in the background.  It is killed when its time is up, or with the test."""

    def __init__(self, argv, cwd=None, log=None, limit=None, env=None):
        self.deadline = None if limit is None else time.monotonic() + limit * SLOW
        argv = list(argv)
        if "-opengl" in argv and "+gr_redraw" not in argv:
            argv += ["+gr_redraw", "0"]  # without a graphics chip it takes some 20 seconds for each start
        out = open(log, "wb") if log else subprocess.DEVNULL
        try:
            self.proc = subprocess.Popen([str(a) for a in argv], cwd=cwd, env=env,
                                         stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)
        finally:
            if log:
                out.close()
        _running.append(self)

    def alive(self):
        return self.proc.poll() is None

    def wait(self):
        """The exit code; 124 (as timeout(1) says it) when the time ran out."""
        left = None if self.deadline is None else max(0.0, self.deadline - time.monotonic())
        try:
            return self.proc.wait(left)
        except subprocess.TimeoutExpired:
            self.stop()
            return 124

    def stop(self, hard=False):
        if self.alive():
            if hard:
                self.proc.kill()
            else:
                self.proc.terminate()
        try:
            self.proc.wait(10)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()


@atexit.register
def stop_all():
    for game in _running:
        game.stop()


def run(argv, cwd=None, log=None, limit=None, env=None):
    """Run to the end and return the exit code (124: out of time)."""
    return Game(argv, cwd, log, limit, env).wait()


def output(argv, cwd=None, limit=None, env=None):
    """Run to the end and return (exit code, what it printed)."""
    try:
        done = subprocess.run([str(a) for a in argv], cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              timeout=None if limit is None else limit * SLOW)
    except subprocess.TimeoutExpired as late:
        return 124, (late.stdout or b"").decode("latin-1")
    return done.returncode, done.stdout.decode("latin-1")


def script(name, *args):
    """The command that runs another script of this directory."""
    return [sys.executable, os.path.join(HERE, name)] + [str(a) for a in args]


def keep_logs(path, root):
    """Copy what the programs printed (not the big state dumps) to a directory of this test's own
    under <root>, for CI to save when tests fail."""
    name = "_".join([os.path.splitext(os.path.basename(sys.argv[0]))[0],
                     os.path.basename(sys.argv[-1]), os.environ.get("DL_TEST_PORT", "")])

    def big(folder, files):
        return [f for f in files if not os.path.isdir(os.path.join(folder, f))
                and not (f.endswith(".log") or f in ("stdout.txt", "stderr.txt"))]

    shutil.copytree(path, os.path.join(root, name), ignore=big, dirs_exist_ok=True)


def workdir(keep=None):
    """A temporary directory that goes away with the test.

    <keep> names a directory to use and leave behind instead.  DL_TEST_LOGS=DIR keeps a copy
    of everything the test wrote."""
    if keep:
        os.makedirs(keep, exist_ok=True)
        return os.path.abspath(keep)
    path = tempfile.mkdtemp()

    def clean():
        stop_all()
        if os.environ.get("DL_TEST_LOGS"):
            shutil.copytree(path, os.environ["DL_TEST_LOGS"], dirs_exist_ok=True)
        if os.environ.get("DL_TEST_LOG_DIR"):
            keep_logs(path, os.environ["DL_TEST_LOG_DIR"])
        shutil.rmtree(path, ignore_errors=True)

    atexit.register(clean)
    return path


def read(*paths):
    """The text of the files that exist, one after the other."""
    text = ""
    for path in paths:
        try:
            with open(path, encoding="latin-1") as f:
                text += f.read()
        except OSError:
            pass
    return text


def lines(*paths):
    return read(*paths).splitlines()


def write(path, data):
    with open(path, "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode("latin-1"))


def tail(path, count=15):
    for line in lines(path)[-count:]:
        print(line)


def blocks(path):
    """A state dump as one string per tic: its T line and the M lines after it."""
    found = []
    for line in lines(path):
        if line.startswith("T "):
            found.append([line])
        elif line.startswith("M ") and found:
            found[-1].append(line)
    return ["".join(x + "\n" for x in block) for block in found]


def wad(path, lumps):
    """Write a PWAD holding the lumps given as (name, text or bytes)."""
    data, directory, offset = b"", b"", 12
    for name, text in lumps:
        body = text if isinstance(text, bytes) else text.encode("latin-1")
        directory += offset.to_bytes(4, "little") + len(body).to_bytes(4, "little") + name.encode().ljust(8, b"\0")
        data += body
        offset += len(body)
    write(path, b"PWAD" + len(lumps).to_bytes(4, "little") + offset.to_bytes(4, "little") + data + directory)
