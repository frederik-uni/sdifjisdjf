# AEVRSSE Animal Vision — experimental source modification

Based on the uploaded AEVRSSE source snapshot `8656dea6dd6928d08f54b7ec533275a44fa7fe82` from https://github.com/naitro2010/AEVRSSE. This is a source modification, not a compiled mod. The upstream CMake project labels its license MIT, but the supplied archive does not include a standalone license text. Retain upstream attribution; check upstream licensing before redistributing.

## Build

**Windows x64 build required.** Original build uses Visual Studio 2022 (Desktop development with C++), Windows SDK, CMake 3.25+, and vcpkg with its pinned registry configuration. On a Windows machine, set `VCPKG_ROOT` to a vcpkg checkout, then run in a Developer PowerShell from the project root:

```powershell
cmake --preset default
cmake --build --preset release
```

Expected DLL: `build/bin/Release/AEVRSSE.dll`. Copy it to `Data/SKSE/Plugins/` along with `dist/Data/SKSE/Plugins/AEVRSSE.ini`. If not already installed, copy upstream scripts and CustomConsole YAML from `dist/Data`. Do not copy the template files.

Alternative: put the source tree (including `.github/workflows/main.yml`) in your own GitHub repository, enable Actions, and run workflow **AEVRSSE**. The modified workflow uses the upstream Windows build and stages an `AEVRSSE-Animal-Vision` artifact containing the DLL, Data folder and presets. Download it from the successful run. CI has not been run on this fork.

## Install after a successful build

1. Close Skyrim. Back up the existing `AEVRSSE.dll` outside `Data`.
2. Replace the DLL, not SKSE or Address Library. Copy `AEVRSSE.ini` into the same Plugins directory.
3. Keep the existing ReShade + 3DToElse frame-sequential-to-SBS configuration, TAA and frame generation off.
4. Launch with SKSE. First confirm Human mode behaves like upstream. Then load a save in an open, well-lit outdoor area and test on a monitor.
5. Edit `Data/SKSE/Plugins/AEVRSSE.ini`, set `Preset=Horse-Gentle`, save, and observe the next frames. The render loop checks the file about once per second; restart if edits are not detected. Presets in `presets/` can be copied over the INI instead. Invalid edits retain the last valid settings and write a warning to the SKSE log. Human restores baseline angles. To fully revert, close the game and restore the original DLL.

## Presets

| Preset | Left yaw | Right yaw | Horizontal FOV per eye | Frontal overlap (ideal) |
|---|---:|---:|---:|---:|
| Human | 0 | 0 | game default | game default |
| Horse-Gentle | -20 | 20 | 110 | 70 |
| Horse | -55 | 55 | 150 | 40 |
| Horse-Wide | -70 | 70 | 160 | 20 |
| Predator | -10 | 10 | 100 | 80 |
| Chameleon | -90 | 90 | 125 | 0 |
| Custom | 0 | 0 | game default | game default |

These are geometric approximations, not measured animal visual systems. `presets/Custom.ini` overrides both eyes as an example.

## Configuration

`[General]`: Preset, Separation (0–100 game units), Convergence (-0.25–0.25). `[LeftEye]` and `[RightEye]`: Yaw (-180–180°), Pitch (-89–89°), Roll (-180–180°), FOV (30–165°, or 0 for original), X/Y/Z (-100–100 game units, local right/up/forward). Positive yaw points right, positive pitch points up; roll follows DirectX convention. Eye X offsets add to half the global separation. Horse presets zero convergence; human keeps upstream defaults. A commented line does not override the preset. Original `aevr s` and `aevr c` commands remain available with validation, and INI reload overrides them. ReShade eye swap may be required: upstream's `renderLeft` phase corresponds to a +X eye offset in the LH row-vector convention.

## Technical scope and limitations

- Adjusts view and projection matrices at the existing framebuffer hook, using inverse camera-local rotation after eye translation. Preserves upstream alternating-eye rendering, shader matrix layout and console scripts. Sky rotation/FOV is attempted without positional parallax.
- Does **not** implement per-eye scene culling, LOD selection, shadows, reflections or animation updates. The game may still cull using its original camera. Large outward yaw can therefore show holes, missing geometry, wrong shadows or effects. Increasing the game's original FOV may help but cannot fix all culling. Full panoramic vision needs deeper engine hooks and verification.
- Original source explicitly documents Skyrim 1.6.1170; it also contains runtime-specific hook branches for 1.5.97 and 1.7.104. These branches are retained, not validated. Actual installed game version is unknown. The upstream code contains hard-coded offsets and GPU synchronization; CrossOver compatibility and stability are not established. Do not install on another runtime just because Address Library is present.
- DirectX matrix conventions, sky behavior, stereo phase and full DLL compilation are unverified in-game. No native Cardboard/head-tracking support is added.
- Test on a monitor, not a headset initially. Extreme angles may cause binocular rivalry, flicker, nausea or eye strain. Upstream warns against use with photosensitive epilepsy.

## Tests performed

Portable C++20 configuration tests: `clang++ -std=c++20 -Wall -Wextra -Werror tests/eye_profile_test.cpp -o eye_profile_test && ./eye_profile_test`. Tests cover preset mapping, per-eye overrides, invalid inputs and horizontal/vertical FOV conversion. The runtime configuration smoke test (`clang++ -std=c++20 -Wall -Wextra -Werror tests/runtime_smoke_test.cpp -o runtime_smoke_test`, then execute in a temporary working directory) also passed, covering INI loading, console-value overrides and immutable pair snapshots using a stub logger. Full Windows compilation and Skyrim execution have not been performed.
