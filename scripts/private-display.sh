#!/usr/bin/env bash
# Run a command on its own X server.
#
#   scripts/private-display.sh COMMAND [ARGUMENT...]
#
# Xvfb picks and claims a free display number itself. A fixed number, or
# `xvfb-run -a`, can end up on the server of another test on a busy machine.
set -euo pipefail

exec {number_fd}< <(exec Xvfb -displayfd 1 -screen 0 1600x1000x24 -nolisten tcp 2>/dev/null)
xvfb_pid=$!
trap 'kill "${xvfb_pid}" 2>/dev/null || true' EXIT
read -r -t 30 number <&"${number_fd}" || { echo "error: Xvfb did not start" >&2; exit 1; }
exec {number_fd}<&-
DISPLAY=:${number} "$@"
