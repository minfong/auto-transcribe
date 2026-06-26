#!/bin/bash
# watch-dispatch.sh — launchd-triggered. Process new media in inbox, one at a time.
set -uo pipefail
export PATH="/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
INBOX="$ROOT/inbox"; LOGS="$ROOT/logs"; BIN="$ROOT/bin"; FAILED="$ROOT/failed"; LOCK="$ROOT/.lock"
mkdir -p "$INBOX" "$LOGS" "$FAILED"
dlog="$LOGS/dispatch.log"
notify(){ /usr/bin/osascript -e 'on run {t,m,s}' -e 'display notification m with title t sound name s' -e 'end run' "$1" "$2" "${3:-Basso}" >/dev/null 2>&1 || true; }

# single-instance lock (atomic mkdir); clear if stale (>6h) so a crash can't wedge it
if ! mkdir "$LOCK" 2>/dev/null; then
  if find "$LOCK" -maxdepth 0 -mmin +360 >/dev/null 2>&1; then
    rm -rf "$LOCK"; mkdir "$LOCK" 2>/dev/null || exit 0
  else
    exit 0   # another instance is already processing
  fi
fi
trap 'rm -rf "$LOCK"' EXIT

for f in "$INBOX"/*; do
  [ -f "$f" ] || continue
  bn="$(basename "$f")"
  # skip hidden / partial-download / temp
  case "$bn" in
    .*|*.part|*.crdownload|*.download|*.tmp|*.DS_Store) continue ;;
  esac
  # only known media extensions
  case "$bn" in
    *.mp3|*.mp4|*.m4a|*.wav|*.aac|*.flac|*.mov|*.mkv|*.webm|*.ogg|*.opus|*.m4v|*.avi|*.aiff|*.wma|\
    *.MP3|*.MP4|*.M4A|*.WAV|*.AAC|*.FLAC|*.MOV|*.MKV|*.WEBM|*.M4V) : ;;
    *) echo "[$(date '+%F %T')] skip unsupported: $bn" >>"$dlog"; continue ;;
  esac
  # wait for the file to finish copying (size must be stable and non-zero)
  s1=$(stat -f%z "$f" 2>/dev/null || echo 0); sleep 3; s2=$(stat -f%z "$f" 2>/dev/null || echo 0)
  if [ "$s1" != "$s2" ] || [ "${s2:-0}" -eq 0 ]; then
    echo "[$(date '+%F %T')] still copying, defer: $bn" >>"$dlog"; continue
  fi
  echo "[$(date '+%F %T')] >>> start: $bn" >>"$dlog"
  if "$BIN/transcribe.sh" "$f" >>"$dlog" 2>&1; then
    echo "[$(date '+%F %T')] OK:   $bn" >>"$dlog"
  else
    echo "[$(date '+%F %T')] FAIL: $bn → failed/" >>"$dlog"
    notify "⚠️ 轉錄失敗" "$bn" "Basso"
    mv -f "$f" "$FAILED/" 2>/dev/null || true
  fi
done
