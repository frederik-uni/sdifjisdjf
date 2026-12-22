#pragma once
// Visible body and first-person cameras from Improved Camera SE NG (MPL 2.0, see LICENSE here).
// Opt-in: Data/SKSE/Plugins/PhoneVR-first-person.enable, settings in PhoneVR-first-person.ini.
namespace firstperson {
    void install();       // At plugin load. Patches nothing unless every address matches.
    void onDataLoaded();
    void onGameLoaded();  // After a new game or a loaded save
}
