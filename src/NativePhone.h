#pragma once
#include <array>
namespace nativephone {
void start();
std::array<float,4> headPose() noexcept;
// Metres from the recentered head position: X right, Y up, Z back. Zero when unknown.
std::array<float,3> headPosition() noexcept;
bool independentTiming() noexcept;
bool running() noexcept;
void stop();
// Keeps an applied resolution when the game saves its own preferences on exit.
void saveOnQuit() noexcept;
bool capture(void* swapchain, bool right, const std::array<float,4>& pose) noexcept;
}
