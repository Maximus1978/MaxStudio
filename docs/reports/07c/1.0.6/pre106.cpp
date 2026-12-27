#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <cstdio>
#include <vector>
#include <string>
using Microsoft::WRL::ComPtr;
#define CHK(x) do{auto hr=(x);if(FAILED(hr)){printf("failure %08lx line %d\n",hr,__LINE__);return 2;}}while(0)
int wmain(int argc,wchar_t**argv){
 if(argc!=3)return 1;
 CHK(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
 ComPtr<IMMDeviceEnumerator> en;CHK(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&en)));
 ComPtr<IMMDeviceCollection> col;CHK(en->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&col));
 UINT n;col->GetCount(&n);
 ComPtr<IMMDevice> dev;
 for(UINT i=0;i<n;++i){ComPtr<IMMDevice>d;col->Item(i,&d);ComPtr<IPropertyStore> props;CHK(d->OpenPropertyStore(STGM_READ,&props));
 PROPVARIANT v{};CHK(props->GetValue(PKEY_Device_FriendlyName,&v));if(v.vt==VT_LPWSTR&&wcsstr(v.pwszVal,argv[1]))dev=d;PropVariantClear(&v);}
 if(!dev)return 3;
 ComPtr<IAudioClient> c;CHK(dev->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)c.GetAddressOf()));
 WAVEFORMATEX* fmt;CHK(c->GetMixFormat(&fmt));
 if(fmt->wBitsPerSample!=32)return 4;
 CHK(c->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK,1000000,0,fmt,nullptr));
 ComPtr<IAudioCaptureClient> capture;CHK(c->GetService(IID_PPV_ARGS(&capture)));
 std::vector<float> samples;
 auto start=GetTickCount64();CHK(c->Start());
 std::wstring prefix=argv[2];auto f=_wfopen((prefix+L".ready").c_str(),L"w");if(!f)return 5;
 fprintf(f,"%u %u %llu",fmt->nSamplesPerSec,fmt->nChannels,start);fclose(f);
 UINT64 first=0,prev=0;int drops=0;
 while(GetTickCount64()-start<5400){
  UINT32 frames;CHK(capture->GetNextPacketSize(&frames));if(!frames){Sleep(2);continue;}
  BYTE* buf;DWORD flags;UINT64 pos,time;CHK(capture->GetBuffer(&buf,&frames,&flags,&pos,&time));
  if(samples.empty())first=time;else if(prev!=pos)++drops;
  prev=pos+frames;
  size_t idx=samples.size();samples.resize(idx+frames);
  if(!(flags&AUDCLNT_BUFFERFLAGS_SILENT))for(unsigned i=0;i<frames;i++)samples[idx+i]=((float*)buf)[i*fmt->nChannels];
  CHK(capture->ReleaseBuffer(frames));
 }
 c->Stop();printf("rate=%d frames=%zu gaps=%d\n",fmt->nSamplesPerSec,samples.size(),drops);
 f=_wfopen((prefix+L".f32").c_str(),L"wb");if(!f)return 6;
 fwrite(samples.data(),sizeof(float),samples.size(),f);fclose(f);
 return samples.empty()?7:0;
}
