#include "../src/SceneJson.h"
#include "../src/WorldSignals.h"
#include <cassert>
#include <limits>
int main() {
    using namespace worldsignals;
    const auto close = [](double a, double b) { return std::abs(a - b) < 1e-9; };
    // A light 100 units ahead shining back at the player, away from them, and sideways.
    assert(close(emissionAim({0, -1, 0}, {0, 100, 0}), 1));
    assert(close(emissionAim({0, 1, 0}, {0, 100, 0}), -1));
    assert(close(emissionAim({1, 0, 0}, {0, 100, 0}), 0));
    assert(emissionAim({}, {0, 100, 0}) == -2 && emissionAim({0, 1, 0}, {}) == -2);
    assert(emissionAim({std::numeric_limits<double>::quiet_NaN(), 0, 0}, {0, 100, 0}) == -2);
    // Skyrim yaw grows clockwise from north (+Y): facing east, east is forward.
    const auto east = playerFrame({1, 0, 0}, 1.5707963267948966);
    assert(close(east.x, 0) && close(east.y, 1) && close(east.z, 0));
    using namespace scenereport;
    assert(number(std::numeric_limits<double>::infinity()) == "null" && number(0.5) == "0.5");
    assert(triple(1, 2, 3) == "[1,2,3]");
    assert(quoted(nullptr) == "null" && quoted("textures\\a \"b\"\n\xe9") == "\"textures\\\\a \\\"b\\\"??\"");
    assert(quoted("abcdef", 3) == "\"abc\"");
}
