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
