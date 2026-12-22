#include <iostream>
namespace logger {
    template<class... Args> void info(const char*, Args&&...) {}
    template<class... Args> void warn(const char*, Args&&...) {}
}
#include "../src/EyeProfileRuntime.h"
#include <cassert>
int main() {
    // Run in a temporary working directory, not the game/source directory.
    std::filesystem::create_directories("Data/SKSE/Plugins");
    const std::filesystem::path path = "Data/SKSE/Plugins/AEVRSSE.ini";
    { std::ofstream out(path); out << "[General]\nPreset=Horse\n"; }
    plugin::RefreshEyeProfile();
    auto pair = plugin::pairProfile.load();
    assert(pair->left.yaw == -55 && pair->right.yaw == 55 && pair->convergence == 0);
    plugin::eyeSeparation.store(7);
    plugin::RefreshEyeProfile();
    assert(plugin::pairProfile.load()->separation == 7);
    assert(pair->separation == 3.5f); // Previous snapshot unchanged.
    std::cout << "Runtime configuration smoke test passed\n";
}
