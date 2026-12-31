#!/bin/bash
# cc.sh file.cpp [extra flags]: syntax-check one file GLib-off
cmd=$(python3 /build/e5/filter.py "$@")
cd /build/e5 && eval "$cmd"
