#include "../src/Color420.h"
#include "../src/Nv12.h"
#include <chrono>
#include <cstdint>
#include <iostream>

int main() {
    using Clock = std::chrono::steady_clock;
    std::cout << "width,height,frames,rgba_to_i420_ms_per_frame,i420_to_nv12_ms_per_frame,checksum\n";
    for (unsigned width : {1280u, 1920u, 2560u}) {
        const unsigned height = width * 9 / 16;
        constexpr unsigned frames = 32;
        std::vector<unsigned char> rgba(std::size_t(width) * height * 4), i420, nv12;
        for (std::size_t i = 0; i < rgba.size(); ++i)
            rgba[i] = static_cast<unsigned char>(i ^ (i >> 11));
        if (!phonevideo::convert420(rgba, width, height, i420) ||
            !phonevideo::i420ToNv12(i420.data(), i420.size(), width, height, nv12)) return 1;
        Clock::duration planar{}, interleaved{};
        std::uint64_t checksum = 0;
        for (unsigned i = 0; i < frames; ++i) {
            rgba[i * 16] ^= static_cast<unsigned char>(i);
            auto start = Clock::now();
            if (!phonevideo::convert420(rgba, width, height, i420)) return 1;
            auto middle = Clock::now();
            if (!phonevideo::i420ToNv12(i420.data(), i420.size(), width, height, nv12)) return 1;
            auto end = Clock::now();
            planar += middle - start;
            interleaved += end - middle;
            for (auto byte : nv12) checksum += byte;
        }
        using Ms = std::chrono::duration<double, std::milli>;
        std::cout << width << ',' << height << ',' << frames << ',' << Ms(planar).count() / frames
                  << ',' << Ms(interleaved).count() / frames << ',' << checksum << '\n';
    }
}
