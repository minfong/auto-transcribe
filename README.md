**English** | [繁體中文](README.zh-TW.md)

# auto-transcribe

Drop an audio or video file into a folder → get a transcript back automatically.

A tiny, fully-local transcription pipeline for **macOS (Apple Silicon)**. It watches an
`inbox/` folder; whenever a media file lands there it converts the audio with **ffmpeg**,
transcribes it with **[whisper.cpp](https://github.com/ggml-org/whisper.cpp)** (large-v3-turbo,
Metal-accelerated), and drops the result into `output/`. No cloud, no API keys, no data leaves
your Mac.

Each input produces a folder `output/<name>/` containing:

| file | what it is |
|------|------------|
| `.txt` | plain transcript |
| `.srt` | subtitles (with timestamps) |
| `.vtt` | web subtitles |
| `.json` | segments + timing (for tooling) |
| `.log` | per-file processing log |
| original | the source file, moved here when done |

---

## Requirements

- macOS on **Apple Silicon** (M1/M2/M3/M4) — uses Metal, `launchd`, and Notification Center
- [Homebrew](https://brew.sh) installed (`setup.sh` checks for it)
- ~2 GB free disk for the model + whisper.cpp build

---

## Install (one command)

```bash
git clone https://github.com/minfong/auto-transcribe.git
cd auto-transcribe
./setup.sh
```

`setup.sh` is idempotent — safe to re-run. It will:

1. Install **ffmpeg** via Homebrew (skips if present)
2. Clone & build **whisper.cpp** with Metal into `~/whisper.cpp` (skips if present)
3. Download the **large-v3-turbo-q5_0** model (~550 MB)
4. Write `config.env` with the detected paths + create the `inbox/output/...` folders
5. Install & load the **launchd** watcher (`com.auto-transcribe`)

> Want whisper.cpp somewhere else? `WHISPER_DIR=/path ./setup.sh`

---

## Use it

Just drop a file into `inbox/`:

```bash
cp ~/Downloads/meeting.m4a inbox/
```

Within a few seconds the watcher picks it up. When it's done you'll get a
**✅ 逐字稿完成** notification and a new folder under `output/meeting/`.

**Force a language** (default is auto-detect) two ways:

```bash
# by filename hint
cp talk.zh.mp4 inbox/        # → Chinese
cp talk.en.mp3 inbox/        # → English

# or run one file manually, bypassing the watcher
bin/transcribe.sh /path/to/file.mp3 zh
```

Supported inputs: mp3, mp4, m4a, wav, aac, flac, mov, mkv, webm, ogg, opus, m4v, avi, aiff, wma.

---

## Speaker diarization (optional)

The default backend (whisper.cpp) is fast and fully local but does **not** label who is
speaking. For multi-speaker meetings/interviews you can switch to the **WhisperX** backend,
which adds **speaker labels** (`[SPEAKER_00]`, `[SPEAKER_01]`, …) and **word-level
timestamps** via faster-whisper + pyannote.

It's opt-in — the default pipeline is untouched until you run:

```bash
./setup-whisperx.sh
```

This creates a separate Python venv, installs WhisperX, and flips `BACKEND` to `whisperx`
in `config.env`. **One-time manual prerequisites** (the pyannote models are gated and can't
be auto-accepted):

1. Create a free HuggingFace token: https://huggingface.co/settings/tokens
2. Click **Agree** on both model pages:
   - https://huggingface.co/pyannote/speaker-diarization-3.1
   - https://huggingface.co/pyannote/segmentation-3.0
3. Run `./setup-whisperx.sh` and paste the token when prompted (input is hidden, stored
   only in the gitignored `config.env`).

Trade-offs vs the default backend:

| | whisper.cpp (default) | whisperx (opt-in) |
|---|---|---|
| Speaker labels | ❌ | ✅ |
| Word-level timestamps | ❌ (segment-level) | ✅ |
| Speed on Apple Silicon | fast (Metal) | slower (CPU/int8) |
| Dependencies | ffmpeg + whisper.cpp only | + Python, PyTorch, pyannote, HF token |

Switch back anytime: set `BACKEND="whispercpp"` in `config.env`. If you know the number of
speakers, set `MIN_SPEAKERS` / `MAX_SPEAKERS` in `config.env` for better results.

### Hardware requirements (read before enabling diarization)

The **default whisper.cpp backend is light** — the turbo model runs in ~2 GB RAM and works
fine on any 8 GB Apple Silicon Mac.

The **WhisperX backend is heavy**. It runs on CPU on Apple Silicon (no Metal), loads a full
Whisper model **plus** the pyannote diarization models at once, and the install adds ~5–7 GB
of disk (PyTorch + models downloaded on first run).

| Your Mac | Recommended `WHISPERX_MODEL` | Notes |
|----------|------------------------------|-------|
| **8 GB RAM** | `medium` (or `small`) | `large-v3` will swap hard and may run out of memory on long files. Use `WHISPERX_COMPUTE="int8"`, keep clips short, and free up disk first (the venv + models need ~5–7 GB). |
| **16 GB RAM** | `large-v3` | Comfortable. |
| **24 GB+ RAM** | `large-v3` | Ideal; good for long meetings. |

So: keep diarization for the machine that can afford it. If you have a beefier Mac (e.g. a
Mac mini / Studio), run the WhisperX backend there and keep the lightweight whisper.cpp
backend on a laptop. Set the model in `config.env`:

```bash
WHISPERX_MODEL="medium"     # on an 8 GB machine
```

---

## Check on it

```bash
launchctl list | grep auto-transcribe   # is the watcher loaded?
tail -f logs/dispatch.log               # live processing log
```

- A file that fails transcription is moved to `failed/` (with a ⚠️ notification) so the
  inbox never gets wedged.
- Only one file is processed at a time (an atomic lock prevents overlap); a stale lock
  older than 6h is auto-cleared.

---

## Configure

Edit `config.env` (created by `setup.sh`) to tune behavior:

| key | default | meaning |
|-----|---------|---------|
| `WHISPER` | `~/whisper.cpp/build/bin/whisper-cli` | path to the whisper.cpp binary |
| `MODEL` | `~/whisper.cpp/models/ggml-large-v3-turbo-q5_0.bin` | GGML model path |
| `DEFAULT_LANG` | `auto` | `auto` / `zh` / `en` / `ja` / … |
| `THREADS` | `4` | decode threads (≈ performance cores) |
| `BEAM` | `5` | beam size — higher = a bit more accurate |

See `config.env.example` for the template.

---

## Uninstall

```bash
launchctl unload ~/Library/LaunchAgents/com.auto-transcribe.plist
rm ~/Library/LaunchAgents/com.auto-transcribe.plist
```

The repo folder and `~/whisper.cpp` can then be deleted normally.

---

## How it works

```
inbox/file.mp4
   │  (launchd WatchPaths fires)
   ▼
watch-dispatch.sh   ── single-instance lock, waits for the copy to finish,
   │                   filters to known media extensions
   ▼
transcribe.sh
   │  1) ffmpeg → 16 kHz mono PCM + loudness normalize
   │  2) whisper.cpp (turbo / Metal, beam search) → txt/srt/vtt/json
   │  3) move original into output/<name>/, clean temp wav
   ▼
output/file/  (transcripts + original + log)  ✅ notification
```

`launchd` also sweeps every 10 minutes and on login, so nothing dropped while the Mac
was asleep is ever stranded.
