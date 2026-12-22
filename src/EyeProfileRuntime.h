#pragma once
#include "EyeProfile.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <atomic>
#include <memory>
#include <utility>

namespace plugin {
// DrawCallHook owns configuration polling. Publish a coherent immutable pair to render hooks.
inline std::atomic<float> eyeSeparation{3.5f};
inline std::atomic<float> converge{0.005f};
// Use the shared_ptr atomic operations supported by both libc++ and MSVC.
class AtomicEyeProfile {
public:
    using Profile = std::shared_ptr<const eyeprofile::Profile>;
    Profile load() const { return std::atomic_load_explicit(&value, std::memory_order_acquire); }
    void store(Profile profile) { std::atomic_store_explicit(&value, std::move(profile), std::memory_order_release); }
private:
    Profile value = std::make_shared<const eyeprofile::Profile>();
};
inline AtomicEyeProfile pairProfile;
inline void RefreshEyeProfile() {
    namespace fs = std::filesystem;
    using clock = std::chrono::steady_clock;
    static auto next = (clock::time_point::min)();
    static std::optional<fs::file_time_type> lastWrite;
    static eyeprofile::Profile accepted;
    static bool hadFile = false;
    const auto now = clock::now();
    if (now >= next) {
        next = now + std::chrono::seconds(1);
        try {
            const fs::path path = "Data/SKSE/Plugins/AEVRSSE.ini";
            std::error_code ec;
            const auto time = fs::last_write_time(path, ec);
            if (!ec && (!lastWrite || time != *lastWrite)) {
                lastWrite = time;
                hadFile = true;
                if (fs::file_size(path) > 65536) throw std::runtime_error("INI exceeds 64 KiB");
                std::ifstream input(path);
                if (!input) throw std::runtime_error("cannot open INI");
                auto candidate = eyeprofile::parse(input);
                accepted = candidate;
                eyeSeparation.store(accepted.separation);
                converge.store(accepted.convergence);
                logger::info("AEVRSSE eye profile: {} (yaw L={} R={}, FOV L={} R={})", accepted.name, accepted.left.yaw, accepted.right.yaw, accepted.left.hfov, accepted.right.hfov);
            } else if (ec == std::errc::no_such_file_or_directory && hadFile) {
                hadFile = false;
                lastWrite.reset();
                accepted = {};
                eyeSeparation.store(accepted.separation);
                converge.store(accepted.convergence);
                logger::info("AEVRSSE INI removed; restored human defaults");
            }
        } catch (const std::exception& e) {
            logger::warn("AEVRSSE INI ignored; retaining previous settings: {}", e.what());
        }
    }
    auto current = accepted;
    current.separation = eyeSeparation.load();
    current.convergence = converge.load();
    pairProfile.store(std::make_shared<const eyeprofile::Profile>(std::move(current)));
}
}
