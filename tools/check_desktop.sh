#!/usr/bin/env bash
# Run the Windows desktop checks: under Wine, on a private screen and with a private Wine profile, or on
# Windows itself in Git Bash.
#
#   cmake --build build-win32 --target desktop_tests
#   tools/check_desktop.sh [Windows build directory]
#
# Covers the client library, message formatting, the artwork dialog, the offline preview and two clients
# that sign on to a private AIM server. Needs what with_aim_server.sh needs, and 32-bit Wine and Xvfb
# outside Windows.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
build=$(cd "${1:-$here/../build-win32}" && pwd)
for name in aim test_oscar test_live_server test_rich_text test_art_setup desktop_smoke live_desktop; do
    [[ -f $build/$name.exe ]] || { echo "$name.exe is missing. Build the desktop_tests target first." >&2; exit 2; }
done
case $(uname -s) in MINGW* | MSYS*) windows=1 ;; *) windows= ;; esac
if [[ $windows && ${CI:-} != true ]]; then
    echo "On Windows this check opens many windows and uses OpenAIM's settings, so it is for build machines." >&2
    echo "CI=true starts it anyway, for example in a virtual machine." >&2
    exit 2
fi
if [[ -z $windows && -z ${OPENAIM_CHECK_SCREEN:-} ]]; then
    OPENAIM_CHECK_SCREEN=1 exec xvfb-run -a -s "-screen 0 1280x900x24" "$0" "$build"
fi

OPENAIM_CHECK_HOME=$(mktemp -d)
export OPENAIM_CHECK_HOME
# Wine 9 cannot start with very long environment variables, which some build machines have.
in_wine() {
    env -i PATH="$PATH:/usr/lib/wine" HOME="$OPENAIM_CHECK_HOME" USER=tester LANG=C.UTF-8 DISPLAY="$DISPLAY" \
        XAUTHORITY="${XAUTHORITY:-}" WINEPREFIX="$OPENAIM_CHECK_HOME/wine" WINEDEBUG=-all WINEDLLOVERRIDES='mscoree,mshtml=' \
        AIM_SERVER="${AIM_SERVER:-}" AIM_PASSWORD="${AIM_PASSWORD:-}" AIM_NAMES="${AIM_NAMES:-}" "$@"
}
if [[ $windows ]]; then program() { "./$1" "${@:2}"; }
else program() { in_wine wine "$@"; }; fi
export -f in_wine program
finish() {
    status=$?
    [[ $windows ]] || in_wine wineserver -k 2>/dev/null || true
    rm -rf "$OPENAIM_CHECK_HOME"
    exit "$status"
}
trap finish EXIT

cd "$build"
if [[ -z $windows ]]; then
    # No window manager runs here. Without this setting Wine waits two seconds for one at every dialog.
    in_wine wine reg add 'HKCU\Software\Wine\X11 Driver' /v Managed /d N /f > /dev/null
    # Wine closes its desktop a second after the last window, and a program that starts just then may hang.
    program live_desktop.exe --hold &
fi
for name in test_oscar test_rich_text test_art_setup desktop_smoke; do
    timeout 120 bash -c 'program "$0"' "$name.exe"
done
for name in test_live_server live_desktop; do
    timeout 300 "$here/with_aim_server.sh" bash -c 'program "$0"' "$name.exe"
done
