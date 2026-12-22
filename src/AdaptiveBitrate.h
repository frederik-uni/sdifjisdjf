#pragma once
#include <algorithm>
#include <cmath>
namespace phonevideo {
// Processing-load adaptation, not a network bandwidth estimator.
class AdaptiveBitrate {
 unsigned ceiling_=4000, current_=4000, samples_=0, slow_=0;
public:
 void reset(unsigned kbps) noexcept { ceiling_=current_=kbps; samples_=slow_=0; }
 unsigned observe(double ms,unsigned fps) noexcept {
  if(!std::isfinite(ms)||ms<0||!fps)return current_;
  ++samples_; if(ms>1000.0/fps*0.9)++slow_;
  if(samples_<fps*2)return current_;
  unsigned next=current_;
  if(slow_>samples_/4)next=std::max(500u,current_*80/100);
  else if(slow_==0)next=std::min(ceiling_,current_+std::max(100u,current_/20));
  samples_=slow_=0;return next;
 }
 void applied(unsigned kbps) noexcept {current_=kbps;}
};
}
