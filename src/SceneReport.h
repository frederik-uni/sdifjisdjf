#pragma once
#include <string>
namespace scenereport {
// Materials of nearby objects and the lights the engine is using, read on the game thread.
// Returns the latest report, or null while the first one is being collected.
std::string request();
}
