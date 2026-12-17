"""Compile the Switch clock floor's decision and drive it without a console.

Takes clock_floor_decide from port/switch/jsrf_switch.c, verbatim (it calls
no libnx), and checks it raises only domains below the floor, never touches
an unreadable one, and stands down on the fourth apply inside a minute.
Requires GCC on PATH.
"""
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[2]
src = (root / "port/switch/jsrf_switch.c").read_text(encoding="utf-8")
start = src.index("typedef struct {\n    u64 apply_tick[3];")
end = src.index("/* ---- end clock_floor_decide ---- */")
source = ("#include <stdint.h>\n#include <stdio.h>\n"
          "typedef uint32_t u32;\ntypedef uint64_t u64;\n"
          + src[start:end]
          + (root / "tests/clock_floor/test_main.c").read_text(encoding="utf-8"))

with tempfile.TemporaryDirectory(prefix="clock_floor-") as directory:
    exe = str(pathlib.Path(directory) / "test.exe")
    subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-x", "c", "-", "-o", exe],
                   cwd=root, input=source, text=True, check=True)
    run = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    print(run.stdout + run.stderr, end="")
    sys.exit(run.returncode)
