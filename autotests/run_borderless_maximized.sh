#!/bin/bash
set -euo pipefail
log=$(mktemp /tmp/latte-borderless-maximized.XXXXXX.log)
finish() {
    status=$?
    trap - EXIT
    cat "$log"
    rm -f "$log"
    exit "$status"
}
trap finish EXIT
dbus-run-session -- "$@" >"$log" 2>&1
