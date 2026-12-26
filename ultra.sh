#!/usr/bin/env bash
# Builds and tests MKDD Ultra. See README.md and docs/build.md.
# Usage: ./ultra.sh setup                  installs the tools and the third-party files; run again after a pull
#        ./ultra.sh build|run              builds the ISO from your dump in iso/, or builds and plays it in Dolphin
#        ./ultra.sh publish|rvz            copies the ISO to the folders in PUBLISH, or a test build to TEST_BUILDS
#        ./ultra.sh test|mem|mem4|rules|skins [--record]
#                                          drives a Grand Prix in Dolphin and checks for a crash; test drives into
#                                          the final lap and checks its music, mem and mem4 report free memory, rules
#                                          checks every rule and setting, skins every player's next skin; --record
#                                          keeps a screenshot before and after every press
#        ./ultra.sh lan [keys]             two Dolphins in LAN play with your pads, or with keys both on one keyboard:
#                                          WASD F G R T E Q V 1 and arrows K J I U O Y P Return
#        ./ultra.sh lantest [--wii] <spec> [seconds]   two Dolphins play LAN by tests/lan/<spec>.json and compare
#                                          their races; --wii runs both through boot.dol in Wii mode
#        ./ultra.sh courses [--wii] [slot ...]   drives every course with four players and measures the race heap;
#                                          --wii runs through boot.dol in Wii mode
#        ./ultra.sh cup [--wii]            plays a one lap Grand Prix with 1 to 4 players; --wii runs through boot.dol
#                                          in Wii mode
#        ./ultra.sh dol [--record]         plays boot.dol in GameCube and Wii mode, from the disc and from SD cards
#        ./ultra.sh stress [run ...]       plays every course with random rules, to find crashes (tests/stress.py)
#        ./ultra.sh unit                   the C unit tests in ultra/unit, on the host
#        ./ultra.sh pack                   the Retro Pack as a file in build/, for mkddu/courses on a card or the
#                                          site's patcher
#        ./ultra.sh sd                     the SD card ZIPs in build/: boot.dol, meta.xml, icon.png, the Retro Pack
#        ./ultra.sh packages [site]        checks the site's ZIP and pak code against ours (tests/package_rules.py)
#        ./ultra.sh same [commit] [--diff <function> ...]   checks the working tree builds the same DOL as HEAD or the
#                                          commit
#        ./ultra.sh same --disc [--keep]   checks the ISO is the same as the one saved with --keep
#        ./ultra.sh reference              fetches the decompilations and other sources into reference/
#        GECKOKIT_DEBUG=1 ./ultra.sh build   a debug build, with the ULTRA_ASSERT checks
# ULTRA_CUSTOM_COURSES is a folder of course ZIPs that goes on the disc as mkddu/courses.pak (ultra/course_pak.py).
# Without it the pak is the Retro Pack (ultra/retro_pack.py). ULTRA_NO_PACK=1 leaves the pak empty, as in a release,
# where the site's patcher fills it.
set -euo pipefail

source "$(dirname "$0")/geckokit/env.sh"

mkdd_iso="$iso/Mario Kart - Double Dash!! (USA).iso"    # your own Redump dump
mkdd_md5=97f9ebc39ab4244e419848793988561a
mkdd_ultra_iso="$build/Mario Kart Double Dash Ultra [GM4EJ8].iso"
export ULTRA_MODS="$root/mods"
first_track="$root/mods/tracks/race/snes-mario-circuit-1"   # A01, where the tests drive
out="$build/ultra"
layer="$out/disc"                       # our disc files, laid over the retail ISO
pack="$out/retro-pack"                  # the Retro Pack's ZIPs and ini, from retro_pack.py for course_pak.py
stats="$out/stats.json"                 # how long and hard the courses are, from retro_pack.py for dol_patch.py
crash_title="$out/crash_title.png"      # the crash screen's OH NO!, from menus.py for dol_patch.py; menus.json
                                        # is written next to it
hub="$out/bba.sock"                     # geckokit/geckokit/dolphin/lan.py
[ -z "$windows" ] || hub=127.0.0.1:26262        # Dolphin on Windows has no UNIX sockets
version="$(cat "$root/ultra/version.txt")"
pack_file="$build/Mario Kart Double Dash Ultra Retro Pack v$version.pak"
sd_file="$build/Mario Kart Double Dash Ultra SD Card v$version.zip"
sd_pack_file="$build/Mario Kart Double Dash Ultra Retro Pack v$version.zip"
app=apps/mkddu                          # boot.dol's folder on a card, where Swiss and the Homebrew Channel look
custom=(${ULTRA_CUSTOM_COURSES:+"$ULTRA_CUSTOM_COURSES"})

usage() {
  echo "usage: ./ultra.sh setup|build|run|publish|rvz|reference"
  echo "       ./ultra.sh lan [keys]"
  echo "       ./ultra.sh test|mem|mem4|rules|skins|dol [--record]"
  echo "       ./ultra.sh lantest [--wii] <spec> [seconds]"
  echo "       ./ultra.sh courses [--wii] [slot ...]"
  echo "       ./ultra.sh cup [--wii]"
  echo "       ./ultra.sh stress [run ...]"
  echo "       ./ultra.sh unit|packages"
  echo "       ./ultra.sh pack|sd"
  echo "       ./ultra.sh same [commit] [--diff <function> ...]"
  echo "       ./ultra.sh same --disc [--keep]"
  exit 1
}
case "${1:-}" in
  setup|build|run|publish|rvz|reference|unit|pack|sd) [ $# -eq 1 ] || usage ;;
  cup) [ $# -eq 1 ] || { [ $# -eq 2 ] && [ "$2" = --wii ]; } || usage ;;
  lan) [ $# -eq 1 ] || { [ $# -eq 2 ] && [ "$2" = keys ]; } || usage ;;
  test|mem|mem4|rules|skins|dol) [ $# -eq 1 ] || { [ $# -eq 2 ] && [ "$2" = --record ]; } || usage ;;
  courses|stress|same|packages) ;;
  lantest)
    n=$#
    if [ "${2:-}" = --wii ]; then
      n=$((n - 1))
    fi
    [ $n -ge 2 ] && [ $n -le 3 ] || usage ;;
  *) usage ;;
esac

# Rebuilds only what changed. The stamps get the time the build started, so a file saved during a build counts as
# changed. The layer's stamp records the kind of pak and built records the kind of build, so changing either rebuilds.
build_ultra() {
  check_iso "$mkdd_iso" "$mkdd_md5"
  py -m geckokit.fetch "$root/third-party.json"
  local started="$out/started" built="$out/built" pak_kind="${ULTRA_CUSTOM_COURSES:-}|${ULTRA_NO_PACK:-}"
  local kind="${GECKOKIT_DEBUG:-}|$pak_kind"
  local code=("$root/ultra/"*.py "$root/ultra/"*.txt "$root/ultra/loader" "$root/ultra.sh" "$root/third-party.json"
    "$geckokit/geckokit" "$geckokit/env.sh")
  # What retro_pack.py reads; other changes don't rebuild the Retro Pack
  local pack_from=("$root/ultra/retro_pack.py" "$root/ultra/course_stats.py" "$root/ultra/music.py"
    "$root/ultra/font.py" "$root/ultra/pages.py" "$root/ultra/retail.py" "$geckokit/geckokit"
    "$root/ultra/art/previews" "$root/ultra/art/fonts" "$root/mods/tracks" "$mkdd_iso")
  mkdir -p "$out"
  touch "$started"
  if [ ! -d "$pack" ] || [ ! -f "$stats" ] || stale "$pack.stamp" "${pack_from[@]}"; then
    rm -f "$pack.stamp"
    py "$root/ultra/retro_pack.py" "$mkdd_iso" "$out" "$pack"
    touch -r "$started" "$pack.stamp"
  fi
  if [ ! -d "$layer" ] || [ ! -f "$layer.stamp" ] || [ "$(cat "$layer.stamp")" != "$pak_kind" ] ||
    stale "$layer.stamp" "${code[@]}" "$root/ultra/art" "$root/mods" ${custom[@]+"${custom[@]}"} "$mkdd_iso" \
      "$pack.stamp"; then
    rm -rf "$layer" "$layer.stamp"
    py "$root/ultra/menus.py" "$mkdd_iso" "$layer" "$crash_title"
    py "$root/ultra/skins.py" "$mkdd_iso" "$layer" "$layer/files/mkddu/skins.bin"
    py "$root/ultra/banner.py" "$mkdd_iso" "$layer"
    local pak_from="${ULTRA_CUSTOM_COURSES:-$pack}"
    [ -z "${ULTRA_NO_PACK:-}" ] || pak_from=
    py "$root/ultra/course_pak.py" "$layer/files/mkddu/courses.pak" ${pak_from:+"$pak_from"}
    echo "$pak_kind" > "$layer.stamp"
    touch -r "$started" "$layer.stamp"
  fi
  if [ -f "$mkdd_ultra_iso" ] && [ -f "$out/boot.dol" ] && [ -f "$built" ] && [ "$(cat "$built")" = "$kind" ] &&
    ! stale "$built" "${code[@]}" "$root/ultra/src" "$tools/devkitPPC/version" "$layer.stamp"; then
    echo "ok: $mkdd_ultra_iso, nothing changed"
    return
  fi
  rm -f "$built"
  # Git Bash has no host C compiler
  if command -v "${CC:-cc}" > /dev/null; then
    unit_tests
  fi
  py -m geckokit.disc read "$mkdd_iso" sys/main.dol "$out/retail.dol"
  py "$root/ultra/dol_patch.py" "$out/retail.dol" "$stats" "$crash_title" "$layer/sys/main.dol" \
    "$layer/files/mkddu/font.bin" "$out/symbols.json" "$out/ultra.bin"
  # The same code as boot.dol, which starts the retail disc (ultra/loader/), with our files appended
  py "$root/ultra/boot_dol.py" "$out/ultra.bin" "$mkdd_iso" "$out/boot.dol" "$root/mods/fatfs" "$app"
  py "$root/ultra/dol_files.py" "$out/boot.dol" "$layer/files/mkddu"
  # Its Homebrew Channel entry and icon; ahb_access keeps the drive, the SD card and the pads usable in Wii mode
  sed "s/\$version/$(cat "$root/ultra/version.txt")/" "$root/ultra/meta.xml" > "$out/meta.xml"
  py "$root/ultra/banner.py" --icon "$out/icon.png"
  py "$root/ultra/iso.py" "$mkdd_iso" "$(native_path "$mkdd_ultra_iso")" "$layer"
  echo "$kind" > "$built"
  touch -r "$started" "$built"
}

# Each test is its own program and includes parts without their callers, hence -Wno-unused-function
unit_tests() {
  mkdir -p "$out/unit"
  local test name failed=()
  if ! command -v "${CC:-cc}" > /dev/null; then
    echo "no C compiler for the unit tests: xcode-select --install, or winget install MartinStorsjo.LLVM-MinGW.UCRT" >&2
    exit 1
  fi
  for test in "$root/ultra/unit/"*_test.c; do
    name="$(basename "$test" _test.c)"
    "${CC:-cc}" -std=gnu11 -funsigned-char -DGECKOKIT_DEBUG -O1 -W -Wall -Wextra -Werror -Wno-unused-function \
      -fsanitize=address,undefined -fno-sanitize-recover=undefined \
      -I "$geckokit/geckokit/code" -o "$out/unit/$name" "$test" -lm
    "$out/unit/$name" | sed "s/^/$name: /" || failed+=("$name")
  done
  if [ ${#failed[@]} -gt 0 ]; then
    echo "failed: ${failed[*]}" >&2
    exit 1
  fi
}

# The Retro Pack as a file of its own
retro_pack() {
  build_ultra
  if [ -z "${ULTRA_CUSTOM_COURSES:-}${ULTRA_NO_PACK:-}" ]; then
    cp "$layer/files/mkddu/courses.pak" "$pack_file"    # the disc's pak is this pack
  else
    py "$root/ultra/course_pak.py" "$pack_file" "$pack"
  fi
}

# For the tests that drive the Retro Pack's courses, such as A01
needs_retro_pack() {
  if [ -n "${ULTRA_CUSTOM_COURSES:-}${ULTRA_NO_PACK:-}" ]; then
    echo "$cmd drives the Retro Pack, which this build's disc doesn't have" >&2
    exit 1
  fi
}

cmd="$1"
case "$cmd" in
  setup)
    "$geckokit/setup.sh" devkit dolphin dolphin-scripting
    py -m geckokit.fetch "$root/third-party.json" ;;
  reference)
    fetch_reference doldecomp/mkdd:mkdd-decomp n64decomp/mk64:mk64-decomp doldecomp/mkw:mkw-decomp \
      vabold/Kinoko:kinoko doubledashdeluxe/ddd:ddd digdat0/MKDD_SP_BattleMode:sp-battle-mode ;;
  build)
    build_ultra ;;
  unit)
    unit_tests ;;
  pack)
    retro_pack ;;
  sd)
    retro_pack
    py "$root/ultra/sd_card.py" "$out" "$app" "$pack_file" "$sd_file" "$sd_pack_file" ;;
  packages)
    unit_tests
    py "$root/tests/package_rules.py" "$out/unit/zip" "${2:-$root/../ultra-gc.github.io}" ;;
  same)
    build_ultra       # makes the files dol_patch.py reads
    if [ "${2:-}" = --disc ]; then
      py -m geckokit.disc.same "$(native_path "$mkdd_ultra_iso")" "$(native_path "$out/baseline.txt")" "${@:3}"
    else
      py -m geckokit.code.same "$root/ultra" ultra.c.s "$mkdd_iso" "${@:2}" -- "$stats" "$crash_title"
    fi ;;
  run)
    # Your own Dolphin and settings, plus ours for the disc (dolphin/)
    build_ultra
    dolphin_settings "$root/dolphin/GM4EJ8.ini" "$dolphin_user"
    "$dolphin" -b -e "$(native_path "$mkdd_ultra_iso")" & ;;
  lan)
    # Two Dolphins on the tapserver BBA through lan.py, since the macOS build has no IPC adapter. The second gets your
    # port 2 pad on its port 1. Both read the pads in the background, since only one window has focus. With keys each
    # gets its own user folder and half of the keyboard (dolphin/lan_keys1.ini and lan_keys2.ini).
    build_ultra
    if [ ! -d "$dolphin_user/GC" ] || [ ! -f "$dolphin_user/Config/GCPadNew.ini" ]; then
      echo "play the game once in your own Dolphin first, with a pad on port 1 and the keyboard on port 2" >&2
      exit 1
    fi
    py -m geckokit.dolphin.lan "$hub" &
    hub_pid=$!
    trap 'kill $hub_pid' EXIT
    second="$out/lan"
    rm -rf "$second"
    mkdir -p "$second/Config"
    dolphin_settings "$root/dolphin/GM4EJ8.ini" "$dolphin_user"
    dolphin_settings "$root/dolphin/GM4EJ8.ini" "$second"
    cp -R "$dolphin_user/GC" "$second/"
    cp "$dolphin_user/Config/GFX.ini" "$second/Config/" 2> /dev/null || true
    printf '[Analytics]\nPermissionAsked = True\n' > "$second/Config/Dolphin.ini"
    awk '/^\[/ { keep = $0 == "[GCPad2]"; if (keep) { print "[GCPad1]"; next } } keep' \
      "$dolphin_user/Config/GCPadNew.ini" > "$second/Config/GCPadNew.ini"
    first_user=()
    if [ "${2:-}" = keys ]; then
      keys="$out/lan1"
      rm -rf "$keys"
      cp -R "$second" "$keys"
      cp "$root/dolphin/lan_keys1.ini" "$keys/Config/GCPadNew.ini"
      cp "$root/dolphin/lan_keys2.ini" "$second/Config/GCPadNew.ini"
      first_user=(-u "$(native_path "$keys")")
    fi
    lan=(-C Dolphin.Core.SerialPort1=11 -C "Dolphin.Core.BBA_TAPSERVER_DESTINATION=$hub"
         -C Dolphin.Input.BackgroundInput=True -C Dolphin.Core.SIDevice0=6 -C Dolphin.Core.SIDevice1=0
         -C Dolphin.Core.SIDevice2=0 -C Dolphin.Core.SIDevice3=0)
    "$dolphin" ${first_user[@]+"${first_user[@]}"} "${lan[@]}" -C Dolphin.Core.BBA_MAC=00:09:bf:00:00:01 -b \
      -e "$(native_path "$mkdd_ultra_iso")" &
    first=$!
    "$dolphin" -u "$(native_path "$second")" "${lan[@]}" -C Dolphin.Core.BBA_MAC=00:09:bf:00:00:02 \
      -C Dolphin.DSP.Muted=True -b -e "$(native_path "$mkdd_ultra_iso")" &
    wait "$first" $! ;;
  lantest)
    build_ultra
    wii=()
    if [ "$2" = --wii ]; then
      wii=(--wii "$(native_path "$mkdd_iso")" "$out" "$app")
      shift
    fi
    py "$root/tests/lan_test.py" "$dolphin_user/GC" "$(native_path "$mkdd_ultra_iso")" \
      "$out/symbols.json" "$hub" "$out/lan-test" "$root/tests/lan/$2.json" "${3:-200}" ${wii[@]+"${wii[@]}"} ;;
  test|mem|mem4|rules|skins)
    needs_retro_pack
    build_ultra
    flags=(--music "$first_track" --follow "$root/tests/lines/A01.json")
    case "$cmd" in
      test) flags+=(--final-lap) ;;
      mem) flags+=(--mem) ;;
      mem4) flags+=(--mem --players 4) ;;
      rules) flags=(--rules --follow "$root/tests/lines/A01.json") ;;   # with the goal music at the end, not --music
      skins) flags+=(--mem --players 4 --skins) ;;
    esac
    py "$root/tests/dolphin_test.py" "$dolphin_user/GC" \
      "$(native_path "$mkdd_ultra_iso")" "$out/test" "${flags[@]}" "${@:2}" ;;
  dol)
    needs_retro_pack
    build_ultra
    py "$root/tests/dol_test.py" "$dolphin_user/GC" "$(native_path "$mkdd_iso")" "$out" "$app" "$out/test-dol" \
      "${@:2}" ;;
  cup)
    needs_retro_pack
    build_ultra
    if [ "${2:-}" = --wii ]; then
      py "$root/tests/dol_test.py" "$dolphin_user/GC" "$(native_path "$mkdd_iso")" "$out" "$app" "$out/test-dol" --cup
    else
      py "$root/tests/rounds.py" cup "$dolphin_user/GC" "$(native_path "$mkdd_ultra_iso")" "$out/test-cup"
    fi ;;
  stress)
    build_ultra
    py "$root/tests/stress.py" "$dolphin_user/GC" "$(native_path "$mkdd_ultra_iso")" "$out/stress" "${@:2}" ;;
  courses)
    needs_retro_pack
    build_ultra
    if [ "${2:-}" = --wii ]; then
      py "$root/tests/dol_test.py" "$dolphin_user/GC" "$(native_path "$mkdd_iso")" "$out" "$app" \
        "$out/test-dol" --courses "${@:3}"   # with dol's cards
    else
      py "$root/tests/rounds.py" courses "$dolphin_user/GC" "$(native_path "$mkdd_ultra_iso")" "$out/test-courses" \
        "${@:2}"
    fi ;;
  publish)
    no_debug_build
    build_ultra
    publish_iso "$mkdd_ultra_iso" "$version" "$out" ;;
  rvz)
    build_ultra
    dolphin_settings "$root/dolphin/GM4EJ8.ini" "$dolphin_user"
    test_rvz "$mkdd_ultra_iso" "$version" "$out" ;;
esac
