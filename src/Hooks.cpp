#include "Hooks.h"
#include "NativePhone.h"
namespace plugin {
    void Hooks::install() {
        QuitGameHook::install();
    }

    void Hooks::quitGame() {
        nativephone::stop();
        logger::info("Game quitting");
    }
}  // namespace plugin
