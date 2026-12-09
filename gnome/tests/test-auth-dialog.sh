#!/bin/sh
# The auth dialog's stdin/stdout protocol, without a display: stored keys,
# keys not required, and GNOME Shell's / nmcli's external UI mode.
# Usage: test-auth-dialog.sh path/to/nm-outline-auth-dialog
set -eu
dialog=$1
svc=org.freedesktop.NetworkManager.outline
key='ss://Y2hhY2hhMjAtaWV0Zi1wb2x5MTMwNTpzZWNyZXQ@1.2.3.4:443#Test'
fail() { echo "FAIL: $*" >&2; exit 1; }

# Input as NetworkManager's agents write it.
details() { # flags [key]
    printf 'DATA_KEY=access-key-flags\nDATA_VAL=%s\n\n' "$1"
    [ -z "${2:-}" ] || printf 'SECRET_KEY=access-key\nSECRET_VAL=%s\n\n' "$2"
    printf 'DONE\n\n'
}
run() { # input, args...
    input=$1; shift
    { printf '%s' "$input"; printf 'QUIT\n'; } | env -u DISPLAY -u WAYLAND_DISPLAY "$dialog" -u 1234 -n Test -s $svc "$@"
}

# A stored key is passed on without asking.
out=$(run "$(details 1 "$key")" -i)
[ "$out" = "$(printf 'access-key\n%s' "$key")" ] || fail "stored key: $out"

# Not required: nothing to send.
out=$(run "$(details 4)" -i)
[ -z "$out" ] || fail "not required: $out"

# External UI: asks for the key when there is none...
out=$(run "$(details 2)" -i --external-ui-mode)
echo "$out" | grep -qx '\[VPN Plugin UI\]' || fail "external UI header: $out"
echo "$out" | grep -qx 'Version=2' || fail "external UI version: $out"
echo "$out" | grep -qx '\[access-key\]' || fail "external UI entry: $out"
echo "$out" | grep -qx 'IsSecret=true' || fail "external UI secret: $out"
echo "$out" | grep -qx 'ShouldAsk=true' || fail "external UI should ask: $out"

# ...not when one is stored, unless it was rejected (-r).
out=$(run "$(details 1 "$key")" -i --external-ui-mode)
echo "$out" | grep -qx 'ShouldAsk=false' || fail "external UI stored: $out"
echo "$out" | grep -qxF "Value=$key" || fail "external UI value: $out"
out=$(run "$(details 1 "$key")" -i -r --external-ui-mode)
echo "$out" | grep -qx 'ShouldAsk=true' || fail "external UI reprompt: $out"

# Asking needs a display.
if run "$(details 2)" -i >/dev/null 2>&1; then fail "asked without a display"; fi

# Wrong service.
if "$dialog" -u 1 -n Test -s org.freedesktop.NetworkManager.openvpn </dev/null >/dev/null 2>&1; then
    fail "accepted another service"
fi
echo "auth dialog: ok"
