#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <istream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>

namespace eyeprofile {
struct Eye {
    float yaw = 0, pitch = 0, roll = 0, hfov = 0;
    float x = 0, y = 0, z = 0;
};
struct Profile {
    Eye left, right;
    float separation = 3.5f, convergence = 0.005f;
    float overscan = 0; // extra rendered field, cropped by the phone
    std::string name = "human";
};
inline std::string trim(std::string s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}
inline std::string lower(std::string s) {
    for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}
inline bool valid(float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; }
inline Profile preset(std::string name) {
    Profile p;
    p.name = lower(trim(name));
    if (p.name == "human" || p.name == "custom") return p;
    float yaw = 0, fov = 0;
    if (p.name == "horse-gentle") { yaw = 20; fov = 110; }
    else if (p.name == "horse") { yaw = 55; fov = 150; }
    else if (p.name == "horse-wide") { yaw = 70; fov = 160; }
    else if (p.name == "predator") { yaw = 10; fov = 100; }
    else if (p.name == "chameleon") { yaw = 90; fov = 125; }
    else throw std::runtime_error("unknown preset: " + name);
    p.left.yaw = -yaw; p.right.yaw = yaw;
    p.left.hfov = p.right.hfov = fov;
    p.convergence = 0;
    return p;
}
inline Profile parse(std::istream& in) {
    std::unordered_map<std::string, std::string> kv;
    std::string line, section;
    while (std::getline(in, line)) {
        if (line.size() > 4096) throw std::runtime_error("line too long");
        if (const auto i = line.find_first_of(";#"); i != std::string::npos) line.erase(i);
        line = trim(line);
        if (line.empty()) continue;
        if (line.front() == '[' && line.back() == ']') {
            section = lower(trim(line.substr(1, line.size() - 2)));
            if (section != "general" && section != "lefteye" && section != "righteye") throw std::runtime_error("unknown section: " + section);
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos || section.empty()) throw std::runtime_error("invalid INI line: " + line);
        const auto key = section + "." + lower(trim(line.substr(0, eq)));
        if (!kv.emplace(key, trim(line.substr(eq + 1))).second) throw std::runtime_error("duplicate setting: " + key);
    }
    if (in.bad()) throw std::runtime_error("configuration read failed");
    auto take = [&](const std::string& key, const std::string& fallback) {
        auto it = kv.find(key);
        if (it == kv.end()) return fallback;
        auto v = it->second; kv.erase(it); return v;
    };
    auto p = preset(take("general.preset", "human"));
    auto number = [&](const std::string& key, float& target, float lo, float hi, bool allowZero = false) {
        auto it = kv.find(key);
        if (it == kv.end()) return;
        std::size_t n = 0;
        const float v = std::stof(it->second, &n);
        if (n != it->second.size() || (!valid(v, lo, hi) && !(allowZero && v == 0))) throw std::runtime_error("invalid value: " + key);
        target = v; kv.erase(it);
    };
    number("general.separation", p.separation, 0, 100);
    number("general.convergence", p.convergence, -0.25f, 0.25f);
    number("general.overscan", p.overscan, 0, 0.3f);
    auto eye = [&](const std::string& s, Eye& e) {
        number(s+".yaw", e.yaw, -180, 180);
        number(s+".pitch", e.pitch, -89, 89);
        number(s+".roll", e.roll, -180, 180);
        number(s+".fov", e.hfov, 30, 165, true);
        number(s+".x", e.x, -100, 100);
        number(s+".y", e.y, -100, 100);
        number(s+".z", e.z, -100, 100);
    };
    eye("lefteye", p.left); eye("righteye", p.right);
    if (!kv.empty()) throw std::runtime_error("unknown setting: " + kv.begin()->first);
    return p;
}
// Horizontal FOV -> vertical FOV for a rectilinear, square-pixel projection.
inline float verticalFov(float horizontalDegrees, float aspect) {
    constexpr float rad = 0.01745329251994329577f;
    return 2.0f * std::atan(std::tan(horizontalDegrees * rad * 0.5f) / aspect);
}
inline bool rotated(const Eye& e) { return e.yaw != 0 || e.pitch != 0 || e.roll != 0 || e.hfov != 0; }
}
