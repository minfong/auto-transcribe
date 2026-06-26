#!/bin/bash
# transcribe.sh — one media file → 16kHz wav (ffmpeg) → transcript.
# Two backends (set BACKEND in config.env):
#   whispercpp (default) — whisper.cpp turbo/Metal. Fast, fully local, no speaker labels.
#   whisperx             — WhisperX (faster-whisper + pyannote). Speaker diarization +
#                          word-level timestamps. Heavier (Python), needs HF token.
# Usage: transcribe.sh <media-file> [language]
#   language: auto (default) | zh | en | ... ; or hint via filename token  *.zh.*  /  *.en.*
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

# ---------------- Resolve project root + config ----------------
# ROOT is the repo dir (this script lives in $ROOT/bin/). No absolute paths hardcoded.
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Defaults (overridable in config.env)
BACKEND="whispercpp"    # whispercpp | whisperx
WHISPER=""              # path to whisper-cli  (set by setup.sh / config.env)
MODEL=""                # path to ggml model   (set by setup.sh / config.env)
DEFAULT_LANG="auto"     # auto-detect language; force per-file with arg2 or filename .zh./.en.
THREADS=4               # decode threads (≈ perf cores)
BEAM=5                  # turbo decode is ~free, so afford more beams for accuracy
# --- whisperx-only (set by setup-whisperx.sh) ---
WHISPERX_BIN=""         # path to whisperx CLI inside its venv
WHISPERX_MODEL="large-v3"
HF_TOKEN=""             # HuggingFace token (gated pyannote models); kept in config.env (gitignored)
MIN_SPEAKERS=""         # optional hint
MAX_SPEAKERS=""         # optional hint
WHISPERX_DEVICE="cpu"   # cpu | mps (mps is experimental on Apple Silicon)
WHISPERX_COMPUTE="int8" # int8 | float32

# Load user config if present (created by setup.sh)
[ -f "$ROOT/config.env" ] && . "$ROOT/config.env"
# ---------------------------------------------------------------

WORK="$ROOT/work"; OUT="$ROOT/output"; DONE="$ROOT/done"; LOGS="$ROOT/logs"
mkdir -p "$WORK" "$OUT" "$DONE" "$LOGS"

SRC="${1:?usage: transcribe.sh <media-file> [lang]}"
[ -f "$SRC" ] || { echo "not a file: $SRC" >&2; exit 1; }

base="$(basename "$SRC")"; stem="${base%.*}"

# language: arg2 > filename hint > default
lang="${2:-}"
if [ -z "$lang" ]; then
  case "$base" in
    *.zh.*|*_zh.*) lang="zh" ;;
    *.en.*|*_en.*) lang="en" ;;
    *)             lang="$DEFAULT_LANG" ;;
  esac
fi

ts(){ date '+%F %T'; }
fmt_dur(){ printf '%dm%02ds' $(( $1 / 60 )) $(( $1 % 60 )); }
notify(){ /usr/bin/osascript -e 'on run {t,m,s}' -e 'display notification m with title t sound name s' -e 'end run' "$1" "$2" "${3:-Glass}" >/dev/null 2>&1 || true; }

# one folder per file: output/<stem>/ holds transcripts + log + the original media
outdir="$OUT/$stem"; mkdir -p "$outdir"
log="$outdir/$stem.log"; : > "$log"
echo "[$(ts)] START src='$base' lang=$lang backend=$BACKEND" | tee -a "$log"

# wav named after the stem (no suffix) so whisperx output files come out as <stem>.{srt,...}
wav="$WORK/${stem}.wav"

# 1) ffmpeg: extract/convert to 16kHz mono PCM + loudness normalize (works for audio & video)
echo "[$(ts)] [1/2] ffmpeg → 16kHz mono + loudnorm" | tee -a "$log"
ffmpeg -y -hide_banner -i "$SRC" -vn -ac 1 -ar 16000 -af loudnorm -c:a pcm_s16le "$wav" >>"$log" 2>&1

SECONDS=0
if [ "$BACKEND" = "whisperx" ]; then
  # ---- 2) WhisperX: transcribe + align + diarize → speaker-labeled txt/srt/vtt/json ----
  [ -n "$WHISPERX_BIN" ] && [ -x "$WHISPERX_BIN" ] || { echo "whisperx not found: '$WHISPERX_BIN' (run setup-whisperx.sh)" >&2; rm -f "$wav"; exit 1; }
  [ -n "$HF_TOKEN" ] || { echo "HF_TOKEN empty — diarization needs a HuggingFace token (run setup-whisperx.sh)" >&2; rm -f "$wav"; exit 1; }
  echo "[$(ts)] [2/2] whisperx ($WHISPERX_MODEL, $WHISPERX_DEVICE/$WHISPERX_COMPUTE) → diarized $stem.{txt,srt,vtt,json}" | tee -a "$log"
  args=( "$wav" --model "$WHISPERX_MODEL" --diarize --hf_token "$HF_TOKEN"
         --device "$WHISPERX_DEVICE" --compute_type "$WHISPERX_COMPUTE"
         --output_dir "$outdir" --output_format all --print_progress True )
  [ "$lang" != "auto" ] && [ -n "$lang" ] && args+=( --language "$lang" )
  [ -n "$MIN_SPEAKERS" ] && args+=( --min_speakers "$MIN_SPEAKERS" )
  [ -n "$MAX_SPEAKERS" ] && args+=( --max_speakers "$MAX_SPEAKERS" )
  "$WHISPERX_BIN" "${args[@]}" >>"$log" 2>&1
else
  # ---- 2) whisper.cpp: transcribe → all formats into the per-file folder ----
  [ -n "$WHISPER" ] && [ -x "$WHISPER" ] || { echo "whisper-cli not found: '$WHISPER' (set WHISPER in config.env — run setup.sh)" >&2; rm -f "$wav"; exit 1; }
  [ -n "$MODEL" ]   && [ -f "$MODEL" ]   || { echo "model not found: '$MODEL' (set MODEL in config.env — run setup.sh)" >&2; rm -f "$wav"; exit 1; }
  prefix="$outdir/$stem"
  echo "[$(ts)] [2/2] whisper.cpp (turbo/Metal) → $stem.{txt,srt,vtt,json}" | tee -a "$log"
  "$WHISPER" -m "$MODEL" -f "$wav" -l "$lang" -t "$THREADS" \
    --beam-size "$BEAM" --temperature 0 --no-fallback --max-context 0 --max-len 80 \
    --output-txt --output-srt --output-vtt --output-json -of "$prefix" >>"$log" 2>&1
fi
dur=$SECONDS

# 3) tidy up: move original into its folder, remove temp wav
mv -f "$SRC" "$outdir/" 2>/dev/null || true
rm -f "$wav"
echo "[$(ts)] DONE in ${dur}s → $outdir/  (txt/srt/vtt/json + original)" | tee -a "$log"

# 4) desktop notification (Notification Center banner)
notify "✅ 逐字稿完成" "$base （耗時 $(fmt_dur "$dur")）" "Glass"
