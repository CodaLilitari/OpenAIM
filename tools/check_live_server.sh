#!/usr/bin/env bash
# Check OpenAIM against a real AIM server, mk6i/open-oscar-server.
#
# Starts a private copy on this computer with throwaway accounts, signs three OpenAIM clients on and
# exercises the buddy list, messages, away, warnings, chat and privacy. Nothing outside this computer
# is contacted except to download the server's source the first time. Needs git, Go, curl and a host build.
#
#   tools/check_live_server.sh [build directory]
#
# OPEN_OSCAR_SERVER may name an existing server program to use instead of downloading one.
set -euo pipefail

commit=b7e7e927df746c340482697e41b8de73ed857565
root=$(cd "$(dirname "$0")/.." && pwd)
build=$(cd "${1:-$root/build-host}" && pwd)
check=$build/test_live_server
[[ -x $check ]] || { echo "Build the host tests first. $check is missing." >&2; exit 2; }

server=${OPEN_OSCAR_SERVER:-}
if [[ -z $server ]]; then
    source=$build/open-oscar-server
    server=$source/server-$commit
    if [[ ! -x $server ]]; then
        rm -rf "$source"
        git init -q "$source"
        git -C "$source" fetch -q --depth 1 https://github.com/mk6i/open-oscar-server "$commit"
        git -C "$source" checkout -q FETCH_HEAD
        (cd "$source" && go build -o "$server" ./cmd/server)
    fi
fi

work=$(mktemp -d)
pid=
finish() {
    status=$?
    [[ -n $pid ]] && kill "$pid" 2>/dev/null && wait "$pid" 2>/dev/null
    if ((status)) && [[ -f $work/server.log ]]; then
        echo "--- last lines of the server log" >&2
        tail -n 25 "$work/server.log" >&2
    fi
    rm -rf "$work"
    exit "$status"
}
trap finish EXIT

# Unused ports, so that a server you already run is left alone.
read -r oscar toc api web icq < <(python3 - <<'PY'
import socket
held = [socket.socket() for _ in range(5)]
for s in held:
    s.bind(("127.0.0.1", 0))
print(*(s.getsockname()[1] for s in held))
PY
)
cat > "$work/settings.env" <<ENV
export OSCAR_LISTENERS=LOCAL://127.0.0.1:$oscar
export OSCAR_ADVERTISED_LISTENERS_PLAIN=LOCAL://127.0.0.1:$oscar
export TOC_LISTENERS=127.0.0.1:$toc
export API_LISTENER=127.0.0.1:$api
export WEBAPI_ENABLED=false
export WEBAPI_LISTENERS=127.0.0.1:$web
export WEBAPI_ALLOWED_ORIGINS=http://localhost:*
export DB_PATH=$work/oscar.sqlite
export DISABLE_AUTH=false
export DISABLE_MULTI_LOGIN_NOTIF=true
export LOG_LEVEL=info
export ICBM_LEGACY_CHARSET=Windows1252
export RELAY_ENABLED=false
export RELAY_LISTENERS=127.0.0.1:4443
export RELAY_ADVERTISED_IP=127.0.0.1
export RELAY_ADVERTISED_PORT=4443
export ICQ_LEGACY_ENABLED=false
export ICQ_LEGACY_UDP_LISTENER=127.0.0.1:$icq
export ICQ_LEGACY_VERSIONS=5
export ICQ_LEGACY_SESSION_TIMEOUT=120s
export ICQ_LEGACY_KEEPALIVE_INTERVAL=120s
export ICQ_LEGACY_AUTO_REGISTRATION=false
export ICQ_LEGACY_DEPARTMENTS_ENABLED=false
export ICQ_LEGACY_BROADCAST_ENABLED=false
export ICQ_LEGACY_WWP_ENABLED=false
export ICQ_LEGACY_DIRECT_CONNECTIONS=5
ENV
(cd "$work" && exec "$server" -config settings.env) > "$work/server.log" 2>&1 &
pid=$!
for _ in $(seq 100); do
    curl -sf -o /dev/null "http://127.0.0.1:$api/user" && break
    kill -0 "$pid" 2>/dev/null || { echo "The server did not start." >&2; exit 1; }
    sleep 0.1
done

password=openaim-check
for name in "Ann Check" BenCheck CatCheck; do
    curl -sf -o /dev/null -H 'Content-Type: application/json' \
        -d "{\"screen_name\":\"$name\",\"password\":\"$password\"}" "http://127.0.0.1:$api/user"
done
"$check" "127.0.0.1:$oscar" "Ann Check" BenCheck CatCheck "$password"
