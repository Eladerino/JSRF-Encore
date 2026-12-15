#!/usr/bin/env bash
# build.sh -- build JSRF Encore, the JSRF Unleashed Switch fork, end to end.
#
# Runs on the build machine inside WSL2 (Ubuntu). The disc dump and
# the generated C never leave that machine: the generated code is
# derived from SEGA's binary, and the fork's design keeps it local,
# exactly like upstream. Only logs are meant to be shared back.
#
# Usage:
#   tools/switch/build.sh /path/to/game.iso
#   tools/switch/build.sh /path/to/extracted-game-folder   (has default.xbe)
#
# The input image may be a bare XISO, a redump image, or a full-disc
# dump: tools.xiso probes the partition bases itself.
#
# Knobs (environment):
#   FORK_DIR   where the fork source lives (default: the checkout
#              this script is in)
#   FORK_URL   git URL to clone when FORK_DIR does not exist
#   WORK_DIR   scratch + output (default: ~/jsrf-switch-build)
#   JOBS       parallel compile jobs (default: 4; the generated code
#              is over a million lines, and each translation unit is
#              large -- 4 is a safe number for 32 GB)
#   DEKO3D=OFF  use the previous GLES renderer instead (default: ON)
#   SKIP_TOOLCHAIN=1   do not touch devkitPro (already installed)
#   SKIP_RECOMP=1      reuse port/recomp/gen from an earlier run (after a
#                      source change outside the generated code; regenerating
#                      touches every generated file and recompiles them all)
#   JSRF_ICON=path     a 256x256 baseline JPEG to embed as the .nro's
#                      icon in the homebrew menu. Kept outside the repo
#                      on purpose: the icon ships inside the .nro, so
#                      releases use devkitPro's default icon.
#   JSRF_VERSION=...   the version string compiled into the .nro (shown
#                      in game and answered by --version). Unset means
#                      the release tag this tree is at (git describe).
#                      Set it to stamp a build whose version differs
#                      from the tree's tag, e.g. JSRF_VERSION=0.5.3-switch.
#   JSRF_GEN_OPT=...   compile options added for the generated code only,
#                      after devkitPro's own (-O2): JSRF_GEN_OPT=-O3 to try
#                      the wider optimisation on the game's code. Unset
#                      means none, every time: it is not remembered from
#                      an earlier build. Changing it recompiles all of the
#                      generated code (SKIP_RECOMP=1 still applies).
#   RELEASE=1  also make jsrf-encore-<tag>.zip (in EXPORT_DIR, else
#              WORK_DIR): the .nro, a fresh options.txt at the release
#              defaults, READ-ME-FIRST.txt, an empty game/ folder and the
#              license texts (LICENSE, NOTICE, LICENSES/) under
#              switch/jsrf-encore/, for a GitHub release. Build with
#              the release tag checked out.
#   EXPORT_DIR  a folder the finished .nro is also copied to, for dragging
#              onto the SD card (default under WSL: Switch Ports\JSRF\jsrf-unleashed-switch
#              in your Windows profile; "none" turns it off). Only the .nro
#              is replaced there; options.txt (written once, with every
#              option) and anything else kept there stays put.
#
# Output: $WORK_DIR/dist/switch/jsrf-encore/ ready to copy to the
# SD card, plus $WORK_DIR/dist/debug/ with the .elf and linker map
# (keep them: crash addresses resolve against them), and full logs in
# $WORK_DIR/logs/.
set -euo pipefail

FORK_DIR="${FORK_DIR:-}"
FORK_URL="${FORK_URL:-}"
WORK_DIR="${WORK_DIR:-$HOME/jsrf-switch-build}"
JOBS="${JOBS:-4}"
DEKO3D="${DEKO3D:-ON}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

say()  { printf '\n== %s\n' "$*"; }
die()  { printf '\nERROR: %s\n' "$*" >&2; exit 1; }

[ $# -ge 1 ] || die "usage: $0 /path/to/game.iso | /path/to/game-folder"
INPUT="$1"
[ -e "$INPUT" ] || die "input not found: $INPUT"

mkdir -p "$WORK_DIR/logs"
LOG="$WORK_DIR/logs/build-$(date +%Y%m%d-%H%M%S).log"
exec > >(tee -a "$LOG") 2>&1
say "log: $LOG"

grep -qi microsoft /proc/version 2>/dev/null || \
    echo "note: this does not look like WSL2; the script assumes Ubuntu/apt."

# ---------------------------------------------------------------- toolchain
if [ "${SKIP_TOOLCHAIN:-0}" != "1" ] && [ ! -d /opt/devkitpro/devkitA64 ]; then
    say "installing devkitPro (Switch toolchain)"
    # The official apt route (apt.devkitpro.org/install-devkitpro-pacman),
    # with the two repairs this setup needed on a clean machine: the
    # pacman.conf that dpkg leaves as .dpkg-new, and an explicit GPG dir
    # for pacman-key.
    if [ ! -f /usr/share/keyrings/devkitpro-pub.gpg ] && \
       [ ! -f /usr/share/keyring/devkitpro-pub.gpg ]; then
        sudo mkdir -p /usr/share/keyrings
        wget -q -U "dkp apt" -O /tmp/devkitpro-pub.gpg \
            https://apt.devkitpro.org/devkitpro-pub.gpg
        sudo cp /tmp/devkitpro-pub.gpg /usr/share/keyrings/devkitpro-pub.gpg
    fi
    if [ ! -f /etc/apt/sources.list.d/devkitpro.list ]; then
        echo "deb [signed-by=/usr/share/keyrings/devkitpro-pub.gpg] https://apt.devkitpro.org stable main" \
            | sudo tee /etc/apt/sources.list.d/devkitpro.list >/dev/null
    fi
    sudo apt-get update
    sudo apt-get install -y devkitpro-pacman || true
    DKP=/opt/devkitpro/pacman
    [ -f "$DKP/etc/pacman.conf" ] || \
        sudo cp "$DKP/etc/pacman.conf.dpkg-new" "$DKP/etc/pacman.conf"
    GPGDIR="$DKP/etc/pacman.d/gnupg"
    sudo mkdir -p "$GPGDIR"
    sudo sed -i 's|^#GPGDir.*|GPGDir      = /opt/devkitpro/pacman/etc/pacman.d/gnupg/|' \
        "$DKP/etc/pacman.conf"
    sudo "$DKP/bin/pacman-key" --gpgdir "$GPGDIR" --init || true
    sudo "$DKP/bin/pacman-key" --gpgdir "$GPGDIR" --populate devkitpro
    sudo "$DKP/bin/pacman" -Sy --noconfirm
    sudo "$DKP/bin/pacman" -S --noconfirm switch-dev switch-sdl2 switch-mesa
fi
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITA64="$DEVKITPRO/devkitA64"
[ -x "$DEVKITA64/bin/aarch64-none-elf-gcc" ] || \
    die "devkitA64 not found under $DEVKITPRO (set SKIP_TOOLCHAIN=0 or install it)"
say "toolchain: $("$DEVKITA64/bin/aarch64-none-elf-gcc" --version | head -1)"

# ---------------------------------------------------------------- fork source
if [ -z "$FORK_DIR" ]; then
    FORK_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
fi
if [ ! -d "$FORK_DIR" ]; then
    [ -n "$FORK_URL" ] || die "no fork at $FORK_DIR and FORK_URL is unset. Unzip the fork beside this script as ./fork, or set FORK_URL."
    say "cloning fork from $FORK_URL"
    git clone "$FORK_URL" "$FORK_DIR"
fi
[ -f "$FORK_DIR/port/CMakeLists.txt" ] || die "$FORK_DIR does not look like the fork (no port/CMakeLists.txt)"
say "fork: $FORK_DIR"

# ---------------------------------------------------------------- game files
GAME_FILES="$WORK_DIR/game_files"
mkdir -p "$GAME_FILES"
cd "$FORK_DIR"
if [ ! -f .venv/bin/activate ]; then
    say "python venv + capstone"
    python3 -m venv .venv
fi
# shellcheck disable=SC1091
. .venv/bin/activate
pip install -q capstone

if [ -f "$INPUT" ]; then
    say "extracting default.xbe from image"
    python3 -m tools.xiso get "$INPUT" default.xbe -o "$GAME_FILES/" \
        || die "could not extract default.xbe -- not an Xbox disc image this tool reads?"
    say "extracting full game folder for the SD card"
    python3 -m tools.xiso unpack "$INPUT" -o "$WORK_DIR/game_extracted/" \
        || die "full unpack failed"
elif [ -d "$INPUT" ]; then
    [ -f "$INPUT/default.xbe" ] || die "$INPUT has no default.xbe"
    cp "$INPUT/default.xbe" "$GAME_FILES/default.xbe"
    rm -rf "$WORK_DIR/game_extracted"
    cp -r "$INPUT" "$WORK_DIR/game_extracted"
else
    die "input is neither a file nor a folder: $INPUT"
fi
[ -f "$GAME_FILES/default.xbe" ] || die "no default.xbe after extraction"

# ---------------------------------------------------------------- recompilation
if [ "${SKIP_RECOMP:-0}" = "1" ] && [ -d port/recomp/gen ]; then
say "reusing port/recomp/gen (SKIP_RECOMP=1)"
# The generated code compiles against its own copy of the runtime header,
# which the recompiler refreshes from templates/runtime on every run. A
# reused gen/ would keep an old copy, so refresh it here the same way: the
# generated .c files are unchanged, only how they are compiled.
if ! cmp -s templates/runtime/recomp_types.h port/recomp/gen/recomp_types.h; then
    cp templates/runtime/recomp_types.h port/recomp/gen/recomp_types.h
    say "refreshed port/recomp/gen/recomp_types.h from templates/runtime (all generated code recompiles)"
fi
else
say "recompiling (a few minutes; the count at the end is the verdict)"
# The pipeline reads game_files/ relative to the fork root in upstream's
# recipe; point it at the copy we just made.
mkdir -p game_files
cp "$GAME_FILES/default.xbe" game_files/default.xbe
python3 -m tools.xbe_parser game_files/default.xbe --json game_files/default_analysis.json
python3 -m tools.disasm       game_files/default.xbe
python3 -m tools.func_id      game_files/default.xbe
python3 -m tools.abi_analysis game_files/default.xbe
RECOMP_OUT="$(python3 -m tools.recomp game_files/default.xbe --all --split 1000 \
    --back-edge-yield --exclude-manual port/recomp_manual.c \
    --gen-dir port/recomp/gen 2>&1 | tee "$WORK_DIR/logs/recomp.log")"
echo "$RECOMP_OUT" | tail -3
if echo "$RECOMP_OUT" | grep -q "9315/9324 functions (0 failed)"; then
    say "recompilation matches the expected standalone-US build exactly"
else
    die "recompilation count differs from 9315/9324 (0 failed). This is the signature of a different disc build (PAL, JP, or the Sega GT 2002 combo). The fork runs the standalone US build only -- see the log at $WORK_DIR/logs/recomp.log"
fi
fi

# ---------------------------------------------------------------- fp_locals (FP-VALUES; default ON in this tree)
# Apply skeammer's x87-stack-in-locals pass (tools/regen pass 5) on top of
# the standard chain (passes 1-3, already present in port/recomp/gen when
# SKIP_RECOMP=1 reuses it), immediately before the engine build. The pass
# requires the chained gen (its docstring: inline_leaves must run first),
# so the block fires only when the build reuses a prepared gen
# (SKIP_RECOMP=1) -- the route every shipped and candidate build takes; a
# from-scratch pass leaves the gen untouched for the chain. Unset or 1 is
# on; JSRF_FP_LOCALS=0 turns the conversion off.
if [ "${SKIP_RECOMP:-0}" = "1" ] && [ "${JSRF_FP_LOCALS:-1}" != "0" ]; then
    say "fp_locals: applying jsrf_fp_locals.py --apply to port/recomp/gen (JSRF_FP_LOCALS=0 skips)"
    python3 tools/regen/jsrf_fp_locals.py port/recomp/gen --apply > "$WORK_DIR/logs/fp_locals-apply.log" 2>&1
    head -2 "$WORK_DIR/logs/fp_locals-apply.log"
    echo "fp_locals: converted-mark count in gen: $(grep -h 'x87 stack in locals' port/recomp/gen/recomp_0*.c | wc -l)"
fi

# ---------------------------------------------------------------- engine build
say "building the Switch engine (-j$JOBS)"
cmake -S port -B "$WORK_DIR/build-switch" \
    -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/Switch.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DXBOXRECOMP_DEKO3D="$DEKO3D" \
    -DJSRF_GEN_OPT="${JSRF_GEN_OPT:--O2}" \
    -DJSRF_GEN_OPT_O3_TUS="${JSRF_GEN_OPT_O3_TUS:-recomp_0000 recomp_0001 recomp_0002 recomp_0003 recomp_0004 recomp_0005 recomp_0006 recomp_0007 recomp_0009 recomp_dispatch recomp_stubs_unresolved recomp_tables_none}" \
    -DJSRF_GUEST_REGS="${JSRF_GUEST_REGS:-ON}" \
    -DJSRF_PGO_GENERATE="${JSRF_PGO_GENERATE:-OFF}" \
    -DJSRF_PGO_USE="${JSRF_PGO_USE:-OFF}" \
    ${JSRF_VERSION:+-DJSRF_VERSION="$JSRF_VERSION"} \
    ${JSRF_ICON:+-DJSRF_ICON="$JSRF_ICON"}
cmake --build "$WORK_DIR/build-switch" -j"$JOBS"

NRO="$(find "$WORK_DIR/build-switch" -name '*.nro' | head -1)"
ELF="$(find "$WORK_DIR/build-switch" -name 'jsrf_recomp.elf' -type f | head -1)"
MAP="$(find "$WORK_DIR/build-switch" -name 'jsrf_recomp.map' | head -1)"
[ -n "$NRO" ] || die "build finished but no .nro was produced"

# ---------------------------------------------------------------- packaging
say "packaging"
DIST="$WORK_DIR/dist/switch/jsrf-encore"
rm -rf "$WORK_DIR/dist"
mkdir -p "$DIST/game" "$WORK_DIR/dist/debug"
cp "$NRO" "$DIST/jsrf-encore.nro"
cp -r "$WORK_DIR/game_extracted/." "$DIST/game/"
[ -n "$ELF" ] && cp "$ELF" "$WORK_DIR/dist/debug/jsrf_recomp.elf"
[ -n "$MAP" ] && cp "$MAP" "$WORK_DIR/dist/debug/jsrf_recomp.map"
cat > "$DIST/READ-ME-FIRST.txt" <<'EOF'
JSRF Encore for Switch
(the Switch port of JuMatt's JSRF Unleashed)

Copy this whole folder to the SD card as sdmc:/switch/jsrf-encore/
(so the .nro sits in that folder, beside game/).

Coming from v0.5.7 or earlier, when the folder was
sdmc:/switch/jsrf-unleashed/? Copy this folder over as above and
launch it. The first launch moves your saves, settings, custom tracks
and game files into the new folder and leaves a note in the old one
saying what, if anything, stayed behind.

Launch through title takeover: hold R while starting any installed
game, then pick JSRF Encore from the homebrew menu. Applet mode
(Album) will refuse, on screen, in plain words.

game/ holds the game files from your own disc (default.xbe and
Media/). If game/ ever contains only a single .iso instead, the
first launch checks it and unpacks it into the folder.

The run log is off by default. If you set log=1 in options.txt,
each run's log lands in sdmc:/switch/jsrf-encore/Logs/last-run.log.
EOF
# ---------------------------------------------------------------- options.txt
# Every option written out at its release default, with a note on each:
# the file a new player gets (in the release zip) and the one the export
# folder is seeded with once. Performance testing switches are all off.
write_default_options() {
    printf '%s\r\n' \
        "# JSRF Encore for Switch -- options" \
        "# Change a value, save, and copy this file to the SD card beside" \
        "# jsrf-encore.nro. 1 means on, 0 means off. Lines starting with #" \
        "# are notes and are ignored. The log's [SWITCH] options: line shows" \
        "# what was read." \
        "" \
        "# ---- picture" \
        "" \
        "# Widescreen: 1 = STRETCH, the game's 4:3 picture stretched to" \
        "# fill the screen; 0 = 4:3, the picture at its own shape, with" \
        "# black bars at the sides. TRUE WIDE (widescreen on, stretch" \
        "# off) is picked in the in-game menu, which writes both lines" \
        "# to options.txt. The stretch defaults on in code, so this" \
        "# file ships no stretch= line; the title screen stays 4:3" \
        "# in every mode." \
        "widescreen=1" \
        "" \
        "# Internal resolution: 1 = the Xbox's 640x480, 2 = twice that, up to 4." \
        "# Each step costs GPU time." \
        "scale=1" \
        "" \
        "# Texture sharpness at an angle (anisotropic filtering), 1 to 16." \
        "# Both renderers read it; on Deko3D the Graphics page's choice," \
        "# once made, stands over this line." \
        "aniso=4" \
        "" \
        "# Post-processing, the Graphics page's CRT FILTER and" \
        "# VIGNETTE rows: 0 = off, 1 to 4 = LOW, MED, HIGH, MAX." \
        "RECOMP_DK_POST_CRT=0" \
        "RECOMP_DK_POST_VIGNETTE=0" \
        "" \
        "# Smooth cut-out edges: 1 removes the dark outline leaves and" \
        "# fences get above scale=1, at a little memory. The Graphics" \
        "# page's SMOOTH CUT-OUT EDGES row. Read at start." \
        "RECOMP_DK_DXT_FIX=0" \
        "# HUD style (experimental), the Graphics page's HUD STYLE row:" \
        "# 0 = CLASSIC, the game's own; 1 = REFINED; 2 = REMADE." \
        "RECOMP_DK_HUD=0" \
        "" \
        "# Frame rate cap: 60 as on the Xbox. 0 removes the cap (testing only)." \
        "fps=60" \
        "" \
        "# Wait for the display's refresh before showing each frame." \
        "# 1 = wait (no tearing), 0 = show each frame at once (can tear)." \
        "# Both renderers read it when the swapchain is built, so a" \
        "# change applies from the next start (the Display page's VSYNC row)." \
        "RECOMP_VSYNC=0" \
        "" \
        "# Camera walls: 1 keeps the follow camera's view out of walls" \
        "# (the game's own wall test covers only the centre line, so" \
        "# the picture's edges can clip through a wall, more so in" \
        "# widescreen). 0 = the game's behaviour exactly." \
        "RECOMP_CAM_WALLS=0" \
        "" \
        "# Graffiti camera: 1 = spraying cuts the camera to the spot and" \
        "# talking turns the view to face them, as on the Xbox. 0 = the" \
        "# camera stays behind your skater. Also the GRAFFITI CAMERA row" \
        "# in the menu (Controller > Camera)." \
        "RECOMP_CAM_GRAFFITI=1" \
        "" \
        "# ---- sound" \
        "" \
        "mute=0" \
        "" \
        "# ---- performance and testing (leave as shipped for normal play)" \
        "" \
        "# GLES only: keep compiled shaders between runs. Deko3D maintains its own pack." \
        "shader_cache=1" \
        "" \
        "# GLES profiling toggle; Deko3D writes basic renderer stats every two seconds." \
        "profile=0" \
        "" \
        "# Which functions each thread is busy in, every 10 seconds" \
        "# (turn into names with tools/switch/prof.sh)." \
        "sample=0" \
        "" \
        "# Write the run's log (Logs/last-run.log). Off for normal play:" \
        "# nothing is written to the card, and a crash leaves no log" \
        "# behind. Set 1 when something goes wrong and you want to send" \
        "# a report, then play up to the problem again." \
        "log=0" \
        "" \
        "# 1 = write every log line to the card at once (slower). Only for" \
        "# chasing a freeze; normally the log is written every 0.25 s." \
        "log_direct=0" \
        "" \
        "# 1 = check the clocks once at startup and correct them to" \
        "# stock (1020/384/1331 MHz) if the boot drew a slower clock." \
        "# Off for normal play: JSRF never sets clocks unless this" \
        "# is on. Optional overrides, capped at stock: clock_cpu=1020" \
        "# clock_gpu=384 clock_mem=1331." \
        "clock_watch=0" \
        "" \
        "# 1 = in handheld mode, raise any clock that reads below stock" \
        "# back to stock (fixes a boot that drew GPU 307 MHz). It never" \
        "# lowers a clock, so sys-clk overclocks are left alone, and it" \
        "# does nothing docked. 0 = never touch the clocks." \
        "clock_floor=1" \
        "" \
        "# Log time spent busy-waiting (spinning)." \
        "JSRF_SPIN_LOG=0" \
        "" \
        "# 1 = let the game hand work to the GPU thread without waiting" \
        "# for it to finish the last batch. 0 = the old, slower hand-off." \
        "fast_gpu=1" \
        "" \
        "# GLES only (the Deko3D build ignores it): in widescreen, draw" \
        "# full-screen effects (the boost smear and its" \
        "# like) across the whole frame instead of squeezing them into a" \
        "# 4:3 box." \
        "RECOMP_WIDE_FX_FULL=1" \
        "" \
        "# GLES only (the Deko3D build ignores it): check the vertex and" \
        "# texture caches' contents with the CPU's" \
        "# CRC instructions (fast). 0 = the older software hash." \
        "RECOMP_GL_CRC32HASH=1" \
        "" \
        "# With fast_gpu, copy the GPU command lists the game replays by" \
        "# reference before drawing them, so the game cannot rewrite one" \
        "# halfway through. 0 = read them live." \
        "RECOMP_PB_CALLSNAP=1" \
        "" \
        "# Seven switches are read by their presence alone, so" \
        "# they are NOT lines to set to 0 -- a RECOMP_PB_OVERLAP=0 line" \
        "# would turn it on. Add the line with =1 to turn one on; leave" \
        "# the line out for off. These are log diagnostics:" \
        "#   RECOMP_PB_OVERLAP=1       count push-buffer overlap, in the log" \
        "#   RECOMP_GL_MERGEPROBE=1    probe merging draws, log the findings" \
        "#   RECOMP_PB_SEMLOG=1        log GPU semaphore waits and releases" \
        "#   RECOMP_MENU_STICK_BOTH=1  both sticks in the game's own menus" \
        "#   RECOMP_PB_SCAN=1          survey push-buffer methods, in the log" \
        "#   RECOMP_GL_DEPTHLOG=1      log draw distances once a second" \
        "#   RECOMP_GL_SPLIT=1         split the frame's time in the log" \
        "" \
        "# 1 = the face buttons by their printed names (A confirms," \
        "# B goes back, X and Y likewise) instead of by Xbox position." \
        "nintendo_layout=0" \
        "" \
        "# 1 = the frame rate in the top-left corner." \
        "show_fps=0" \
        "" \
        "# With show_fps on, 1 adds a figure under the rate: the" \
        "# longest frame gap in milliseconds, the average draws a" \
        "# frame. Both 0 = the rate alone." \
        "show_fps_ms=0" \
        "show_fps_drw=0" \
        "" \
        "# Any other engine variable can go here too as NAME=value" \
        "# (RECOMP_... or JSRF_...). Two more developer ones:" \
        "#   JSRF_FENCE_LOG=1          log the game's GPU waits, once a second" > "$1"
}

# ---------------------------------------------------------------- export
# dist/ is rebuilt from nothing every time, so files kept beside the .nro
# there (env, settings) vanished with each build. The export folder is
# never cleared: the new .nro replaces the old one and nothing else moves.
# The game folder is not copied (it is gigabytes and already on the card).
EXPORT_DIR="${EXPORT_DIR:-}"
if [ -z "$EXPORT_DIR" ] && command -v cmd.exe >/dev/null 2>&1 \
   && command -v wslpath >/dev/null 2>&1; then
    # (from C:, so cmd.exe does not complain about starting in a WSL path)
    WINPROFILE="$( (cd /mnt/c 2>/dev/null; cmd.exe /c 'echo %USERPROFILE%' 2>/dev/null) | tr -d '\r' || true)"
    if [ -n "$WINPROFILE" ] && [ "$WINPROFILE" != "%USERPROFILE%" ]; then
        EXPORT_DIR="$(wslpath -u "$WINPROFILE")/Switch Ports/JSRF/jsrf-unleashed-switch"
    fi
fi
if [ -n "$EXPORT_DIR" ] && [ "$EXPORT_DIR" != "none" ]; then
    say "copying the .nro to $EXPORT_DIR"
    mkdir -p "$EXPORT_DIR"
    cp "$DIST/jsrf-encore.nro" "$EXPORT_DIR/jsrf-encore.nro"
    cat > "$EXPORT_DIR/READ-ME.txt" <<'EOF'
Drag everything in this folder (except this file) onto the SD card's
switch/jsrf-encore/ folder, replacing what is there.

jsrf-encore.nro  is replaced by every build.
options.txt         every option, in Notepad. Made once, then yours: the build
                    never overwrites it. (It replaces env.txt and settings;
                    delete those from here and from the card.)

The game/ folder is not copied here; it is already on the card.
EOF
    # The options file, made once with every option written out at its
    # default: change a number in Notepad, save, copy it to the card. The
    # build never touches it again.
    if [ ! -f "$EXPORT_DIR/options.txt" ]; then
        write_default_options "$EXPORT_DIR/options.txt"
    fi
    EXPORTED="$EXPORT_DIR"
fi

# ---------------------------------------------------------------- release zip
# RELEASE=1: the zip to attach to a GitHub release, laid out as the SD
# card wants it (switch/jsrf-encore/). It holds the .nro, a fresh
# options.txt at the release defaults (never the export folder's own
# options.txt: that one is the tester's, with whatever diagnostics were
# turned on), READ-ME-FIRST.txt, an empty game/ folder for a fresh
# install to drop its own game files into (never the game's files
# themselves) and the license texts the code's licenses require to
# travel with copies (LICENSE, NOTICE, LICENSES/). Named after the tag
# the tree is at; build on the release tag so the .nro carries that
# version.
if [ "${RELEASE:-0}" = "1" ]; then
    VER="$(git -C "$FORK_DIR" describe --tags --match 'v[0-9]*' --dirty 2>/dev/null || echo unknown)"
    case "$VER" in
        *-g*|*-dirty|unknown)
            echo "WARNING: the tree is not exactly at a release tag ($VER);" \
                 "the zip and the .nro's version say so." ;;
    esac
    REL_ROOT="$WORK_DIR/release"
    REL_DIR="$REL_ROOT/switch/jsrf-encore"
    rm -rf "$REL_ROOT"
    mkdir -p "$REL_DIR/game"
    cp "$DIST/jsrf-encore.nro" "$REL_DIR/jsrf-encore.nro"
    write_default_options "$REL_DIR/options.txt"
    cp "$DIST/READ-ME-FIRST.txt" "$REL_DIR/READ-ME-FIRST.txt"
    cp "$FORK_DIR/LICENSE" "$FORK_DIR/NOTICE" "$REL_DIR/"
    cp -r "$FORK_DIR/LICENSES" "$REL_DIR/LICENSES"
    ZIP_DIR="$WORK_DIR"
    [ -n "${EXPORTED:-}" ] && ZIP_DIR="$EXPORTED"
    ZIP="$ZIP_DIR/jsrf-encore-$VER.zip"
    rm -f "$ZIP"
    python3 - "$REL_ROOT" "$ZIP" <<'PY'
import os, sys, zipfile
root, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for d, subdirs, files in os.walk(root):
        # Empty folders (game/) get a directory entry of their own, or
        # they would not be in the zip at all.
        if not subdirs and not files:
            z.writestr(os.path.relpath(d, root) + "/", "")
        for f in sorted(files):
            p = os.path.join(d, f)
            z.write(p, os.path.relpath(p, root))
PY
    say "release zip"
    python3 -c 'import sys,zipfile; [print("  ", i.filename, i.file_size) for i in zipfile.ZipFile(sys.argv[1]).infolist()]' "$ZIP"
    RELEASE_ZIP="$ZIP"
fi

say "done"
echo "nro:  $DIST/jsrf-encore.nro ($(stat -c%s "$DIST/jsrf-encore.nro") bytes)"
echo "sha:  $(sha256sum "$DIST/jsrf-encore.nro" | cut -d' ' -f1)"
echo "copy: $WORK_DIR/dist/switch/jsrf-encore  ->  sdmc:/switch/jsrf-encore"
echo "logs: $WORK_DIR/logs/ (send these back if anything failed)"
if [ -n "${JSRF_GEN_OPT:-}" ]; then
    echo "code: generated code built with devkitPro's flags, then $JSRF_GEN_OPT (JSRF_GEN_OPT)"
else
    echo "code: generated code built with devkitPro's flags only (JSRF_GEN_OPT unset)"
fi
if [ -n "${EXPORTED:-}" ]; then
    echo "windows: $(wslpath -w "$EXPORTED" 2>/dev/null || echo "$EXPORTED")"
fi
if [ -n "${RELEASE_ZIP:-}" ]; then
    echo "zip:  $(wslpath -w "$RELEASE_ZIP" 2>/dev/null || echo "$RELEASE_ZIP")"
fi
