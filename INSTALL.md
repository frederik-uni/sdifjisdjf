# PhoneVR for Skyrim — install the CI artifact

This package combines the experimental AEVRSSE Animal Vision SKSE plugin and the separate PhoneVR Coordinate local server. It is not a single self-hosting DLL. The intended runtime is Skyrim SE/AE 1.6.1170 (upstream target); other runtimes have not been verified. This is a Windows x64 DLL even when Skyrim runs through CrossOver on Mac.

1. Close Skyrim. Back up `Data/SKSE/Plugins/AEVRSSE.dll` and any `AEVRSSE.ini` you customized.
2. Extract the **PhoneVR-Skyrim-x64-...** artifact from a successful GitHub Actions run. Merge its `Data` directory into your existing `Skyrim Special Edition/Data` folder. Do not replace the entire existing Data folder. Replace the old AEVRSSE DLL; do not keep two active copies.
3. Keep the `PhoneVR` directory anywhere convenient on the host computer, e.g. alongside Skyrim. Do not put it inside `Data/SKSE/Plugins`.
4. Install matching SKSE and Address Library separately if not present. ReShade with 3DToElse (frame sequential input, SBS output) is still required. ConsoleUtil Extended is optional for the original console commands. These third-party downloads are not bundled. The Windows Visual C++ runtime may also be needed inside the CrossOver bottle.
5. The supplied INI defaults to Human. Select Horse-Gentle or other presets by editing `Data/SKSE/Plugins/AEVRSSE.ini`; the example files in `PhoneVR/presets` are optional. Start with small angles on a monitor. Turn off TAA and frame generation. Wide angles may exhibit visibility/culling issues.
6. Open Terminal in the `PhoneVR` directory and run `python3 server.py` on Mac (on Windows `py -3 server.py` or use `start-windows.bat`). On Mac the optional `start-mac.command` needs `chmod +x start-mac.command` if using Finder. Open the printed sender URL in Chrome/Edge and the phone URL on a phone on the same trusted Wi-Fi. Do not expose this service publicly.
7. On the phone use **Info** to measure and verify the coordinates, save the calibration, and then use **Stream**. The sender needs to share the Skyrim window. Follow `PhoneVR/README.md` for exact instructions including the native square resolution plan; close Skyrim before applying a resolution plan and verify the actual game render size after restart.

`SHA256SUMS.txt` lists package file checksums. The optional debugging symbols are a separate artifact and are not required for installation.

A successful CI build verifies compilation and runs unit tests; it does not prove Skyrim, CrossOver, phone playback or large-angle rendering compatibility. Do not use this mod if you have photosensitive epilepsy. Stop using it if you experience discomfort or disorientation.
