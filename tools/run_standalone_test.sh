#!/bin/bash
# Standalone checks used by CTest.
#   run_standalone_test.sh smoke    <app-binary>            : start, wait 5 s, must still be alive, then close
#   run_standalone_test.sh selftest <app-binary> <log>      : asynchronous end-to-end test (exit code)
#   run_standalone_test.sh snapshot <app-binary> <out-dir>  : write one PNG per model
set -u
mode=$1; app=$2
case "$mode" in
  smoke)
    "$app" > /dev/null 2>&1 &
    pid=$!
    sleep 5
    if ! kill -0 $pid 2>/dev/null; then wait $pid; echo "standalone exited early (code $?)"; exit 1; fi
    kill -TERM $pid; sleep 1; kill -0 $pid 2>/dev/null && kill -KILL $pid
    echo "standalone ran 5 s without crashing"; exit 0 ;;
  selftest)
    log=$3; rm -f "$log"
    "$app" --selftest "$log" > /dev/null 2>&1 &
    pid=$!
    for i in $(seq 1 90); do sleep 1; kill -0 $pid 2>/dev/null || break; done
    if kill -0 $pid 2>/dev/null; then kill -KILL $pid; echo "selftest timed out"; cat "$log" 2>/dev/null; exit 1; fi
    wait $pid; code=$?
    cat "$log"; exit $code ;;
  snapshot)
    out=$3; mkdir -p "$out"
    "$app" --snapshot "$out" > /dev/null 2>&1 &
    pid=$!
    for i in $(seq 1 90); do sleep 1; kill -0 $pid 2>/dev/null || break; done
    if kill -0 $pid 2>/dev/null; then kill -KILL $pid; echo "snapshot timed out"; exit 1; fi
    wait $pid; code=$?
    ls "$out"/*.png || exit 1
    exit $code ;;
esac
echo "unknown mode $mode"; exit 2
