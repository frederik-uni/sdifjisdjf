#pragma once
#include "VideoEncoder.h"
namespace phonevideo {
// Encodes through PhoneVR/videotoolbox_encoder.swift on the Mac hosting CrossOver.
// Loopback only. Throws when the helper is not running.
std::unique_ptr<VideoEncoder> createBridgeEncoder(EncoderConfig config,unsigned short port=8767);
}
