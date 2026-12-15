#!/usr/bin/env bash
# Keep the shell entry point shared by developers, CI and the Homeworld gate.
exec python3 "$(dirname -- "$0")/perf_compare.py" "$@"
