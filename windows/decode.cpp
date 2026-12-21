// Decode the first audio stream with the Windows Media Foundation codecs.
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
using Microsoft::WRL::ComPtr;
static void check(HRESULT h){if(FAILED(h))throw h;}
int wmain(int n,wchar_t** v){
 if(n!=3)return 1;
 try{
 check(CoInitializeEx(nullptr,COINIT_MULTITHREADED));check(MFStartup(MF_VERSION));
 {
 ComPtr<IMFSourceReader> r;check(MFCreateSourceReaderFromURL(v[1],nullptr,&r));
 const DWORD stream=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
 check(r->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE));
 check(r->SetStreamSelection(stream,TRUE));
 ComPtr<IMFMediaType> fmt,actual;
 check(MFCreateMediaType(&fmt));check(fmt->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio));
 check(fmt->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM));check(fmt->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16));
 check(r->SetCurrentMediaType(stream,nullptr,fmt.Get()));check(r->GetCurrentMediaType(stream,&actual));
 UINT32 hz,ch,bits;
 check(actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&hz));check(actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&ch));check(actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits));
 if(bits!=16||ch>2||!ch||!hz)return 2;
 std::ofstream o(std::filesystem::path(v[2]),std::ios::binary);
 auto word=[&](DWORD x,int bytes=4){o.write((char*)&x,bytes);};
 o.write("RIFF",4);word(0);o.write("WAVEfmt ",8);word(16);word(1,2);word(ch,2);word(hz);word(hz*2*ch);word(2*ch,2);word(16,2);o.write("data",4);word(0);
 DWORD size=0;
 for(;;){
 DWORD flags=0;ComPtr<IMFSample> s;
 check(r->ReadSample(stream,0,nullptr,&flags,nullptr,&s));
 if(flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))return 3;
 if(s){
 ComPtr<IMFMediaBuffer> buf;check(s->ConvertToContiguousBuffer(&buf));BYTE* data;DWORD len;
 check(buf->Lock(&data,nullptr,&len));o.write((char*)data,len);check(buf->Unlock());
 if(!o||len>2000000000u-size)return 4;size+=len;
 }
 if(flags&MF_SOURCE_READERF_ENDOFSTREAM)break;
 }
 o.seekp(4);word(size+36);o.seekp(40);word(size);o.close();if(!o||!size)return 5;
 }
 MFShutdown();CoUninitialize();return 0;
 }catch(...){return 6;}
}
