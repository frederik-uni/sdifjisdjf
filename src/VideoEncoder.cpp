#include "VideoEncoder.h"
#include "StreamLimits.h"
#include <wels/codec_api.h>
#include <stdexcept>
namespace phonevideo {
namespace {
struct Deleter { void operator()(ISVCEncoder* p) const noexcept { if(p){p->Uninitialize();WelsDestroySVCEncoder(p);} } };
class SoftwareEncoder final : public VideoEncoder {
 std::unique_ptr<ISVCEncoder,Deleter> encoder;
 EncoderConfig config;
public:
 explicit SoftwareEncoder(EncoderConfig c):config(c){
  ISVCEncoder* raw=nullptr; auto result=WelsCreateSVCEncoder(&raw);encoder.reset(raw);
  if(result!=0||!encoder)throw std::runtime_error("OpenH264 unavailable");
  SEncParamBase p{};p.iUsageType=CAMERA_VIDEO_REAL_TIME;p.iPicWidth=c.width;p.iPicHeight=c.height;p.iTargetBitrate=c.kbps*1000;p.iRCMode=RC_BITRATE_MODE;p.fMaxFrameRate=static_cast<float>(c.fps);
  if(encoder->Initialize(&p)!=0)throw std::runtime_error("OpenH264 init failed");
  int format=videoFormatI420;if(encoder->SetOption(ENCODER_OPTION_DATAFORMAT,&format)!=0)throw std::runtime_error("OpenH264 format failed");
 }
 const char* name() const noexcept override {return "OpenH264";}
 bool setBitrate(unsigned kbps) override {
  if(!validBitrate(kbps))return false;
  SBitrateInfo info{};info.iLayer=SPATIAL_LAYER_ALL;info.iBitrate=static_cast<int>(kbps*1000);
  if(encoder->SetOption(ENCODER_OPTION_BITRATE,&info)!=0)return false;config.kbps=kbps;return true;
 }
 EncodeResult encode(const unsigned char* data,std::size_t size,std::int64_t timestamp,bool key,std::vector<std::byte>& out) override {
  out.clear();const auto w=config.width,h=config.height;const auto pixels=static_cast<std::size_t>(w)*h;
  if(!data||size!=pixels*3/2)return EncodeResult::failed;
  auto* y=const_cast<unsigned char*>(data);
  SSourcePicture pic{};pic.iColorFormat=videoFormatI420;pic.iPicWidth=w;pic.iPicHeight=h;pic.iStride[0]=w;pic.iStride[1]=pic.iStride[2]=w/2;pic.pData[0]=y;pic.pData[1]=y+pixels;pic.pData[2]=y+pixels+pixels/4;pic.uiTimeStamp=timestamp;
  if(key&&encoder->ForceIntraFrame(true)!=0)return EncodeResult::failed;
  SFrameBSInfo info{};if(encoder->EncodeFrame(&pic,&info)!=0)return EncodeResult::failed;
  if(info.eFrameType==videoFrameTypeSkip)return EncodeResult::skipped;
  for(int i=0;i<info.iLayerNum;++i){auto& layer=info.sLayerInfo[i];std::size_t n=0;for(int j=0;j<layer.iNalCount;++j)n+=layer.pNalLengthInByte[j];if(n){auto* p=reinterpret_cast<const std::byte*>(layer.pBsBuf);out.insert(out.end(),p,p+n);}}
  return out.empty()?EncodeResult::skipped:EncodeResult::produced;
 }
};
}
std::unique_ptr<VideoEncoder> createSoftwareEncoder(EncoderConfig c){if(!validStream(c.width,c.height,c.kbps,c.fps))throw std::invalid_argument("Invalid encoder configuration");return std::make_unique<SoftwareEncoder>(c);}
}
