[English](README.md) | **繁體中文**

# auto-transcribe

把一個音檔或影片丟進資料夾 → 自動拿回逐字稿。

一個極簡、**全本地**的轉錄管線，給 **macOS（Apple Silicon）**。它監看 `inbox/` 資料夾；
只要有媒體檔落進去，就用 **ffmpeg** 轉檔，再用
**[whisper.cpp](https://github.com/ggml-org/whisper.cpp)**（large-v3-turbo 模型、Metal 加速）
轉錄，結果丟進 `output/`。不上雲、不需 API key、資料不離開你的 Mac。

每個輸入會產生一個資料夾 `output/<檔名>/`，內含：

| 檔案 | 內容 |
|------|------|
| `.txt` | 純文字逐字稿 |
| `.srt` | 字幕（含時間碼） |
| `.vtt` | 網頁字幕 |
| `.json` | 分段 + 時間資訊（給工具用） |
| `.log` | 該檔的處理紀錄 |
| 原始檔 | 處理完移進這個資料夾 |

---

## 系統需求

- macOS、**Apple Silicon**（M1/M2/M3/M4）— 會用到 Metal、`launchd`、通知中心
- 已安裝 [Homebrew](https://brew.sh)（`setup.sh` 會檢查）
- 約 2 GB 可用空間（模型 + whisper.cpp build）

---

## 安裝（一行指令）

```bash
git clone https://github.com/minfong/auto-transcribe.git
cd auto-transcribe
./setup.sh
```

`setup.sh` 可重複執行（冪等）。它會：

1. 用 Homebrew 安裝 **ffmpeg**（已有則略過）
2. clone 並用 Metal build **whisper.cpp** 到 `~/whisper.cpp`（已有則略過）
3. 下載 **large-v3-turbo-q5_0** 模型（約 550 MB）
4. 寫出帶有偵測到路徑的 `config.env` + 建立 `inbox/output/...` 等資料夾
5. 安裝並載入 **launchd** 監看器（`com.auto-transcribe`）

> 想把 whisper.cpp 裝在別處？`WHISPER_DIR=/路徑 ./setup.sh`

---

## 開始使用

直接把檔案丟進 `inbox/`：

```bash
cp ~/Downloads/meeting.m4a inbox/
```

幾秒內監看器就會接手。完成時你會收到 **✅ 逐字稿完成** 通知，
`output/meeting/` 底下就會出現新資料夾。

**指定語言**（預設是自動偵測）有兩種方式：

```bash
# 用檔名提示
cp talk.zh.mp4 inbox/        # → 中文
cp talk.en.mp3 inbox/        # → 英文

# 或手動單檔執行，跳過監看器
bin/transcribe.sh /path/to/file.mp3 zh
```

支援輸入格式：mp3、mp4、m4a、wav、aac、flac、mov、mkv、webm、ogg、opus、m4v、avi、aiff、wma。

---

## 講者分離（選用）

預設後端（whisper.cpp）快又全本地，但**不會標出是誰在說話**。多人會議／訪談可以切到
**WhisperX** 後端，透過 faster-whisper + pyannote 加上**講者標籤**（`[SPEAKER_00]`、
`[SPEAKER_01]`…）與**字級時間碼**。

這是 opt-in —— 在你執行下面這行之前，預設管線完全不動：

```bash
./setup-whisperx.sh
```

它會另建一個獨立的 Python venv、裝 WhisperX、並把 `config.env` 的 `BACKEND` 切成
`whisperx`。**一次性的手動前置**（pyannote 模型是 gated、無法自動接受授權）：

1. 申請一個免費的 HuggingFace token：https://huggingface.co/settings/tokens
2. 到下面兩個模型頁各按一次 **Agree**：
   - https://huggingface.co/pyannote/speaker-diarization-3.1
   - https://huggingface.co/pyannote/segmentation-3.0
3. 執行 `./setup-whisperx.sh`，提示時貼上 token（輸入隱藏，只存進已 gitignore 的
   `config.env`）。

與預設後端的取捨：

| | whisper.cpp（預設） | whisperx（選用） |
|---|---|---|
| 講者標籤 | ❌ | ✅ |
| 字級時間碼 | ❌（segment 級） | ✅ |
| Apple Silicon 速度 | 快（Metal） | 較慢（CPU/int8） |
| 依賴 | 只要 ffmpeg + whisper.cpp | + Python、PyTorch、pyannote、HF token |

隨時切回：在 `config.env` 設 `BACKEND="whispercpp"`。若知道講者人數，在 `config.env`
設 `MIN_SPEAKERS` / `MAX_SPEAKERS` 可得到更好結果。

### 硬體需求（啟用分離前先讀）

**預設 whisper.cpp 後端很輕** —— turbo 模型約 2 GB RAM 就能跑，任何 8 GB 的 Apple
Silicon Mac 都沒問題。

**WhisperX 後端很重**。它在 Apple Silicon 上是用 CPU 跑（不吃 Metal），會同時載入一整個
Whisper 模型**外加** pyannote 分離模型，安裝還要多 ~5–7 GB 磁碟（PyTorch + 首次執行下載
的模型）。

| 你的 Mac | 建議的 `WHISPERX_MODEL` | 說明 |
|----------|------------------------|------|
| **8 GB RAM** | `medium`（或 `small`） | `large-v3` 會狂吃 swap、長檔可能記憶體不足。請用 `WHISPERX_COMPUTE="int8"`、只處理短檔、並先清出磁碟（venv + 模型需 ~5–7 GB）。 |
| **16 GB RAM** | `large-v3` | 順暢。 |
| **24 GB 以上** | `large-v3` | 最理想，適合長會議。 |

所以：把分離留給扛得動的機器。若你有更強的 Mac（例如 Mac mini / Studio），就在那台跑
WhisperX 後端，筆電上保留輕量的 whisper.cpp 後端。在 `config.env` 設模型：

```bash
WHISPERX_MODEL="medium"     # 8 GB 機器
```

---

## 查看狀態

```bash
launchctl list | grep auto-transcribe   # 監看器有載入嗎？
tail -f logs/dispatch.log               # 即時處理紀錄
```

- 轉錄失敗的檔案會移到 `failed/`（並發 ⚠️ 通知），inbox 永遠不會被卡死。
- 一次只處理一個檔案（原子鎖防止重疊）；超過 6 小時的殘留鎖會自動清除。

---

## 設定

編輯 `config.env`（由 `setup.sh` 產生）來調整行為：

| 鍵 | 預設 | 意義 |
|-----|---------|---------|
| `WHISPER` | `~/whisper.cpp/build/bin/whisper-cli` | whisper.cpp 執行檔路徑 |
| `MODEL` | `~/whisper.cpp/models/ggml-large-v3-turbo-q5_0.bin` | GGML 模型路徑 |
| `DEFAULT_LANG` | `auto` | `auto` / `zh` / `en` / `ja` / … |
| `THREADS` | `4` | 解碼執行緒（≈ 效能核心數） |
| `BEAM` | `5` | beam 大小 — 越大稍微越準 |

範本見 `config.env.example`。

---

## 解除安裝

```bash
launchctl unload ~/Library/LaunchAgents/com.auto-transcribe.plist
rm ~/Library/LaunchAgents/com.auto-transcribe.plist
```

之後 repo 資料夾與 `~/whisper.cpp` 可正常刪除。

---

## 運作原理

```
inbox/file.mp4
   │  （launchd WatchPaths 觸發）
   ▼
watch-dispatch.sh   ── 單一實例鎖、等檔案複製完成、
   │                   只篩已知媒體副檔名
   ▼
transcribe.sh
   │  1) ffmpeg → 16 kHz 單聲道 PCM + 響度正規化
   │  2) whisper.cpp（turbo / Metal、beam search）→ txt/srt/vtt/json
   │  3) 原始檔移進 output/<檔名>/、清掉暫存 wav
   ▼
output/file/  （逐字稿 + 原始檔 + log）  ✅ 通知
```

`launchd` 還會每 10 分鐘 + 每次登入時掃一遍，所以 Mac 睡著時丟進來的檔案也不會被漏掉。
