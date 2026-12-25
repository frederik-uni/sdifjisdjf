#pragma once
#include <string_view>
namespace deviceaccess {
enum class Role { none, controller, headset };
inline bool allowed(Role r, std::string_view p, bool post) {
 if(r==Role::none)return false;
 if(p=="/")return !post;
 if(p=="/pair-link"||p=="/shared-backup")return !post&&r==Role::controller;
 if(p=="/depth-packet")return !post;
 if(p=="/ws"||p=="/clock"||p=="/applied")return !post;
 if(p=="/controller-lease")return post&&r==Role::controller;
 if(p=="/frame-history")return !post&&r==Role::headset;
 if(p=="/runtime-health"||p=="/encoder-capabilities"||p=="/render-inventory"||p=="/scene-report")return !post&&r==Role::controller;
 if(p=="/status"||p=="/frame-meta")return !post;
 if(p=="/shared"||p=="/remote-mode"||p=="/calibration")return !post||r==Role::controller;
 if(r==Role::controller)return (!post&&(p=="/depth-packet"||p=="/depth-map"||p=="/depth-planes"||p=="/preview"))||p=="/profiles"|| (post&&(p=="/depth-config"||p=="/remote-recenter"||p=="/apply-resolution"||p=="/restart"||p=="/quit"||p=="/profile"));
 return post?(p=="/headset-status"||p=="/pose"||p=="/bitrate"||p=="/fps"):(p=="/start"||p=="/stop"||p=="/frame"||p=="/world"||p=="/rtc-offer"||p=="/rtc-answer"||p=="/rtc-keepalive");
}
}
