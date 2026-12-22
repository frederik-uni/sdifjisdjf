#include "EncoderCapabilities.h"
#include <Windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mftransform.h>
#include <string>
namespace phonevideo {
std::string encoderCapabilities(const std::string& active){
 const auto unavailable=[&](const char* probe){return "{\"active\":\""+active+"\",\"probe\":\""+probe+"\",\"hardwareCandidates\":0}";};
 const auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 if(FAILED(com)&&com!=RPC_E_CHANGED_MODE)return unavailable("com-unavailable");
 struct ComGuard {HRESULT hr; ~ComGuard(){if(SUCCEEDED(hr))CoUninitialize();}} cg{com};
 struct Library {HMODULE h=LoadLibraryW(L"mfplat.dll"); ~Library(){if(h)FreeLibrary(h);}} lib;
 if(!lib.h)return unavailable("mf-unavailable");
 auto startup=reinterpret_cast<decltype(&MFStartup)>(GetProcAddress(lib.h,"MFStartup"));
 auto shutdown=reinterpret_cast<decltype(&MFShutdown)>(GetProcAddress(lib.h,"MFShutdown"));
 auto enumerate=reinterpret_cast<decltype(&MFTEnumEx)>(GetProcAddress(lib.h,"MFTEnumEx"));
 if(!startup||!shutdown||!enumerate||FAILED(startup(MF_VERSION,MFSTARTUP_FULL)))return unavailable("mf-unavailable");
 struct MFGuard {decltype(&MFShutdown) fn; ~MFGuard(){fn();}} mg{shutdown};
 MFT_REGISTER_TYPE_INFO output{MFMediaType_Video,MFVideoFormat_H264};
 IMFActivate** candidates=nullptr; UINT32 count=0;
 const auto hr=enumerate(MFT_CATEGORY_VIDEO_ENCODER,MFT_ENUM_FLAG_HARDWARE,nullptr,&output,&candidates,&count);
 if(candidates){for(UINT32 i=0;i<count;++i)if(candidates[i])candidates[i]->Release();CoTaskMemFree(candidates);}
 return "{\"active\":\""+active+"\",\"probe\":\""+(SUCCEEDED(hr)?"enumerated":"enumeration-failed")+"\",\"hardwareCandidates\":"+std::to_string(SUCCEEDED(hr)?count:0)+"}";
}
}
