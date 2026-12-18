"""Run the guest critical sections on host threads, with and without cs_fast.

Builds the real src/kernel/kernel_rtl.c and src/platform/win32_compat.c (no
cut, no copy) with tests/cs_fast/test_main.c, then runs it twice: once with
RECOMP_CS_FAST=1, where the shadow table's hit pass reads without its lock
and xbox_cs_try_enter is the dispatcher's first try, and once without. Both
must keep six threads apart on 512 sections while the table is still
filling. The dispatcher half (kernel_bridge.c) is not built here; its change
is a call to xbox_cs_try_enter before the old path. POSIX only (pthreads);
requires GCC on PATH.
"""
import os
import pathlib
import subprocess
import sys
import tempfile

if os.name == "nt":
    print("cs_fast: skipped, POSIX only")
    sys.exit(0)

root = pathlib.Path(__file__).resolve().parents[2]
inc = [f"-I{root / d}" for d in ("include", "src", "src/kernel", "src/platform")]
srcs = [root / "src/kernel/kernel_rtl.c", root / "src/platform/win32_compat.c",
        root / "tests/cs_fast/test_main.c"]

with tempfile.TemporaryDirectory(prefix="cs_fast-") as directory:
    exe = str(pathlib.Path(directory) / "test")
    # -w: the files under test print DWORD with %lu, which is fine on the
    # console and warns here; the test is about locking, not printf.
    subprocess.run(["gcc", "-std=gnu11", "-O2", "-w", "-pthread", *inc,
                    *map(str, srcs), "-o", exe, "-lm"], check=True)
    rc = 0
    for fast in ("1", None):
        env = dict(os.environ)
        env.pop("RECOMP_CS_FAST", None)
        if fast:
            env["RECOMP_CS_FAST"] = fast
        run = subprocess.run([exe], capture_output=True, text=True,
                             timeout=300, env=env)
        print(run.stdout, end="")
        rc |= run.returncode
    sys.exit(rc)
