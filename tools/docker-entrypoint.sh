#!/bin/bash
# Start the fuzzer in a tmux session, so a person can attach over SSH and watch it
# (docs/vps.md). With an argument, run that command instead. The entrypoint of Docker calls it.
set -u
cd /app || exit 1
if [ "$#" -gt 0 ]; then
    exec "$@"
fi
if ! tmux has-session -t overfuzz 2>/dev/null; then
    tmux set-option -g status off 2>/dev/null
    tmux new-session -d -s overfuzz -c /app \
        'while true; do python3 tools/overfuzz.py; sleep 10; done'
fi
exec sleep infinity
