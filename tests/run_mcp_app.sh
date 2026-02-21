#!/usr/bin/env bash
# Usage: run_mcp_app.sh <app_path> start|stop
APP_PATH="$1"
ACTION="$2"
PID_FILE="/tmp/mcp_test_app.pid"

if [ "$ACTION" = "start" ]; then
    # Double-fork and redirect to detach from the script's process group
    # so CTest doesn't wait for the GUI app to exit before continuing
    nohup "$APP_PATH" >/dev/null 2>&1 &
    echo $! > "$PID_FILE"
    # Give the app time to boot and open port 8080
    sleep 3
    echo "mcp-test-app started (PID $(cat $PID_FILE))"
elif [ "$ACTION" = "stop" ]; then
    if [ -f "$PID_FILE" ]; then
        kill -9 "$(cat $PID_FILE)" 2>/dev/null || true
        rm -f "$PID_FILE"
        echo "mcp-test-app stopped"
    fi
fi
