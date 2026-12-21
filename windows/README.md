# Auto Transcribe for Windows x64

獨立的 Windows 可攜版，與現有 macOS 腳本並存。學員從核准的 ZIP 解壓後開啟 AutoTranscribe.exe。操作方式見 START.txt。此版本未簽章。沒有安裝服務、開機常駐或雲端 API。

## 從原始碼建立

建置環境為 macOS、CMake、Bash 與 LLVM-MinGW 20261215 UCRT。準備獨立且乾淨的建置目錄。
* [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215) macos-universal UCRT 壓縮檔 SHA-256 為 b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c。
* [whisper.cpp](https://github.com/ggml-org/whisper.cpp/tree/96ec4d9823e9d0211944172da35f9f29134af990) v1.9.6，MIT。
* [多語 base](https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.bin) SHA-256 為 60ed5bc3dd14eea856493d334349b405782ddcaf0028d4b5df4088345fba2efe。OpenAI Whisper 權重採 MIT 授權。
* SAMPLE 需使用有權分發的短 MP3。預設範例取自 [whisper.cpp 的 samples/jfk.mp3](https://github.com/ggml-org/whisper.cpp/blob/96ec4d9823e9d0211944172da35f9f29134af990/samples/jfk.mp3)，範例按鈕固定用英文。

```sh
SDK=/absolute/llvm-mingw ENGINE=/absolute/whisper.cpp MODEL=/absolute/ggml-base.bin SAMPLE=/absolute/whisper.cpp/samples/jfk.mp3 bash build.sh
```

打包前確認 AutoTranscribe 的 inbox 和 output 為空，無任何真實工作檔。僅分發該資料夾及其中的授權文件。不需編譯的使用者請取得已建置 ZIP。Windows 預設使用四條 CPU 執行緒，停用 AVX 專屬編譯選項，不需要獨立顯示卡。影音解碼採獨立程式呼叫 Windows Media Foundation。請用 MP3 作課堂基準。

## 驗收

在已核准的 Windows x64 電腦解壓縮，依 START.txt 試跑。檢查程式有無連網需求、檢視繁體副本與字幕、重複試跑不覆寫、在 inbox 放入兩個檔案逐一處理，確認取消勾選後停止接收新檔。加測中文及空格路徑。若需使用 M4A、MP4，請用該機實際錄音測試。CLI 驗收請在程式所在資料夾以自備中文檔執行 AutoTranscribe.exe --file meeting.mp3，成功回傳 0。學員操作無需指令。
