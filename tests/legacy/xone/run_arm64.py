"""Runs the tests of legacy_xone on ARM64 (Linux, page size of the host) without a device: static programs in a container with nothing else in it.

    python run_arm64.py <Windows build folder> <Android arm64 build folder> [test...]

Needs Docker with arm64 emulation, and both builds made. The Windows programs run first and write what the real libraries answer; ARM64 is compared with that.
"""
import concurrent.futures, glob, os, pathlib, shutil, subprocess, sys, tarfile, tempfile, time

TESTS = "app bridge loader combase_windows crt_windows files_windows memory_windows msvcp_windows sync_windows text_time_windows vccorlib_windows recompiled:title recompiled:cxx recompiled:missing".split()
HERE = pathlib.Path(__file__).resolve().parent


def zone(name):
    """Windows takes the time zone from the system in its own functions, and from TZ in the C runtime."""
    west = -time.localtime().tm_gmtoff
    return f"LOCAL{'-' if west < 0 else ''}{abs(west) // 3600}:{abs(west) // 60 % 60:02}" if name == "text_time_windows" else "UTC0"


def tool(name):
    ndk = os.environ.get("ANDROID_NDK_HOME") or sorted(glob.glob(os.path.expandvars(r"%LOCALAPPDATA%\Android\Sdk\ndk\*")))[-1]
    return glob.glob(f"{ndk}/toolchains/llvm/prebuilt/*/bin/{name}*")[0]


def run(*command, **options):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True, errors="replace", **options)
    if done.returncode:
        sys.exit(f"{' '.join(map(str, command))[:400]}\n{(done.stdout + done.stderr)[-4000:]}")
    return done.stdout


def link(arm, out, name):
    """The objects of the CMake build again, without the shared libraries that only exist on a device."""
    folder = arm / "src/legacy/xone"
    objects = sorted((folder / f"tests/CMakeFiles/nue_test_legacy_xone_{name}.dir").rglob("*.o"))
    run(tool("clang++"), "--target=aarch64-linux-android29", "-static", "-Wl,--gc-sections", "-s", "-o", out / name, *objects, folder / "libnue_legacy_xone.a", arm / "libnue.a",
        f"-L{out}", "-landroid", "-llog", "-lEGL", "-lGLESv3", "-lm")


def main():
    windows, arm = (pathlib.Path(p).resolve() for p in sys.argv[1:3])
    tests = sys.argv[3:] or TESTS
    names = sorted({t.split(":")[0] for t in tests})
    with tempfile.TemporaryDirectory() as temporary, concurrent.futures.ThreadPoolExecutor(4) as pool:
        out = pathlib.Path(temporary)
        (out / "recorded").mkdir()
        (out / "tmp").mkdir()
        for library in ("android", "log", "EGL", "GLESv3"):
            run(tool("llvm-ar"), "rc", out / f"lib{library}.a")
        compared = [n for n in names if n.endswith("_windows")]
        for n in compared:                                      # one folder each: the names of their scripts repeat
            (out / "recorded" / n).mkdir()
        list(pool.map(lambda n: run(windows / f"src/legacy/xone/tests/nue_test_legacy_xone_{n}.exe", env={**os.environ, **({} if n == "text_time_windows" else {"TZ": zone(n)}), "NUE_XONE_RECORD": str(out / "recorded" / n)}), compared))
        list(pool.map(lambda n: link(arm, out, n), names))
        shutil.copytree(arm / "src/legacy/xone/tests/title/console", out / "title/console")
        shutil.copytree(HERE / "title", out / "expected")
        with tarfile.open(out / "image.tar", "w") as tar:
            for entry in [*names, "recorded", "title", "expected", "tmp"]:
                tar.add(out / entry, entry, filter=lambda t: (setattr(t, "mode", 0o755), t)[1])
        run("docker", "import", "--platform", "linux/arm64", out / "image.tar", "nue-legacy-xone-tests")
    environment = {"TMPDIR": "/tmp", "NUE_XONE_TITLE_DIR": "/title", "NUE_XONE_EXPECTED": "/expected"}
    failed = []
    for test in tests:
        name, *arguments = test.split(":")
        command = ["docker", "run", "--rm", "--network", "none", "--platform", "linux/arm64", *(x for k, v in {**environment, "TZ": zone(name), "NUE_XONE_RECORDED": f"/recorded/{name}"}.items() for x in ("-e", f"{k}={v}")), "nue-legacy-xone-tests", f"/{name}", *arguments]
        try:
            done = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=300)
            text, code = done.stdout + done.stderr, done.returncode
        except subprocess.TimeoutExpired as e:
            text, code = str(e.stdout), "timeout"
        print(f"== {test}: {'passed' if code == 0 else f'FAILED ({code})'}\n{text[-6000:]}", flush=True)
        if code != 0:
            failed.append(test)
    print("ARM64:", f"failed: {' '.join(failed)}" if failed else f"all {len(tests)} passed")
    return len(failed)


if __name__ == "__main__":
    sys.exit(main())
