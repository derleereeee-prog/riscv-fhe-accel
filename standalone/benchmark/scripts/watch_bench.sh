#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 2 ]]; then
  echo "Usage: $0 <log-file> <pattern>" >&2
  exit 1
fi

LOG_FILE="$1"
PATTERN="$2"
INTERVAL="${INTERVAL:-20}"

if [[ ! -f "$LOG_FILE" ]]; then
  echo "Log file not found: $LOG_FILE" >&2
  exit 1
fi

echo "Watching: $LOG_FILE"
echo "Pattern : $PATTERN"

while true; do
  if rg -n "$PATTERN" "$LOG_FILE" >/tmp/watch_bench_match.txt 2>/dev/null; then
    echo
    echo "Matched:"
    cat /tmp/watch_bench_match.txt
    exit 0
  fi
  sleep "$INTERVAL"
done
