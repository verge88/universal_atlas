#!/usr/bin/env bash
set -euo pipefail
./UniversalAtlas --input-test > native-input.log 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
wait_for(){
 local pattern="$1" start="$2"
 for i in $(seq 1 120); do
  kill -0 "$pid"
  if tail -n "+$start" native-input.log | grep -q "$pattern"; then return; fi
  sleep .25
 done
 cat native-input.log; return 1
}
wait_for 'INPUT heartbeat atlas' 1
win=$(xdotool search --name 'Universal Atlas Native' | head -n1)
xdotool windowfocus --sync "$win"
sleep 1
step(){
 local key="$1" expected="$2" start
 start=$(( $(wc -l < native-input.log)+1 ))
 echo "Sending $key, expecting $expected"
 xdotool keydown "$key"
 sleep .35
 xdotool keyup "$key"
 wait_for "INPUT heartbeat $expected" "$start"
}
step F10 settings
step F10 atlas
step 5 planet
step F10 settings
step Escape planet
step b atlas
echo 'Actual keyboard smoke passed'
