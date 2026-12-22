#pragma once
#include <cmath>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>
namespace scenereport {
// JSON has no NaN or infinity; unreadable engine values become null.
inline std::string number(double value) {
    return std::isfinite(value) ? std::format("{:.6g}", value) : std::string("null");
}
inline std::string triple(double x, double y, double z) {
    return "[" + number(x) + "," + number(y) + "," + number(z) + "]";
}
// Engine strings are not guaranteed to be UTF-8, so other bytes are replaced.
inline std::string quoted(const char* text, std::size_t limit = 260) {
    if (!text) return "null";
    std::string out = "\"";
    for (std::size_t i = 0; text[i] != '\0' && i < limit; ++i) {
        const char c = text[i];
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else out += c >= 32 && c < 127 ? c : '?';
    }
    return out + '"';
}
}
