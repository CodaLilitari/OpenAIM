#!/usr/bin/env bash
# Check the OSCAR client library against a real AIM server. Three sessions sign on and exercise the
# buddy list, messages, away, warnings, chat and privacy. See with_aim_server.sh for what it needs.
#
#   tools/check_live_server.sh [host build directory]
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
check=${1:-$here/../build}/test_live_server
[[ -x $check ]] || { echo "Build the host tests first. $check is missing." >&2; exit 2; }
exec "$here/with_aim_server.sh" "$check"
