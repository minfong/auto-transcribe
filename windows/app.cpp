#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>
#include <map>
#include <algorithm>
#include <string>
#include <cwctype>
namespace fs=std::filesystem;
using namespace std;
using P=fs::path;
HWND win,statusBox,langBox,watchBox;
P root,last;
bool busy=false;
wstring notice;
map<P,pair<uintmax_t,long long>> seen,finished;
const wchar_t *title=L"Auto Transcribe  本機逐字稿";
wstring extension(P f){
 auto e=f.extension().wstring();
 for(auto& c:e)c=towlower(c);
 return e;
}
bool supported(P f){
 auto e=extension(f);
 return e==L".mp3"||e==L".wav"||e==L".flac"||e==L".ogg"||e==L".mp4"||e==L".m4a";
}
bool launch(P exe,wstring args,P log){
 SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
 HANDLE out=CreateFileW(log.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(out==INVALID_HANDLE_VALUE)return false;
 STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;
 si.hStdError=si.hStdOutput=out;
 si.hStdInput=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
 PROCESS_INFORMATION pi{};
 auto cmd=L"\""+exe.wstring()+L"\" "+args;
 BOOL ok=CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,root.c_str(),&si,&pi);
 CloseHandle(out);CloseHandle(si.hStdInput);
 if(!ok)return false;
 CloseHandle(pi.hThread);
 if(exe.filename()==L"decode.exe"){
  // Bound an unresponsive codec, but allow long recordings while PCM grows.
  uintmax_t prev=0;
  while(WaitForSingleObject(pi.hProcess,30000)==WAIT_TIMEOUT){
   error_code ec;
   auto size=fs::file_size(log.parent_path()/L"input.wav",ec);
   if(ec||size<=prev){
    TerminateProcess(pi.hProcess,7);
    WaitForSingleObject(pi.hProcess,5000);
    CloseHandle(pi.hProcess);return false;
   }
   prev=size;
  }
 }else WaitForSingleObject(pi.hProcess,INFINITE);
 DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);
 return code==0;
}
// Keep raw files. Windows character conversion is not semantic correction.
void reviewCopy(P dir){
 ifstream raw(dir/L"transcript.txt",ios::binary);
 string u((istreambuf_iterator<char>(raw)),{});
 int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,u.data(),(int)u.size(),nullptr,0);
 if(n<=0)return;
 wstring w(n,0);MultiByteToWideChar(CP_UTF8,0,u.data(),(int)u.size(),w.data(),n);
 int m=LCMapStringEx(L"zh-TW",LCMAP_TRADITIONAL_CHINESE,w.data(),n,nullptr,0,nullptr,nullptr,0);
 if(m<=0)return;
 wstring dest(m,0);
 if(!LCMapStringEx(L"zh-TW",LCMAP_TRADITIONAL_CHINESE,w.data(),n,dest.data(),m,nullptr,nullptr,0))return;
 int bytes=WideCharToMultiByte(CP_UTF8,0,dest.data(),m,nullptr,0,nullptr,nullptr);
 if(!bytes)return;
 string txt(bytes,0);WideCharToMultiByte(CP_UTF8,0,dest.data(),m,txt.data(),bytes,nullptr,nullptr);
 ofstream out(dir/L"review-zh-TW.txt",ios::binary);out<<"\xef\xbb\xbf"<<txt;
 out.close();if(!out)throw L"請檢查磁碟空間。";
}
void audit(P dir){
 ifstream in(dir/L"transcript.srt");
 ofstream out(dir/L"check-times.txt",ios::binary);
 out<<"\xef\xbb\xbf"<<"以下為至少 3 秒的字幕空檔，可能是停頓或漏字，請回聽。末段和字幕內部仍需人工檢查。\r\n";
 int lastEnd=0;string line;
 while(getline(in,line)){
  int a,b,c,d,e,f,g,h;
  if(sscanf(line.c_str(),"%d:%d:%d,%d --> %d:%d:%d,%d",&a,&b,&c,&d,&e,&f,&g,&h)!=8)continue;
  int begin=((a*60+b)*60+c)*1000+d;
  if(begin-lastEnd>=3000)out<<lastEnd/1000<<" 秒 至 "<<begin/1000<<" 秒\r\n";
  lastEnd=((e*60+f)*60+g)*1000+h;
 }
 out.close();if(!out)throw L"請檢查磁碟空間。";
}
struct Temp {
 P job;
 ~Temp(){error_code ec;fs::remove_all(job,ec);}
};
P process(const P& f,wstring lang){
 if(!supported(f)||!fs::is_regular_file(f)||!fs::file_size(f))throw L"請選擇非空白的 MP3、WAV、FLAC、OGG、M4A 或 MP4。";
 if(!fs::exists(L"engine/whisper-cli.exe")||!fs::exists(L"engine/ggml-base.bin")||fs::file_size(L"engine/ggml-base.bin")!=147951465)throw L"找不到完整引擎或模型，請先解壓縮整包檔案。";
 if(fs::file_size(f)>1024ULL*1024*1024)throw L"檔案超過 1 GB，請先分段。";
 fs::create_directories("work");fs::create_directories("output");
 wstring id=to_wstring(GetCurrentProcessId())+L"_"+to_wstring(GetTickCount64());
 P job=P(L"work")/id;
 if(!fs::create_directory(job))throw L"暫存目錄建立失敗。";
 Temp guard{job};
 auto e=extension(f);P audio=job/(L"input"+e);
 if(e==L".mp4"||e==L".m4a"){
  audio=job/L"input.wav";
  if(!launch(root/L"engine/decode.exe",L"\""+f.wstring()+L"\" "+audio.wstring(),job/L"decode.log"))
    throw L"Windows 無法解碼此影音檔，請改用 MP3 或 WAV。";
 }else fs::copy_file(f,audio);
 auto dest=(job/L"transcript").wstring();
 if(!launch(root/L"engine/whisper-cli.exe",L"-ng -m engine/ggml-base.bin -t 4 -bs 1 -bo 1 -l "+lang+L" -f "+audio.wstring()+L" -otxt -osrt -ovtt -oj -of "+dest,job/L"run.log"))
  throw L"辨識失敗。請檢查程式執行權限或換一個音檔。";
 fs::create_directory(job/L"ready");
 for(auto ext:{L".txt",L".srt",L".vtt",L".json"}){
  P from=dest+ext;
  if(!fs::exists(from)||!fs::file_size(from))throw L"沒有辨識出內容，請確認音檔是否可播放且有說話聲。";
  fs::rename(from,job/L"ready"/from.filename());
 }
 audit(job/L"ready");
 if(lang!=L"en")reviewCopy(job/L"ready");
 fs::rename(job/L"run.log",job/L"ready/run.log");
 P dir=P(L"output")/f.stem();
 for(int k=2;fs::exists(dir);k++)dir=P(L"output")/(f.stem().wstring()+L" ("+to_wstring(k)+L")");
 fs::rename(job/L"ready",dir);
 return fs::absolute(dir);
}
bool perform(P f,int lang){
 try{
  last=process(f,lang==1?L"auto":lang==2?L"en":L"zh");
  notice=L"已完成初稿。請核對人名、金額與時間碼間的漏句。";
  return true;
 }catch(const wchar_t *msg){notice=msg;}
 catch(...){notice=L"無法讀寫。請確認資料夾可寫、路徑不過長且磁碟空間充足。";}
 return false;
}
void start(P f,bool demo=false){
 if(busy)return;
 busy=true;
 for(int i:{1,2,4,5})EnableWindow(GetDlgItem(win,i),FALSE);
 SetWindowTextW(statusBox,(L"正在本機辨識，請稍候…  "+f.filename().wstring()).c_str());
 int lang=demo?2:SendMessageW(langBox,CB_GETCURSEL,0,0);
 thread([f,lang]{bool ok=perform(f,lang);PostMessageW(win,WM_APP+1,ok,0);}).detach();
}
void scan(){
 if(busy||SendMessageW(watchBox,BM_GETCHECK,0,0)!=BST_CHECKED)return;
 try{
  for(auto& a:fs::directory_iterator(root/L"inbox")){
   if(!a.is_regular_file()||a.is_symlink()||!supported(a.path()))continue;
   auto f=a.path();
   auto key=make_pair(a.file_size(),(long long)a.last_write_time().time_since_epoch().count());
   if(finished[f]==key)continue;
   if(seen[f]!=key){seen[f]=key;continue;}
   HANDLE h=CreateFileW(f.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
   if(h==INVALID_HANDLE_VALUE)continue;
   CloseHandle(h);finished[f]=key;start(f);return;
  }
 }catch(...){SetWindowTextW(statusBox,L"請檢查 inbox 資料夾。");}
}
void openFolder(P dir){ShellExecuteW(win,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL);}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
 switch(m){
 case WM_COMMAND:switch(LOWORD(w)){
 case 1:{wchar_t file[4096]={};OPENFILENAMEW d{};d.lStructSize=sizeof(d);d.hwndOwner=h;d.lpstrFile=file;d.nMaxFile=4096;d.lpstrFilter=L"影音檔案\0*.mp3;*.wav;*.flac;*.ogg;*.mp4;*.m4a\0\0";d.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
 if(GetOpenFileNameW(&d))start(file);break;}
 case 2:start(root/L"sample.mp3",true);break;
 case 3:openFolder(root/L"inbox");break;
 case 6:openFolder(root/L"output");break;
 }return 0;
 case WM_TIMER:scan();return 0;
 case WM_APP+1:busy=false;
 for(int i:{1,2,4,5})EnableWindow(GetDlgItem(h,i),TRUE);
 SetWindowTextW(statusBox,notice.c_str());
 if(w)openFolder(last);else MessageBoxW(h,notice.c_str(),title,MB_ICONWARNING);return 0;
 case WM_CLOSE:if(busy){MessageBoxW(h,L"請等目前檔案完成再關閉。",title,0);return 0;}break;
 case WM_DESTROY:PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(h,m,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int){
 wchar_t module[4096];GetModuleFileNameW(nullptr,module,4096);
 root=P(module).parent_path();
 int argc;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
 bool batch=argc==3&&wstring(argv[1])==L"--file";
 try{fs::current_path(root);fs::create_directories("inbox");fs::create_directories("output");}
 catch(...){if(!batch)MessageBoxW(nullptr,L"請先解壓縮全部，並使用可寫入的資料夾。",title,0);return 2;}
 if(batch)return perform(fs::absolute(argv[2]),0)?0:1;
 WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.lpszClassName=L"AutoTranscribe";wc.hInstance=instance;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassW(&wc);
 win=CreateWindowW(wc.lpszClassName,title,WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,616,425,nullptr,nullptr,instance,nullptr);
 if(!win)return 3;
 auto font=CreateFontW(-18,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,0,0,L"Microsoft JhengHei UI");
 auto ui=[&](int id,const wchar_t* cls,const wchar_t* text,int x,int y,int width,int height,DWORD flags=0){
 auto h=CreateWindowW(cls,text,WS_CHILD|WS_VISIBLE|flags,x,y,width,height,win,(HMENU)(INT_PTR)id,instance,nullptr);
 SendMessageW(h,WM_SETFONT,(WPARAM)font,TRUE);return h;};
 ui(0,L"STATIC",L"本機逐字稿     /     Whisper base",26,22,530,30);
 ui(0,L"STATIC",L"選擇錄音，或先用範例試跑。檔案留在你的電腦。",26,61,545,32);
 langBox=ui(4,L"COMBOBOX",L"",28,115,143,135,CBS_DROPDOWNLIST);
 for(auto v:{L"中文",L"自動偵測",L"英文"})SendMessageW(langBox,CB_ADDSTRING,0,(LPARAM)v);
 SendMessageW(langBox,CB_SETCURSEL,0,0);
 ui(1,L"BUTTON",L"選檔並開始",184,103,196,52,BS_DEFPUSHBUTTON);
 ui(2,L"BUTTON",L"試跑英文範例",393,103,175,52);
 watchBox=ui(5,L"BUTTON",L"開啟期間自動處理 inbox 內的影音檔",28,182,540,32,BS_AUTOCHECKBOX);
 ui(3,L"BUTTON",L"開啟 inbox",28,234,258,44);
 ui(6,L"BUTTON",L"查看所有結果",300,234,268,44);
 statusBox=ui(0,L"STATIC",L"就緒。完成時會自動開啟結果資料夾。",28,306,545,65);
 SetTimer(win,1,4000,nullptr);ShowWindow(win,SW_SHOW);
 MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
 return 0;
}
