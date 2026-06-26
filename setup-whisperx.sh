#!/bin/bash
# setup-whisperx.sh — OPTIONAL: add speaker diarization via WhisperX (faster-whisper + pyannote).
# Run this only if you want speaker labels ("Speaker 0/1/2…") + word-level timestamps.
# The default whisper.cpp pipeline keeps working untouched; this just adds a second backend.
#
# Prereqs you must do ONCE on huggingface.co (the models are gated and cannot be auto-accepted):
#   1. Create a (free) account + an access token: https://huggingface.co/settings/tokens
#   2. Accept the model terms on BOTH pages (click "Agree"):
#        https://huggingface.co/pyannote/speaker-diarization-3.1
#        https://huggingface.co/pyannote/segmentation-3.0
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VENV="$ROOT/.venv-whisperx"
CFG="$ROOT/config.env"

say(){ printf '\n\033[1;36m== %s\033[0m\n' "$*"; }
die(){ printf '\033[1;31m✗ %s\033[0m\n' "$*" >&2; exit 1; }

[ "$(uname)" = "Darwin" ] || die "macOS only."
command -v python3 >/dev/null 2>&1 || die "python3 not found (xcode-select --install, or 'brew install python')."
[ -f "$CFG" ] || die "config.env missing — run ./setup.sh first."

# ---- 1. python venv + whisperx ----------------------------------------------
say "1/3 Python venv + WhisperX  ($VENV)"
[ -d "$VENV" ] || python3 -m venv "$VENV"
"$VENV/bin/pip" install --upgrade pip >/dev/null
# whisperx pulls in torch + faster-whisper + pyannote.audio (this is the heavy step)
"$VENV/bin/pip" install --upgrade whisperx
WHISPERX_BIN="$VENV/bin/whisperx"
[ -x "$WHISPERX_BIN" ] || die "whisperx install failed."
echo "whisperx: $WHISPERX_BIN"

# ---- 2. HuggingFace token (read silently, never echoed) ---------------------
say "2/3 HuggingFace token"
echo "Diarization needs a HF token AND you must have accepted the two pyannote model"
echo "licenses (see the header of this script). Paste your token (input hidden):"
printf '  HF token: '
read -rs HF_TOKEN
echo
[ -n "$HF_TOKEN" ] || die "empty token — re-run when you have one."

# ---- 3. write config.env (idempotent upsert of each key) --------------------
say "3/3 update config.env"
set_kv(){ # key value -> set or replace KEY="value" in config.env
  local k="$1" v="$2"
  if grep -q "^${k}=" "$CFG"; then
    # use a non-/ delimiter; values here have no '|'
    sed -i '' "s|^${k}=.*|${k}=\"${v}\"|" "$CFG"
  else
    printf '%s="%s"\n' "$k" "$v" >> "$CFG"
  fi
}
set_kv BACKEND       "whisperx"
set_kv WHISPERX_BIN  "$WHISPERX_BIN"
set_kv HF_TOKEN      "$HF_TOKEN"
grep -q '^WHISPERX_MODEL='   "$CFG" || echo 'WHISPERX_MODEL="large-v3"' >> "$CFG"
grep -q '^WHISPERX_DEVICE='  "$CFG" || echo 'WHISPERX_DEVICE="cpu"'    >> "$CFG"
grep -q '^WHISPERX_COMPUTE=' "$CFG" || echo 'WHISPERX_COMPUTE="int8"'  >> "$CFG"

cat <<EOF

Done ✅  BACKEND is now 'whisperx' — new files in inbox/ will be diarized.
  • Output .txt/.srt now carry [SPEAKER_00] / [SPEAKER_01] … labels.
  • First run downloads the pyannote + alignment models (one-time, needs network).
  • Switch back to the fast local backend anytime: set BACKEND="whispercpp" in config.env.
  • Speaker-count hints: set MIN_SPEAKERS / MAX_SPEAKERS in config.env if you know them.

Test one file directly (bypasses the watcher):
  bin/transcribe.sh /path/to/meeting.m4a
EOF
