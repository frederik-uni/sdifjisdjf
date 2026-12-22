#include "../src/EyeProfile.h"
#include <cassert>
#include <iostream>
using namespace eyeprofile;
Profile read(const char* x) { std::istringstream s(x); return parse(s); }
int main() {
    auto h = read("[General]\nPreset=Human\n");
    assert(h.left.yaw == 0 && h.right.hfov == 0 && h.separation == 3.5f);
    auto p = read("[General]\nPreset=Horse\n[LeftEye]\nYaw=-35\nFOV=0\n[RightEye]\nPitch=12\nX=3\n");
    assert(p.left.yaw == -35 && p.right.yaw == 55 && p.left.hfov == 0 && p.right.hfov == 150 && p.right.pitch == 12 && p.right.x == 3 && p.convergence == 0);
    for (const char* x : {"[General]\nPreset=invalid", "[LeftEye]\nYaw=nan", "[LeftEye]\nFOV=180", "[RightEye]\nPitch=90", "[General]\nSeparation=-1", "[LeftEye]\nYaw=4foo", "[LeftEye]\nYaw=1\nYaw=2", "[Other]\nYaw=2", "[LeftEye]\nYwa=2"}) {
        bool rejected = false; try { read(x); } catch (const std::exception&) { rejected = true; } assert(rejected);
    }
    assert(std::abs(verticalFov(90, 1) - 1.5707963f) < 0.0001f);
    assert(verticalFov(90, 2) < verticalFov(90, 1));
    for (auto name : {"horse-gentle", "horse", "horse-wide", "predator", "chameleon"}) { auto v = preset(name); assert(v.left.yaw == -v.right.yaw); }
    std::cout << "Eye profile tests passed\n";
}
