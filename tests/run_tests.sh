#!/bin/sh
# RinUx checks: module scan/mount, policy store, audit, daemon authorization.
set -e
cd "$(dirname "$0")/.."

BIN=./build/rinux
TMP=$(mktemp -d)
export RINUX_ROOT="$TMP/root"
export RINUX_DRY_RUN=1
DAEMON_PID=
trap 'rm -rf "$TMP"; [ -n "$DAEMON_PID" ] && kill $DAEMON_PID 2>/dev/null || true' EXIT

fail() { echo "FAIL: $*"; exit 1; }
[ -x "$BIN" ] || { echo "build first: make"; exit 1; }

mkdir -p "$RINUX_ROOT/modules/demo/system/etc"
cat > "$RINUX_ROOT/modules/demo/module.prop" <<'EOF'
id=demo
name=Demo Module
version=v1.0
author=SIS
description=mount test
EOF
echo "k=v" > "$RINUX_ROOT/modules/demo/system/etc/demo.conf"

echo "== 1. module scan (RinM)"
"$BIN" module list | grep -q "demo .*v1.0 .*enabled" || fail "module not scanned as enabled"
"$BIN" module disable demo >/dev/null
"$BIN" module list | grep -q "disabled" || fail "disable did not take effect"
"$BIN" module enable demo >/dev/null
echo "   ok"

echo "== 2. overlay mount plan"
"$BIN" module mount | grep -q "bind .*demo.conf -> /etc/demo.conf" || fail "mount plan wrong"
echo "   ok"

echo "== 3. policy store"
"$BIN" policy grant 10086 com.demo.app forever >/dev/null
"$BIN" policy list | grep -q "10086 .*com.demo.app .*forever" || fail "grant not persisted"
"$BIN" policy revoke 10086 >/dev/null
"$BIN" policy list | grep -q "10086" && fail "revoke did not remove"
echo "   ok"

echo "== 4. audit trail"
"$BIN" audit 20 | grep -q "policy" || fail "audit log empty"
echo "   ok"

echo "== 5. daemon authorization"
"$BIN" daemon >"$TMP/daemon.log" 2>&1 &
DAEMON_PID=$!
sleep 0.4
python3 - "$RINUX_ROOT/rinuxd.sock" <<'PY' || fail "daemon flow"
import socket, sys
p = sys.argv[1]
def q(req):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM); s.connect(p)
    s.sendall((req + "\n").encode()); s.shutdown(socket.SHUT_WR)
    out = b""
    while True:
        d = s.recv(4096)
        if not d: break
        out += d
    s.close(); return out.decode()
r = q("SU 20001 com.unknown id")
assert r.startswith("PROMPT"), r
req_id = int(r.split()[1])
assert "pending" in q("PENDING")
assert "granted" in q(f"ANSWER {req_id} forever")
assert q("POLICY CHECK 20001 com.unknown").startswith("ALLOW")
assert q("SU 20001 com.unknown id").startswith("ALLOW")
PY
echo "   ok"

echo "== 6. RNM without agent fails cleanly"
RINUX_DRY_RUN=0 "$BIN" hook add do_exit 0x1000 >/dev/null 2>&1 && fail "hook should fail without agent"
echo "   ok"

echo "all RinUx tests passed"
