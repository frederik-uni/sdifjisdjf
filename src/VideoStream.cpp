#include "VideoStream.h"
#include "EncoderRecovery.h"
#include "Color420.h"
#include "StreamLimits.h"
#include <rtc/rtc.hpp>
#include "BridgeEncoder.h"
#include "VideoEncoder.h"
#include "EncoderWorker.h"
#include "AdaptiveBitrate.h"
#include <cstdlib>
#include <string_view>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <memory>
#include <condition_variable>
#include <stdexcept>
namespace phonevideo {
namespace {
struct Session {
 std::shared_ptr<rtc::PeerConnection> pc;
 std::shared_ptr<rtc::Track> track;
 std::shared_ptr<rtc::DataChannel> metadata;
 std::shared_ptr<rtc::RtpPacketizationConfig> rtp;
 std::unique_ptr<VideoEncoder> encoder;
 unsigned w=0,h=0,frames=0,fps=30,bitrate=4000;
 EncoderRecovery recovery;
 AdaptiveBitrate adaptive;
 bool adapt=false;
 bool forceKey=true;
 rtc::binary packet;
 std::vector<unsigned char> yuv;
 std::chrono::steady_clock::time_point last{};
 ~Session(){try{if(pc)pc->close();}catch(...){}}
};
std::unique_ptr<Session> session;
std::atomic<bool> hardwareRequested=false,adaptiveRequested=false,bridgeRequested=false,sharedRequested=false,sharedUsable=false;
void initializeEncoder(Session& s){
 const char* opt=std::getenv("PHONEVR_EXPERIMENTAL_H264");
 EncoderWorker::Factory hw; if(hardwareRequested||(opt&&std::string_view(opt)=="1"))hw=createHardwareEncoder;
 if(bridgeRequested)hw=[next=std::move(hw)](EncoderConfig c){try{return createBridgeEncoder(c);}catch(...){if(!next)throw;}return next(c);};
 s.encoder=std::make_unique<EncoderWorker>(EncoderConfig{s.w,s.h,s.bitrate,s.fps},createSoftwareEncoder,hw,sharedUsable?EncoderWorker::SharedFactory(createSharedEncoder):EncoderWorker::SharedFactory{});
 s.forceKey=true;
}

}
bool setFPS(unsigned fps){if(!session||!session->encoder||!validFPS(fps))return false;session->fps=fps;return true;}
bool setBitrate(unsigned kbps){if(!session||!session->encoder||!validBitrate(kbps))return false;if(!session->encoder->setBitrate(kbps))return false;session->bitrate=kbps;session->adaptive.reset(kbps);return true;}
void sendMetadata(const std::string& json) noexcept {try{if(session&&session->metadata&&session->metadata->isOpen()&&session->metadata->bufferedAmount()<16384)session->metadata->send(json);}catch(...){}}
void stop(){sharedUsable=false;session.reset();}
void configure(bool hardware,bool adaptive) noexcept {hardwareRequested=hardware;adaptiveRequested=adaptive;}
void configureAcceleration(bool bridge,bool shared) noexcept {bridgeRequested=bridge;sharedRequested=shared;}
bool sharedFramesWanted() noexcept {return sharedUsable;}
void rejectSharedFrames() noexcept {sharedUsable=false;}
std::string activeEncoder(){return session&&session->encoder?session->encoder->name():"none";}
unsigned activeBitrate(){return session?session->bitrate:0;}
std::string offer(unsigned w,unsigned h,unsigned bitrate,unsigned fps){
 if(!validStream(w,h,bitrate,fps))throw std::runtime_error("Invalid H264 stream parameters");
 stop();
 auto s=std::make_unique<Session>();s->w=w;s->h=h;s->fps=fps;
 s->bitrate=bitrate;s->adaptive.reset(bitrate);
 const char* adapt=std::getenv("PHONEVR_ADAPTIVE_BITRATE");s->adapt=adaptiveRequested||(adapt&&std::string_view(adapt)=="1");sharedUsable=sharedRequested.load();initializeEncoder(*s);
 s->yuv.resize(static_cast<size_t>(w)*h*3/2);
 rtc::Configuration cfg;cfg.disableAutoNegotiation=true;s->pc=std::make_shared<rtc::PeerConnection>(cfg);
 rtc::Description::Video media("video",rtc::Description::Direction::SendOnly);
 media.addH264Codec(102);media.addSSRC(42,"phonevr","phonevr","stereo");
 s->track=s->pc->addTrack(media);
 rtc::DataChannelInit dc;dc.reliability.unordered=true;dc.reliability.maxRetransmits=0;s->metadata=s->pc->createDataChannel("phonevr-meta",dc);
 s->rtp=std::make_shared<rtc::RtpPacketizationConfig>(42,"phonevr",102,90000);
 auto packetizer=std::make_shared<rtc::H264RtpPacketizer>(rtc::NalUnit::Separator::StartSequence,s->rtp);
 packetizer->addToChain(std::make_shared<rtc::RtcpSrReporter>(s->rtp));
 packetizer->addToChain(std::make_shared<rtc::RtcpNackResponder>());
 s->track->setMediaHandler(packetizer);
 struct Wait {std::mutex m;std::condition_variable cv;bool done=false;};auto wait=std::make_shared<Wait>();
 s->pc->onGatheringStateChange([wait](rtc::PeerConnection::GatheringState state){if(state==rtc::PeerConnection::GatheringState::Complete){std::lock_guard l(wait->m);wait->done=true;wait->cv.notify_all();}});
 s->pc->setLocalDescription(rtc::Description::Type::Offer);
 {std::unique_lock l(wait->m);if(!wait->cv.wait_for(l,std::chrono::seconds(5),[&]{return wait->done;}))throw std::runtime_error("ICE gathering timeout");}
 auto desc=s->pc->localDescription();if(!desc)throw std::runtime_error("No SDP offer");auto result=std::string(*desc);session=std::move(s);return result;
}
bool answer(const std::string& sdp){if(!session)return false;session->pc->setRemoteDescription(rtc::Description(sdp,"answer"));return true;}
// Exactly one source is used: a shared texture, or pixels in memory.
FrameResult frameImpl(const std::vector<unsigned char>& b,unsigned w,unsigned h,bool planar,const SharedFrame* shared=nullptr){
 auto* s=session.get();if(!s||!s->track->isOpen()||w!=s->w||h!=s->h||!valid420(w,h)||(!shared&&b.size()!=(planar?static_cast<size_t>(w)*h*3/2:static_cast<size_t>(w)*h*4)))return {};
 auto now=std::chrono::steady_clock::now();if(s->last.time_since_epoch().count()&&now-s->last<std::chrono::microseconds(1000000/s->fps))return {};
 bool key=!s->last.time_since_epoch().count();auto ticks=key?90000/s->fps:std::chrono::duration_cast<std::chrono::microseconds>(now-s->last).count()*90/1000;s->last=now;s->rtp->timestamp+=static_cast<uint32_t>(ticks);
 if(!shared&&!planar&&!convert420(b,w,h,s->yuv))return {};
 const auto& input=planar?b:s->yuv;
 auto& out=s->packet;
 const auto timestamp=std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();const bool wantKey=key||s->forceKey||s->frames++%60==0;
 const auto result=shared?s->encoder->encodeShared(*shared,timestamp,wantKey,out):s->encoder->encode(input.data(),input.size(),timestamp,wantKey,out);
 // The worker has already returned to an encoder that reads memory; the renderer follows.
 if(shared&&result==EncodeResult::failed){sharedUsable=false;s->forceKey=true;return {};}
 if(result==EncodeResult::failed){auto action=s->recovery.failed();if(action==EncoderRecovery::Action::stop)throw std::runtime_error("Encoder recovery exhausted");if(action==EncoderRecovery::Action::restart)initializeEncoder(*s);return {};}
 s->recovery.success();if(result==EncodeResult::skipped)return {};
 s->track->send(out);s->forceKey=false;s->recovery.success();
 const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-now).count();
 if(s->adapt){const auto next=s->adaptive.observe(elapsed,s->fps);if(next!=s->bitrate){try{if(s->encoder->setBitrate(next)){s->bitrate=next;s->adaptive.applied(next);}}catch(...){/* Keep the current encoder on adjustment failure. */}}}
 return {true,s->rtp->timestamp,elapsed};
}
FrameResult frame(const std::vector<unsigned char>& b,unsigned w,unsigned h){return frameImpl(b,w,h,false);}
FrameResult frameI420(const std::vector<unsigned char>& b,unsigned w,unsigned h){return frameImpl(b,w,h,true);}
FrameResult frameShared(const SharedFrame& shared,unsigned w,unsigned h){return frameImpl({},w,h,true,&shared);}
}
