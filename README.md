# ***Skyrim AE Frame Interleaved VR Stereo Rendering Mod***

## ***Warning***
Do not use this mod if you have photosensitive epilepsy.
It renders a different perspective each frame which can cause flickering if used with a normal 2D display or without ReShade and 3DToElse.

## ***Runtime requirements***
- Skyrim AE 1.6.1170
- [Skyrim Script Extender (SKSE)](https://skse.silverlock.org/)
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444)

## ***Optional requirements***
- For changing stereo rendering settings like convergence and eye separation with console commands [ConsoleUtil Extended](https://www.nexusmods.com/skyrimspecialedition/mods/133569)
- For Side by Side and Over/Under stereo formats you will probably want ReShade and [3DToElse](https://github.com/BlueSkyDefender/Depth3D/blob/master/Other%20%20Shaders/3DToElse.fx)

## ***Compatibility***

- Temporal Anti Aliasing and Frame Generation need to be off
- Shadows and some shader features might need to be disabled until I figure out how to fix compatibility with some lighting features.
- 3DToElse is required to swap left and right frames in ReShade at the moment.

## Experimental animal vision extension

See [ANIMAL-VISION.md](ANIMAL-VISION.md) for build, installation, presets and limitations.

## Build and download a ready-to-copy package using GitHub Actions

This repository includes `.github/workflows/main.yml`. Push the entire source tree (including the hidden `.github` directory) to a GitHub repository. The workflow runs on pushes, pull requests and manual dispatch. For manual builds use **Actions → Build PhoneVR for Skyrim → Run workflow** (the workflow must be on the default branch). The workflow tests portable components, builds the Windows x64 DLL using the upstream dependency pins and Visual Studio 2022, installs with CMake, validates the PE header, and uploads a clean game-root artifact named `PhoneVR-Skyrim-x64-<run>-<attempt>`.

Open the successful run and download that artifact from **Artifacts**. Extract it and follow `INSTALL.md`. Its `Data` folder can be merged into the existing game folder; the `PhoneVR` companion contains the server and calibration UI. Debug symbols are separate. No GitHub secrets or local Windows compiler are required for hosted CI. The upstream dependencies must remain accessible. Workflow source and packaging have been checked locally, but the Windows build must still run on GitHub Actions; a compiled DLL is not present in the source archive.

## Where to look next

- [Installation](INSTALL.md) and [native PhoneVR setup](NATIVE-PHONEVR.md)
- [Feature backlog](BACKLOG.json) and [validation status](VALIDATION.md)
- [Release history ledger](CHANGELOG.md), including the older release notes and roadmap
