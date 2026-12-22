#pragma once
#include "VideoEncoder.h"
#include "StreamLimits.h"
#include <atomic>
#include <functional>
#include <future>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <stdexcept>
namespace phonevideo {
// Serializes backend creation, calls and destruction on one owner thread.
class EncoderWorker final : public VideoEncoder {
public:
 using Factory=std::function<std::unique_ptr<VideoEncoder>(EncoderConfig)>;
private:
 EncoderConfig config;
 Factory software,hardware;
 std::unique_ptr<VideoEncoder> backend;
 bool hardwareActive=false;
 std::atomic<const char*> active{"none"};
 std::mutex mutex, calls;
 std::condition_variable cv;
 std::function<void()> job;
 bool stopping=false;
 std::thread worker;
 void loop(){
  for(;;){std::function<void()> next;{std::unique_lock lock(mutex);cv.wait(lock,[&]{return stopping||job;});if(stopping&&!job)break;next=std::move(job);job={};}next();}
  backend.reset();
 }
 template<class F> auto invoke(F f){
  std::lock_guard serial(calls);
  using R=decltype(f());auto task=std::make_shared<std::packaged_task<R()>>(std::move(f));auto result=task->get_future();
  {std::lock_guard lock(mutex);job=[task]{(*task)();};}cv.notify_one();return result.get();
 }
 void shutdown(){ {std::lock_guard lock(mutex);stopping=true;}cv.notify_one();if(worker.joinable())worker.join(); }
 void fallback(){backend.reset();hardwareActive=false;backend=software(config);if(!backend)throw std::runtime_error("Software encoder unavailable");active=backend->name();}
public:
 EncoderWorker(EncoderConfig c,Factory sw,Factory hw={}):config(c),software(std::move(sw)),hardware(std::move(hw)){
  if(!validStream(c.width,c.height,c.kbps,c.fps)||!software)throw std::invalid_argument("Invalid encoder worker configuration");
  worker=std::thread([this]{loop();});
  try{invoke([this]{if(hardware){try{backend=hardware(config);hardwareActive=bool(backend);if(backend)active=backend->name();}catch(...){}}if(!backend)fallback();});}catch(...){shutdown();throw;}
 }
 ~EncoderWorker() override{shutdown();}
 // Backend names are static strings, readable from any thread.
 const char* name() const noexcept override {return active;}
 bool setBitrate(unsigned kbps) override{
  if(!validBitrate(kbps))return false;
  return invoke([&]{if(!backend||!backend->setBitrate(kbps))return false;config.kbps=kbps;return true;});
 }
 EncodeResult encode(const unsigned char* data,std::size_t size,std::int64_t ts,bool key,std::vector<std::byte>& out) override{
  out.clear();if(!data||size!=static_cast<std::size_t>(config.width)*config.height*3/2)return EncodeResult::failed;
  return invoke([&]{
   if(!backend)return EncodeResult::failed;
   EncodeResult r=EncodeResult::failed;try{r=backend->encode(data,size,ts,key,out);}catch(...){}
   if(r==EncodeResult::failed&&hardwareActive){out.clear();try{fallback();r=backend->encode(data,size,ts,true,out);}catch(...){r=EncodeResult::failed;}}
   if(r!=EncodeResult::produced)out.clear();return r;
  });
 }
};
}
