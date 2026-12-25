# Release history ledger

For current work, use [BACKLOG.json](BACKLOG.json); for verification status, see [VALIDATION.md](VALIDATION.md). Historical entries describe their release, not current support.

[Version notes](#version-notes) · [Historical roadmap](#historical-roadmap) · [Former README release guide](#former-readme-release-guide)

## v128
Added
- Guided lens calibration on the controller page: spoken steps, test pictures on the headset, answers with the space bar.

Fixes
- Head tracking starts with the headset view on https, and both pages say when it is off.
- When the game window is cut to fit the screen, the page says so and offers the smaller size instead of asking for another restart.
- The phone screen stays on over http too, where browsers offer no wake lock.
- The second eye was never captured, so no stereo frame reached the phone.
- Skyrim stopped drawing when the controller page had focus. It keeps running while the phone server is on.
- Skyrim undid **Apply resolution** when it quit. The applied size is now written again on exit.
- The phone says what it is waiting for instead of showing a black screen, and a size mismatch names both sizes.

Changed
- New controller page: it shows the one next step with one button, and sorts every setting into eight sections with plain names and short explanations.
- New start screen on the phone. **Enable headset** is now **Enter headset view**.

Added
- Lens distortion and color fringing measured from a photo of the lens grid, one lens at a time.
- Spotlights aimed at the player, and sun direction.
- Scene report with nearby materials and active lights (`/scene-report`, controller only).
- `discover_mac.py` prints the phone address, and `--find` lists services on the network.
- `ci/rtc_v128.py` measures the receive-buffer hint with real WebRTC video.
- Mac hardware encoding: `videotoolbox_encoder.py` encodes frames the plugin sends over loopback (opt-in).
- Zero-copy encoding: both eyes stay on the GPU in shared textures up to the Media Foundation encoder (opt-in, falls back to readback).
- Visible body in first person, and first person while riding, sitting, crafting and transformed, ported from Improved Camera SE NG (opt-in). Works with Skyrim 1.7.104, which the original does not support.
- The lens photo reports an off-center distortion center. It is not applied, because a camera 1 mm off moves it by about 2 mm.

Status: checked on macOS and in Chrome. Zero-copy encoding is untested on any GPU. The new Skyrim code has not been compiled for Windows or run in the game.

## v127
Fixes
- GPU perception failed on antialiased canvases and silently used the slow CPU path. `ci/test_gpu.py` now passes in Chrome and runs in CI.
- Windows CI uses vcpkg 2026.10.16 for build scripts, because the old one requests MSYS2 packages that no longer exist. Library versions are unchanged.
- Removed shadowed variables and declared intended deprecated calls, which `/W4 /WX` would reject.
- Media Foundation files build without the precompiled header, which removed types they need. Windows CI ends with a short error list.
- `vcpkg.json` requests libdatachannel's `srtp` feature; without it the H.264 WebRTC classes are missing.
- Windows CI caches built libraries between runs and builds them in Release only.

Added
- GPU motion estimation, motion-compensated frame interpolation, and movement correction using native depth.
- Position tracking through WebXR or a neck model; `/pose` and `/ws` accept an optional position.
- Fullscreen actor shapes and a simulated heat image from depth.
- Occlusion by visible actor area, and trails clipped segment by segment.
- Stage timing, lost-frame attribution, stereo geometry check and a lens grid.

Status: portable and browser checks only. No Windows build, Skyrim run or headset test.

## v126
Fixes
- The embedded page is split into parts below MSVC's 16,380-byte literal limit (C2026), and both depth routes pass the pointer type `reply()` expects. Earlier sources could not compile on Windows.
- World markers use Skyrim's camera-relative view with the eye position; they previously projected absolute positions.
- Yaw and roll were swapped in tracking gains, small-angle shift/roll correction and reprojection.

Added
- Control: `/ws` control socket with HTTP fallback, `/clock`, `/applied`, controller lease, settings check, 30 s benchmark.
- Frames: capture serials, cameras and capture time with every frame; capture-to-display p50/p95; late metadata matching.
- Depth: engine main depth, GPU reduction, 10/20 Hz, frame matching, world normals, echo pulse, 60 s spatial map.
- Video: optional GPU NV12 conversion, hardware encoder and adaptive bitrate through opt-in files.
- World: traps, combat sound events, ground material, creature kind, engine movement state, detection, scent and heat trails, automatic mode.
- View: overscan, captured-frustum reprojection, camera/player/parallax motion compensation, axis calibration, drift correction.

Status: portable and browser checks only. No Windows build, Skyrim run or headset test. See [VALIDATION.md](VALIDATION.md).

## v125
- Opt-in processing-load bitrate adaptation integrated into active video streaming.

## v124
- Experimental bounded NV12 texture pool and compatible texture reuse; no live integration.

## v123
- Experimental GPU completion query submission and nonblocking polling; tested slot lifecycle policy. No live integration.

## v122
- Experimental D3D11 video processor RGB-to-NV12 texture conversion; portable input policy tests. Not wired into streaming.

## v121
- Dedicated encoder owner thread, opt-in synchronous hardware selection and software fallback.

## v120
- Experimental synchronous Media Foundation H.264 backend and tested I420-to-NV12 conversion; streaming remains OpenH264.

## v119
- Separate OpenH264 backend from RTC transport; add real codec smoke test to CI.

## v118
- RTC lease invalidation, stale session cleanup, encoder recovery accounting and pinned vcpkg checkout.

## v117
- Runtime health counters, controller diagnostics and depth mapping validation.

## v116
- Scope-based GPU, JPEG, socket and worker cleanup; portable cleanup regression tests.

## v72
- Collapsible controller sections and conditional controls.
- Six stylized animal presets.
- Removed obsolete equipment endpoint and sampler.
- Persistent roadmap and validation backlog.

Earlier versions: see the [version notes](#version-notes) below.

## v73
Calibration-only JSON export/import with strict field whitelist, 16 KiB import limit and local backup. Headset reports a 32-bit revision fingerprint of the shared settings it received; this is not proof of native application and hash collisions are possible. Controller displays offline, activation, pending save, waiting for receipt and idle stream guidance. Action errors are separate from periodic status. Targeted v73, v72 and native UI syntax tests passed. Native compilation and full regression not run. Configuration acknowledgments remain partial pending native application verification.

# v74
JPEG responses carry X-PhoneVR-Pair generation:sequence. Browser counts unique successfully painted pairs and repeat responses per measurement window. Battery API is optional; unsupported temperature is explicitly unavailable. Native configuration acknowledgment remains partial. No native build or physical testing performed. Targeted v74 logic/source checks and JS syntax passed.

## v75
Independent optical RGB/gain and chromatic correction; digital margins (partial overscan).

# v76

Controller estimates centered landscape lens regions from a fresh headset status response, with 50–100% region scale and even dimensions capped at 2048. This is geometry estimation, not measurement of physical optics. Native resolution verification compares observed swapchain dimensions to desired settings; it does not prove all renderer settings applied or that observation is fresh. Publish-and-restart uses existing opt-in Mac supervisor, synchronizes settings and stops headset desired mode first. Save game before restart. Actual CrossOver restart and Windows build unverified.

Tests passed: ci/test_v76.py, ci/test_native_ui.py, ci/test_v75.py. Full suite not run.

v77: Live WebRTC sender pacing cap (10–60 FPS), optional raw stereo JPEG preview at 1 Hz without extending stream lifetime, and controller edits limited to shared settings fields. Existing exact revision conflict protection retained. No controller ownership lease or independent controller identities. Encoder internal rate control remains configured at startup; runtime unverified. Tests: test_v77, test_v76, test_native_ui passed.

v78: continuous exact RTP cache lookup, HTTP history fallback after 350 ms metadata silence, foreground video/JPEG stall watchdog (8 s), bounded retry backoff (3–30 s). No late-frame matching or physical recovery validation. Targeted v78 and UI syntax checks passed; final v77 rerun timed out.

## v79
Residual acceleration tracking and GPU-only exposure meter. Both roadmap tasks partial pending runtime validation.


v80: Added explicit Media Foundation capability probe; hardware encoder backend remains open.


v81: OpenH264 reinitialization after three encode errors, maximum two per session; preserves bitrate/FPS and requests keyframe. Normal skips excluded. Hardware backend and hardware fallback remain open. Portable recovery policy and UI syntax passed; native compilation and runtime unverified.

## v82
Standalone macOS VideoToolbox hardware-only H.264 synthetic frame probe. Run python3 PhoneVR/probe_videotoolbox.py on macOS with Xcode command line tools. No Skyrim frame transport or WebRTC integration. Swift build/runtime unverified; Python syntax and non-macOS rejection checked. OpenH264 unchanged.

v83: extracted CPU I420 reference conversion and added planar encoder input. GPU shader, staging and capture integration remain open. Portable C++ color tests passed; Windows build unverified.

v84: reuse compatible depth staging textures across captures; discard on map failure or device/format/size change. Clear cached grids on configuration changes and reject pending results with mismatched grid size. Full depth readback remains; GPU sampling and zero-copy are not implemented. Variable depth grid and native UI tests passed; Windows compilation and runtime unverified.

v85: integrated WebGL2 radial lens warp for GPU-enabled headset presentation, with per-eye cropped sampling, black out-of-range pixels and existing tiled fallback. Native UI syntax passed. Shader execution, visual alignment and performance unverified. GPU motion estimation and full GPU pipeline remain open.

## v86 — Creature and locomotion perception
Race form ID color signatures, velocity-based locomotion and direction-change modes. Unknown race and invalid velocity samples suppressed. Colors may collide and change with load order; no semantic species or animation gait classification. Windows build and physical runtime unverified.

v87: facing-player and hostile action proxies integrated into world perception. Facing uses actor yaw and relative horizontal position; hostile intent uses attack, casting, combat and tracked approach. No line-of-sight, AI detection, target verification or trap detection. Portable C++ and JS tests and native UI syntax passed; Windows/CrossOver runtime unverified.

v88: Added light source bearing (player-relative hue) and proximity (distance-only inverse-square-like weight) modes using existing native light references. Both use radar/projected overlays and existing controller settings. No actual emission direction, intensity, shadows or material extraction. Passed ci/test_v88.py, ci/test_v61.py and ci/test_native_ui.py; native runtime unverified.


## v89

v89 adds movement-based sound proxy and actor-distance scent proxy in World perception, and static normalized depth bands in Live depth. No audio event hooks, acoustic propagation, scent history or raycasting. Existing depth capture opt-in required. Targeted v89, v88 and native UI syntax tests passed; Windows and CrossOver unverified.

v90: Optional persistent actor exertion heat, fast warming and slow cooling, bounded 64 actor cache, reset on missing samples or mode exit. Simulated heat only; no physical temperatures, spatial trails, weather or game time. Targeted v90, v89 and UI syntax tests passed; native runtime unverified.


v91: Combined environment and adaptive threat context modes request actor, light and projectile references together. Fixed threat-priority weights, no automatic weather/time switching. Targeted Node and UI syntax checks passed; native runtime unverified.


v92: interval WebRTC receiver bitrate, decode FPS, decoder drops, packet loss, decode and buffer timing; reject reset counters and old peers; serialize diagnostic polling. Physical end-to-end latency and native drop attribution remain open.


v93: Optional WebRTC receiver jitterBufferTarget hint (0–80 ms), adjusted every four seconds with +20/-5 ms bounds. Congestion proxy, not measured packet loss. Manual mode restores null target. Unsupported receivers retain browser defaults. Fixed stale peer diagnostic ownership. Tests v93, v92 and native UI syntax passed. Physical browser support, Windows build, CrossOver, resource monitoring and benchmarks remain unverified/open.

## v94
Optional macOS Bonjour discovery helper; WebSocket control remains open. See [v94 release notes](#release-v94).


v95: Depth configuration revisions reject obsolete pending GPU readbacks, reset probe timers and diagnostics, and reject samples older than three seconds. Portable revision tests, variable depth grid tests and native UI syntax passed. Windows build, actual scene depth source, frame synchronization and physical distance remain unverified.


## v96
v96 adds experimental fullscreen fog, depth color and tiled distance acuity using raw depth. Fullscreen effects skip radial distortion, digital margins and enabled reprojection; local cache age limited to 500 ms, not capture age. No exact frame matching or physical distance. Acuity uses 16x16 tiles per eye and is not benchmarked.
Targeted signal, UI syntax and v95 depth revision checks passed.


v97: Added fullscreen contour, foreground darkening and relative slope overlays. Invalid samples and invalid gradient neighbors are transparent. Foreground cutoff uses normalized raw depth, not physical distance. Existing optical/reprojection restrictions and freshness limits retained. Targeted v97, v96 and native UI tests passed; Windows and physical runtime unverified.


## v98

v98: Optional projected marker depth filtering, conservative neighborhood comparison, server depth age header, predicted endpoint checks, invalid blend color fix. Depth is not frame synchronized; age excludes transport time; unknown depth preserves markers. No full trail clipping or image-motion occlusion. Windows/CrossOver unverified.
Targeted tests: v98, v97 and native UI passed.


v99: Experimental fullscreen logarithmic distance bands using capture projection planes; invalid samples transparent. Fullscreen freshness includes server sample age. No persistent mapping, physical normals or silhouettes. Windows and headset runtime unverified.
Targeted tests: v99, v97 and native UI passed.

## v100
Experimental matched-frame headset roll compensation uses exact RTP metadata, bounded pose changes and image consensus. Existing image-only compensation is fallback. Native camera and player translation compensation remain open. No Windows or physical headset validation. Existing rotation checkbox enables the experiment; no new setting. Metadata may arrive too late for flow sampling.
Targeted v100, native UI syntax and v79 checks passed.

## v101
Experimental first-order pinhole rotational flow using matched headset poses, assumed 90-degree vertical FOV, and 70% image agreement with spatial coverage. Enabled by existing rotation and expansion controls. Falls back to roll or image-only compensation. Depth-dependent parallax remains open; physical axes, FOV, timing and performance unverified.
Targeted v101, v100 and native UI syntax tests passed.

v102: Sensor discontinuity recovery preserves the last relative orientation across gaps over 250 ms or implausible angular jumps, resetting velocity and smoothing history. This does not correct slow drift and may discard legitimate rapid movement. Automatic axis calibration and continuous render-pose matching remain open.

## v103

WebRTC video callbacks report optional browser-estimated capture-to-expected-display and receive-to-expected-display durations, frame decoding duration and exact RTP-matched stereo quaternion difference. Samples expire after three seconds and reset on new negotiation. Missing or invalid fields are omitted. These are browser clock-domain estimates, not measured photon latency or optical stereo alignment. No new native rendering changes. Controller export schema version updated, but these new live headset measurements are not included in the export.

Tests passed: ci/test_v103.py, ci/test_v102.py, ci/test_native_ui.py. Windows build and physical headset unverified.

## v104

Experimental opt-in WebGL2 inverse rotational ray warp, separate eye poses, assumed symmetric 90-degree vertical FOV. Requires neutral optics, full eye regions, no world/flow/depth overlays. Rejects rotations above 0.08 rad; black outside source; no correction on failure. Axis mapping, shader execution, calibrated asymmetric projection, performance and physical runtime unverified. No asynchronous refresh.

Tests passed: ci/test_v104.py, ci/test_native_ui.py, ci/test_v50.py.


## v105

Experimental browser animation-frame rotational refresh from immutable presentation. Requires perspective and roll reprojection enabled, exact media-time match, sensor and frame age <=150 ms, and existing neutral-optics restrictions. Restores original on rejection. No hardware vsync guarantee; GPU runtime and Windows/CrossOver unverified. Per-refresh canvas copies and GPU uploads may be expensive.

Passed: test_v105.py, test_v104.py, test_native_ui.py.

## v106

v106 records GPU copy submission times per eye, rejects captures older than 100 ms, clears pending eye freshness on device changes, and exposes pairSkewMs and rejectedPairs in status, live diagnostics and export. Rejection count is process lifetime. No motion interpolation or physical synchronization guarantee. Windows and headset runtime unverified.

Passed: ci/test_v106.py, ci/test_native_ui.py, ci/test_v105.py.

## v107

v107 adds a standalone C++ reference forward positional warp with calibrated pinhole intrinsics, linear/reversed depth, nearest-depth collision resolution and explicit holes. Not wired to live capture or headset; frame-matched depth and measured translation remain required. No hole filling or combined rotation. Windows and headset unverified.

Portable reference test: ci/test_v107.py.


## v108
v108 adds validated near-plane asymmetric frustum to pixel-intrinsics conversion for the CPU positional warp reference. Tests cover unequal horizontal and vertical bounds, invalid inputs and asymmetric image mapping. No live projection integration or 6DoF tracking. Windows and headset unverified.
Passed: ci/test_v108.py, ci/test_v107.py, ci/test_native_ui.py.


v109: Reset native pacing when disabled; avoid mutating engine present interval; bound four GPU query polling loops to 100 ms each. Timeout allows execution to proceed without confirmed GPU completion; runtime safety requires testing. Present remains tied to swap chain. No true desktop independence. Tests: test_v109.py, test_v108.py, test_native_ui.py passed. Windows and CrossOver unverified.


v110: Release idle GPU staging resources, stop encoder once per observed idle transition, and suppress black desktop when the last stereo pair is older than 500 ms. No engine draw suppression or headless rendering. Windows/CrossOver runtime unverified.


v111: Conservative per-eye headset overlay culling for projected markers, light circles and flow arrows. Trails retain existing clipping. Full-eye processing and native geometry unchanged. Padding is heuristic (24/48/80+ pixels); edge labels may differ. Tests: v111, native UI, v110 passed. Windows and headset runtime unverified.

## v112
v112 adds an opt-in controller resource inventory. During an active matching stream, a five-second request window samples each eye at most once per second before Present. OM render targets, depth and PS/VS/CS SRV slots are enumerated; 2D texture and view formats, dimensions, samples, mips, array size and bind flags are exported. No pixel readback, material identification, shader interception or illumination extraction. COM references are scoped. Other shader stages and earlier passes are not inspected. Windows compilation and runtime are unverified.

# v113 — Experimental sparse desktop presentation
Opt in by creating Data/SKSE/Plugins/PhoneVR-sparse-present.enable and setting bPhoneVRIndependent=1 in SkyrimPrefs.ini [Display], then restart. Requires active stream, black desktop, fresh stereo pair, successful staging copy submission, windowed legacy blt swap chain. Skips the two explicit hook Present calls when eligible, flushes GPU commands, and permits a normal Present at least every 250 ms while eligible. Defaults off. Flip-model and fullscreen chains are excluded. Other engine Present calls are unaffected. This is not offscreen or headless rendering; the window and swap chain remain required. No measured speedup or Windows/CrossOver runtime validation. Remove marker and restart to disable. Portable exhaustive policy test (512 combinations), v109/v110 regression and native UI syntax passed.

## v114
v114: Invalidate stereo pairs, pending color/depth readbacks, metadata and resource inventory when observed swapchain dimensions, format or sample count change. This prevents reuse of stale published data after an observed transition. No engine ResizeBuffers call or live resolution control is implemented. Windows/CrossOver runtime unverified.
Source transition checks, v113 and v110 regression passed.

## v115 — Foundation hardening

See [v115 release notes](#release-v115) for changes and validation limitations.

## Version notes

<a id="release-v125"></a>
<details>
<summary>v125</summary>

# v125
Set PHONEVR_ADAPTIVE_BITRATE=1 in the game process to enable processing-load adaptation. The requested bitrate is the ceiling; sustained slow successful frames reduce bitrate, and fast frames gradually restore it. Manual bitrate changes reset the policy. Failed adjustments retain the previous bitrate. This is not network congestion control; skipped frames are not sampled. GPU pool integration and DXGI submission remain open. Windows integration not compiled locally.

</details>

<a id="release-v124"></a>
<details>
<summary>v124</summary>

# v124
Experimental bounded three-slot NV12 pool with nonblocking completion polling, token-based release, quarantine on query failure and compatible texture reuse. Resolution or device mismatch prevents reuse. The pool is render-thread-only and consumers must finish GPU reads before release. Not connected to live streaming; Windows compilation and GPU execution not verified. Adaptive bitrate and DXGI encoder submission remain open. Existing converter callers must provide idle output textures.

</details>

<a id="release-v123"></a>
<details>
<summary>v123</summary>

# v123 — GPU synchronization foundation
Adds transactional NV12 submission with a D3D11 event query and non-flushing completion polling. Caller must submit and poll on the owning immediate context; pending commands may require normal renderer submission. The portable slot ticket policy prevents reuse until completion and consumer release, and rejects stale generations. It is not yet wired to a texture pool or encoder. No zero-copy streaming, DXGI Media Foundation input, or performance improvement is claimed. Windows build and GPU execution remain unverified. Existing backlog statuses retained.

</details>

<a id="release-v122"></a>
<details>
<summary>v122</summary>

# v122 GPU color conversion
Adds a standalone D3D11 video processor conversion function with device identity, format support and dimension checks. Uses GPU NV12 output, limited-range BT.601 configuration, and transactional output replacement. No CPU mapping in this helper. The caller must synchronize GPU completion before external consumption. The helper allocates resources per call; pooling and encoder interoperability are pending. It is not called by the capture or encoder path, which remains unchanged. Windows compilation and GPU output/color correctness are unverified. Portable policy tests cover dimensions and texture layout. No backlog status promotion or performance claim.

</details>

<a id="release-v121"></a>
<details>
<summary>v121</summary>

# v121 — Encoder owner thread and experimental fallback
EncoderWorker serializes backend creation, bitrate changes, frame encoding and destruction on a dedicated thread. Calls remain blocking; this is not asynchronous MFT support. OpenH264 remains the default. Set PHONEVR_EXPERIMENTAL_H264=1 in the game process environment to try the synchronous Media Foundation backend. Initialization failure falls back to software; runtime failure replaces hardware with software and requests a keyframe on the same input. No HEVC negotiation is added. Hardware activation and Windows compilation remain unverified. Shutdown can wait on a stalled backend. Portable fake-backend tests cover ownership, initialization failure, runtime fallback, bitrate and invalid input. No backlog status promotions.

</details>

<a id="release-v120"></a>
<details>
<summary>v120</summary>

# v120 — experimental Media Foundation encoder

Adds hardware-only MFT enumeration, synchronous transform activation, NV12 input, baseline H.264 output, keyframe requests and conservative Annex B/timestamp checks. The backend is intentionally not wired into RTC: hardware MFTs are commonly asynchronous, and the existing session crosses threads. The factory requires creation, use and destruction on the same MTA thread. Dynamic bitrate is unsupported. No GPU zero-copy or performance claims. Static MF imports may affect compatibility on systems without Media Foundation; verify Windows and CrossOver before release.

Eight portable C++ test programs passed locally, including NV12 conversion. Windows SDK compilation, actual MFT activation, OpenH264 smoke test and historical full suite were not run. Backlog unchanged. Next: dedicated encoder worker, asynchronous MFT event processing, negotiated H264 format validation, fallback and Windows smoke tests.

</details>

<a id="release-v119"></a>
<details>
<summary>v119</summary>

# v119 — Encoder backend separation
Moved OpenH264 ownership, initialization, bitrate changes, I420 encoding and Annex-B output into VideoEncoder.cpp behind a codec-independent interface. The RTC transport retains pacing, timestamps and bounded recovery. Encoder replacement is transactional at the pointer level. Existing software behavior remains the default; hardware enumeration is unchanged and no hardware encoder is activated. Added a real OpenH264 smoke test to Ubuntu CI; local development headers are absent so that test and the Windows DLL build were not run locally. Seven portable C++ tests, v48/v81/v118 checks, phone geometry, JS syntax and four resolution tests passed. Historical full suite not run. Backlog statuses unchanged.

</details>

<a id="release-v118"></a>
<details>
<summary>v118</summary>

# v118 — RTC failure recovery and build pinning
- Fatal encoder exceptions and failed RTC offers invalidate the native lease, cached stereo pair, pose freshness and frame history; generation advances.
- Expired sessions clear RTC state and metadata. Keepalive returns HTTP 409 for inactive sessions; the phone closes the affected peer so existing recovery monitoring can act.
- Successful codec calls (including skipped frames) reset consecutive failure counts. Restart budget remains bounded per session.
- Windows CI checks out the existing vcpkg registry baseline instead of moving master. Windows build not executed here.
- Seven portable C++ tests, v81/v118 checks, native UI syntax, JS syntax, geometry and four resolution tests passed. v118 integration checks are source assertions, not native execution.
- Device-loss recovery, automatic hardware fallback, listener restart, full regression and physical testing remain open. No backlog status promoted.

</details>

<a id="release-v117"></a>
<details>
<summary>v117</summary>

# v117 — Runtime health diagnostics
Adds process-lifetime atomic counters for capture contention, unsupported surfaces, readback busy/failure, invalid mappings, staging/ring pressure, encoder non-send/exception, JPEG and listener/client failures. Controller-only GET /runtime-health, on-demand UI and diagnostic export. Counters are independent snapshots, not a transactional sample. Non-send and busy are not necessarily errors; ringFull means no copy was queued (including allocation failure). Adds missing depth mapping pointer/pitch guard. No new encoder backend or automatic hardware fallback; existing encoder candidate probe remains unverified. Portable tests cover concurrent counter updates and access control. Seven C++ tests, native UI syntax, v114 source checks, geometry and four resolution tests passed. Windows DLL and hardware not tested; full regression not run. Backlog unchanged.

</details>

<a id="release-v116"></a>
<details>
<summary>v116</summary>

# v116 — Resource lifetime hardening

- Added a portable noncopyable scope guard with exactly-once cleanup and explicit early release.
- Applied it to color/depth GPU mapping, JPEG compressor/buffer ownership, Winsock initialization, listener and accepted sockets, and encoder thread shutdown.
- Discard failed color staging textures; reject null mapped color pointers and undersized row pitches.
- Exit the server loop on select errors instead of spinning. Synchronize startup render flags with capture using the existing state lock.
- Added scope guard normal, early and exceptional cleanup tests to CI.

Validation: all six portable C++ test executables compiled and passed; v114 source checks, native UI syntax, JavaScript syntax, geometry and four resolution tests passed. Full regression runner exceeded the available 200-second execution window; no complete result. Windows DLL, actual D3D behavior, encoder shutdown, CrossOver and headset tests remain unverified. No backlog feature promotions. This is a targeted lifetime audit, not a complete thread-safety audit; blocking third-party encoder operations may still delay shutdown.

</details>

<a id="release-v115"></a>
<details>
<summary>v115</summary>

# v115 — Foundation hardening, first increment

- Validate encoder dimensions, FPS and bitrate before replacing an existing session; reject out-of-range live bitrate updates.
- Invalidate published stereo frames and metadata on same-size D3D device replacement.
- Stop logging the controller bearer token and refuse identical controller/headset credentials. Existing token files and plaintext LAN transport remain unchanged.
- Add portable stream-limit boundary tests to CI.
- Preserve all 120 legacy backlog statuses with an explicit native-validation caveat. This is not a feature-by-feature implementation audit.

Validation: five portable C++ test executables compiled and exited successfully; v114 source checks, native UI syntax, JS syntax, geometry and four resolution tests passed. Windows DLL build, full regression suite, CrossOver, GPU device replacement and physical headset tests not run. No claim of completed v116–118 foundation milestones. Remaining work includes resource ownership audit, lifecycle diagnostics, dependency gating, and Windows build validation.

</details>

<a id="release-v114"></a>
<details>
<summary>v114</summary>

v114: Invalidate stereo pairs, pending color/depth readbacks, metadata and resource inventory when observed swapchain dimensions, format or sample count change. This prevents reuse of stale published data after an observed transition. No engine ResizeBuffers call or live resolution control is implemented. Windows/CrossOver runtime unverified.

</details>

<a id="release-v113"></a>
<details>
<summary>v113</summary>

# v113 — Experimental sparse desktop presentation
Opt in by creating Data/SKSE/Plugins/PhoneVR-sparse-present.enable and setting bPhoneVRIndependent=1 in SkyrimPrefs.ini [Display], then restart. Requires active stream, black desktop, fresh stereo pair, successful staging copy submission, windowed legacy blt swap chain. Skips the two explicit hook Present calls when eligible, flushes GPU commands, and permits a normal Present at least every 250 ms while eligible. Defaults off. Flip-model and fullscreen chains are excluded. Other engine Present calls are unaffected. This is not offscreen or headless rendering; the window and swap chain remain required. No measured speedup or Windows/CrossOver runtime validation. Remove marker and restart to disable. Portable exhaustive policy test (512 combinations), v109/v110 regression and native UI syntax passed.

</details>

<a id="release-v112"></a>
<details>
<summary>v112</summary>

v112 adds an opt-in controller resource inventory. During an active matching stream, a five-second request window samples each eye at most once per second before Present. OM render targets, depth and PS/VS/CS SRV slots are enumerated; 2D texture and view formats, dimensions, samples, mips, array size and bind flags are exported. No pixel readback, material identification, shader interception or illumination extraction. COM references are scoped. Other shader stages and earlier passes are not inspected. Windows compilation and runtime are unverified.

</details>

<a id="release-v111"></a>
<details>
<summary>v111</summary>

# v111 — Overlay visibility culling

v111: Conservative per-eye headset overlay culling for projected markers, light circles and flow arrows. Trails retain existing clipping. Full-eye processing and native geometry unchanged. Padding is heuristic (24/48/80+ pixels); edge labels may differ. Tests: v111, native UI, v110 passed. Windows and headset runtime unverified.

</details>

<a id="release-v110"></a>
<details>
<summary>v110</summary>

# v110

v110: Release idle GPU staging resources, stop encoder once per observed idle transition, and suppress black desktop when the last stereo pair is older than 500 ms. No engine draw suppression or headless rendering. Windows/CrossOver runtime unverified.

</details>

<a id="release-v109"></a>
<details>
<summary>v109</summary>

# v109

v109: Reset native pacing when disabled; avoid mutating engine present interval; bound four GPU query polling loops to 100 ms each. Timeout allows execution to proceed without confirmed GPU completion; runtime safety requires testing. Present remains tied to swap chain. No true desktop independence. Tests: test_v109.py, test_v108.py, test_native_ui.py passed. Windows and CrossOver unverified.

</details>

<a id="release-v108"></a>
<details>
<summary>v108</summary>

# v108

v108 adds validated near-plane asymmetric frustum to pixel-intrinsics conversion for the CPU positional warp reference. Tests cover unequal horizontal and vertical bounds, invalid inputs and asymmetric image mapping. No live projection integration or 6DoF tracking. Windows and headset unverified.

</details>

<a id="release-v107"></a>
<details>
<summary>v107</summary>

# v107

v107 adds a standalone C++ reference forward positional warp with calibrated pinhole intrinsics, linear/reversed depth, nearest-depth collision resolution and explicit holes. Not wired to live capture or headset; frame-matched depth and measured translation remain required. No hole filling or combined rotation. Windows and headset unverified.

</details>

<a id="release-v106"></a>
<details>
<summary>v106</summary>

# v106

v106 records GPU copy submission times per eye, rejects captures older than 100 ms, clears pending eye freshness on device changes, and exposes pairSkewMs and rejectedPairs in status, live diagnostics and export. Rejection count is process lifetime. No motion interpolation or physical synchronization guarantee. Windows and headset runtime unverified.

</details>

<a id="release-v105"></a>
<details>
<summary>v105</summary>

# v105

Experimental browser animation-frame rotational refresh from immutable presentation. Requires perspective and roll reprojection enabled, exact media-time match, sensor and frame age <=150 ms, and existing neutral-optics restrictions. Restores original on rejection. No hardware vsync guarantee; GPU runtime and Windows/CrossOver unverified. Per-refresh canvas copies and GPU uploads may be expensive.

</details>

<a id="release-v104"></a>
<details>
<summary>v104</summary>

# v104

Experimental opt-in WebGL2 inverse rotational ray warp, separate eye poses, assumed symmetric 90-degree vertical FOV. Requires neutral optics, full eye regions, no world/flow/depth overlays. Rejects rotations above 0.08 rad; black outside source; no correction on failure. Axis mapping, shader execution, calibrated asymmetric projection, performance and physical runtime unverified. No asynchronous refresh.

</details>

<a id="release-v103"></a>
<details>
<summary>v103</summary>

# v103 — Frame timing diagnostics

WebRTC video callbacks report optional browser-estimated capture-to-expected-display and receive-to-expected-display durations, frame decoding duration and exact RTP-matched stereo quaternion difference. Samples expire after three seconds and reset on new negotiation. Missing or invalid fields are omitted. These are browser clock-domain estimates, not measured photon latency or optical stereo alignment. No new native rendering changes. Controller export schema version updated, but these new live headset measurements are not included in the export.

Tests passed: ci/test_v103.py, ci/test_v102.py, ci/test_native_ui.py. Windows build and physical headset unverified.

</details>

<a id="release-v102"></a>
<details>
<summary>v102</summary>

# v102

v102: Sensor discontinuity recovery preserves the last relative orientation across gaps over 250 ms or implausible angular jumps, resetting velocity and smoothing history. This does not correct slow drift and may discard legitimate rapid movement. Automatic axis calibration and continuous render-pose matching remain open.

</details>

<a id="release-v101"></a>
<details>
<summary>v101</summary>

# v101

Experimental first-order pinhole rotational flow using matched headset poses, assumed 90-degree vertical FOV, and 70% image agreement with spatial coverage. Enabled by existing rotation and expansion controls. Falls back to roll or image-only compensation. Depth-dependent parallax remains open; physical axes, FOV, timing and performance unverified.

</details>

<a id="release-v100"></a>
<details>
<summary>v100</summary>

# v100

Experimental matched-frame headset roll compensation uses exact RTP metadata, bounded pose changes and image consensus. Existing image-only compensation is fallback. Native camera and player translation compensation remain open. No Windows or physical headset validation. Existing rotation checkbox enables the experiment; no new setting. Metadata may arrive too late for flow sampling.

</details>

<a id="release-v99"></a>
<details>
<summary>v99</summary>

# v99

v99: Experimental fullscreen logarithmic distance bands using capture projection planes; invalid samples transparent. Fullscreen freshness includes server sample age. No persistent mapping, physical normals or silhouettes. Windows and headset runtime unverified.

</details>

<a id="release-v98"></a>
<details>
<summary>v98</summary>

# v98

v98: Optional projected marker depth filtering, conservative neighborhood comparison, server depth age header, predicted endpoint checks, invalid blend color fix. Depth is not frame synchronized; age excludes transport time; unknown depth preserves markers. No full trail clipping or image-motion occlusion. Windows/CrossOver unverified.

</details>

<a id="release-v97"></a>
<details>
<summary>v97</summary>

# v97

v97: Added fullscreen contour, foreground darkening and relative slope overlays. Invalid samples and invalid gradient neighbors are transparent. Foreground cutoff uses normalized raw depth, not physical distance. Existing optical/reprojection restrictions and freshness limits retained. Targeted v97, v96 and native UI tests passed; Windows and physical runtime unverified.

</details>

<a id="release-v96"></a>
<details>
<summary>v96</summary>

# v96

v96 adds experimental fullscreen fog, depth color and tiled distance acuity using raw depth. Fullscreen effects skip radial distortion, digital margins and enabled reprojection; local cache age limited to 500 ms, not capture age. No exact frame matching or physical distance. Acuity uses 16x16 tiles per eye and is not benchmarked.

</details>

<a id="release-v95"></a>
<details>
<summary>v95</summary>

# v95 — Depth reliability

v95: Depth configuration revisions reject obsolete pending GPU readbacks, reset probe timers and diagnostics, and reject samples older than three seconds. Portable revision tests, variable depth grid tests and native UI syntax passed. Windows build, actual scene depth source, frame synchronization and physical distance remain unverified.

</details>

<a id="release-v94"></a>
<details>
<summary>v94</summary>

# v94 — Local discovery

Optional macOS helper `python3 PhoneVR/discover_mac.py` advertises `_phonevr._tcp` using dns-sd while a local TCP listener is reachable. Checks every three seconds; no credentials advertised. Browse with `dns-sd -B _phonevr._tcp local.` and resolve with `dns-sd -L "PhoneVR Skyrim" _phonevr._tcp local.`. Use the existing role token when opening the resolved host and port. The helper is not an authenticated health check and may advertise another service on the configured port. Browser discovery, HTTPS hostname trust, actual Bonjour operation on Mac and WebSocket control remain unverified or open. No native changes.

</details>

<a id="release-v93"></a>
<details>
<summary>v93</summary>

# v93

v93: Optional WebRTC receiver jitterBufferTarget hint (0–80 ms), adjusted every four seconds with +20/-5 ms bounds. Congestion proxy, not measured packet loss. Manual mode restores null target. Unsupported receivers retain browser defaults. Fixed stale peer diagnostic ownership. Tests v93, v92 and native UI syntax passed. Physical browser support, Windows build, CrossOver, resource monitoring and benchmarks remain unverified/open.

</details>

<a id="release-v92"></a>
<details>
<summary>v92</summary>

# v92

v92: interval WebRTC receiver bitrate, decode FPS, decoder drops, packet loss, decode and buffer timing; reject reset counters and old peers; serialize diagnostic polling. Physical end-to-end latency and native drop attribution remain open.

</details>

<a id="release-v91"></a>
<details>
<summary>v91</summary>

# v91

v91: Combined environment and adaptive threat context modes request actor, light and projectile references together. Fixed threat-priority weights, no automatic weather/time switching. Targeted Node and UI syntax checks passed; native runtime unverified.

</details>

<a id="release-v90"></a>
<details>
<summary>v90</summary>


v90: Optional persistent actor exertion heat, fast warming and slow cooling, bounded 64 actor cache, reset on missing samples or mode exit. Simulated heat only; no physical temperatures, spatial trails, weather or game time. Targeted v90, v89 and UI syntax tests passed; native runtime unverified.

</details>

<a id="release-v89"></a>
<details>
<summary>v89</summary>

# v89

v89 adds movement-based sound proxy and actor-distance scent proxy in World perception, and static normalized depth bands in Live depth. No audio event hooks, acoustic propagation, scent history or raycasting. Existing depth capture opt-in required. Targeted v89, v88 and native UI syntax tests passed; Windows and CrossOver unverified.

</details>

<a id="release-v88"></a>
<details>
<summary>v88</summary>

# v88 light perception

v88: Added light source bearing (player-relative hue) and proximity (distance-only inverse-square-like weight) modes using existing native light references. Both use radar/projected overlays and existing controller settings. No actual emission direction, intensity, shadows or material extraction. Passed ci/test_v88.py, ci/test_v61.py and ci/test_native_ui.py; native runtime unverified.

</details>

<a id="release-v87"></a>
<details>
<summary>v87</summary>

# v87

v87: facing-player and hostile action proxies integrated into world perception. Facing uses actor yaw and relative horizontal position; hostile intent uses attack, casting, combat and tracked approach. No line-of-sight, AI detection, target verification or trap detection. Portable C++ and JS tests and native UI syntax passed; Windows/CrossOver runtime unverified.

</details>

<a id="release-v86"></a>
<details>
<summary>v86</summary>


## v86 — Creature and locomotion perception
Race form ID color signatures, velocity-based locomotion and direction-change modes. Unknown race and invalid velocity samples suppressed. Colors may collide and change with load order; no semantic species or animation gait classification. Windows build and physical runtime unverified.

</details>

<a id="release-v85"></a>
<details>
<summary>v85</summary>

v85: integrated WebGL2 radial lens warp for GPU-enabled headset presentation, with per-eye cropped sampling, black out-of-range pixels and existing tiled fallback. Native UI syntax passed. Shader execution, visual alignment and performance unverified. GPU motion estimation and full GPU pipeline remain open.

</details>

<a id="release-v84"></a>
<details>
<summary>v84</summary>


v84: reuse compatible depth staging textures across captures; discard on map failure or device/format/size change. Clear cached grids on configuration changes and reject pending results with mismatched grid size. Full depth readback remains; GPU sampling and zero-copy are not implemented. Variable depth grid and native UI tests passed; Windows compilation and runtime unverified.

</details>

<a id="release-v83"></a>
<details>
<summary>v83</summary>

v83: extracted CPU I420 reference conversion and added planar encoder input. GPU shader, staging and capture integration remain open. Portable C++ color tests passed; Windows build unverified.

</details>

<a id="release-v82"></a>
<details>
<summary>v82</summary>

Standalone macOS VideoToolbox hardware-only H.264 synthetic frame probe. Run python3 PhoneVR/probe_videotoolbox.py on macOS with Xcode command line tools. No Skyrim frame transport or WebRTC integration. Swift build/runtime unverified; Python syntax and non-macOS rejection checked. OpenH264 unchanged.

</details>

<a id="release-v81"></a>
<details>
<summary>v81</summary>

# v81

v81: OpenH264 reinitialization after three encode errors, maximum two per session; preserves bitrate/FPS and requests keyframe. Normal skips excluded. Hardware backend and hardware fallback remain open. Portable recovery policy and UI syntax passed; native compilation and runtime unverified.

</details>

<a id="release-v80"></a>
<details>
<summary>v80</summary>

Media Foundation hardware H.264 candidate enumeration via dynamically loaded mfplat.dll. Controller-only explicit probe. No hardware encoding or activation yet. OpenH264 unchanged. Windows build and CrossOver runtime unverified.

</details>

<a id="release-v79"></a>
<details>
<summary>v79</summary>

# v79
Residual acceleration compares compensated velocities along raw displacement; resets on compensation changes. GPU exposure uses two RGBA8 2x1 textures, 16x16 samples per eye, fixed .12 adaptation per update. Quantized exposure and image-derived motion are limitations. No actual camera pose compensation or adjustable adaptation time constant.

</details>

<a id="release-v78"></a>
<details>
<summary>v78</summary>


v78: continuous exact RTP cache lookup, HTTP history fallback after 350 ms metadata silence, foreground video/JPEG stall watchdog (8 s), bounded retry backoff (3–30 s). No late-frame matching or physical recovery validation. Targeted v78 and UI syntax checks passed; final v77 rerun timed out.

</details>

<a id="release-v77"></a>
<details>
<summary>v77</summary>

v77: Live WebRTC sender pacing cap (10–60 FPS), optional raw stereo JPEG preview at 1 Hz without extending stream lifetime, and controller edits limited to shared settings fields. Existing exact revision conflict protection retained. No controller ownership lease or independent controller identities. Encoder internal rate control remains configured at startup; runtime unverified. Tests: test_v77, test_v76, test_native_ui passed.

</details>

<a id="release-v76"></a>
<details>
<summary>v76</summary>

# v76

Controller estimates centered landscape lens regions from a fresh headset status response, with 50–100% region scale and even dimensions capped at 2048. This is geometry estimation, not measurement of physical optics. Native resolution verification compares observed swapchain dimensions to desired settings; it does not prove all renderer settings applied or that observation is fresh. Publish-and-restart uses existing opt-in Mac supervisor, synchronizes settings and stops headset desired mode first. Save game before restart. Actual CrossOver restart and Windows build unverified.

Tests passed: ci/test_v76.py, ci/test_native_ui.py, ci/test_v75.py. Full suite not run.

</details>

<a id="release-v75"></a>
<details>
<summary>v75</summary>

# v75
Separate optical WebGL2 pass after perception. Neutral bypass; fallback neutral on failure. Digital margin shrinks image, not extra native render area. Margin disabled for flow/projected overlays. Older calibration files accepted. Native acknowledgment and thermal monitoring remain partial.

</details>

<a id="release-v74"></a>
<details>
<summary>v74</summary>

# v74
JPEG responses carry X-PhoneVR-Pair generation:sequence. Browser counts unique successfully painted pairs and repeat responses per measurement window. Battery API is optional; unsupported temperature is explicitly unavailable. Native configuration acknowledgment remains partial. No native build or physical testing performed. Targeted v74 logic/source checks and JS syntax passed.

</details>

<a id="release-v73"></a>
<details>
<summary>v73</summary>

# v73
Calibration-only JSON export/import with strict field whitelist, 16 KiB import limit and local backup. Headset reports a 32-bit revision fingerprint of the shared settings it received; this is not proof of native application and hash collisions are possible. Controller displays offline, activation, pending save, waiting for receipt and idle stream guidance. Action errors are separate from periodic status. Targeted v73, v72 and native UI syntax tests passed. Native compilation and full regression not run. Configuration acknowledgments remain partial pending native application verification.

</details>

<a id="release-v72"></a>
<details>
<summary>v72</summary>

# v72

See CHANGELOG.md and VALIDATION.md. Hidden controls retain values. Native compilation and actual browser interaction are unverified. Presets are stylized.

</details>

<a id="release-v71"></a>
<details>
<summary>v71</summary>

# v71 presentation diagnostics
Browser presentedFrames counters provide a rolling approximately one-second pair rate and cumulative callback gaps, reset on new WebRTC session. Gaps are missed observations, not proof of decoder drops. Controller receives bounded integer tenths of pairs/s and gaps through existing status polling. Stale values expire locally after three seconds; offline server status zeros counters. JPEG and browsers without video callbacks do not report these metrics. No frame interpolation or synchronization changes. Native compilation and hardware testing pending.

</details>

<a id="release-v70"></a>
<details>
<summary>v70</summary>

# v70 — experimental screen correction
Optional yaw/pitch screen translation alongside existing matched roll. Requires rollReproject, neutral lens distortion and zero configured eye rotations. Signed gains -2..2 default zero; axes/signs need physical calibration. Rejects pose delta above .08 rad and normalized shift above .06. Existing exact RTP and freshness guards retained. This is a screen-space approximation, not perspective timewarp; it moves overlays too and may expose black borders. Configured eye settings may differ from applied native settings. No native changes. Targeted v70 and UI syntax passed; older regression command timed out. Native build/runtime unverified.

</details>

<a id="release-v69"></a>
<details>
<summary>v69</summary>

# v69 tracking prediction
Sensor-time angular velocity estimation uses a 35 ms exponential filter, immediate reset on reversal or stop, valid intervals 4–150 ms, and a 15 rad/s rejection threshold. Prediction is capped at 100 ms and 15 degrees. Screen orientation changes recenter automatically; stale or hidden tracking clears prediction history. Existing controller prediction controls remain. No native changes. This is not measured motion-to-photon compensation. Targeted Node tests passed; older regression command timed out; native runtime unverified.

</details>

<a id="release-v68"></a>
<details>
<summary>v68</summary>

# v68 — Experimental image motion compensation
Optional radial expansion suppression extends translation and roll compensation with a robust similarity-flow fit. Enable on controller under Image motion and set common motion suppression above zero. Requires 8 vectors, 70% consensus and spatial coverage; falls back to prior roll estimator. Independent eyes; direction and velocity only. Acceleration unchanged. Not native camera pose compensation, cannot distinguish global moving objects or depth-dependent parallax. Targeted v68 and v44 tests passed; native UI test timed out. Windows and headset unverified.

</details>

<a id="release-v67"></a>
<details>
<summary>v67</summary>

# v67 — Depth layers and occlusion candidates
Adds three relative depth bands and thresholded signed depth discontinuities to the headset inset. Existing cutoff and strength controls are reused. Invalid samples remain magenta and invalid neighborhoods gray. These are diagnostic cues, not verified occlusion or actor visibility; no frame alignment is assumed. No new native requests or rendering passes. v67, v66 and v65 targeted tests passed; native UI test timed out. Native compilation and runtime unverified.

</details>

<a id="release-v66"></a>
<details>
<summary>v66</summary>

# v66 — Headset spatial geometry

Exposes existing relative depth slope and signed near/far boundary modes in the headset inset selector. Adds local depth relief (gradient magnitude derived from the relative normal). Flat regions are dark; steeper gradients brighter. Missing neighbors and border pixels are neutral gray. These are nonlinear screen-space depth heuristics, not physical surface normals or synchronized geometry. No new native sampling, requests or rendering passes. Controller settings use the existing liveDepth field. Tests v66, v65 and v64 passed; native build and runtime unverified.

</details>

<a id="release-v65"></a>
<details>
<summary>v65</summary>

# v65
Adds fog, acuity and foreground depth inset modes. Strength and cutoff changes invalidate cached maps. No full-screen overlay or new native capture. Targeted v64/v65 tests passed.

</details>

<a id="release-v64"></a>
<details>
<summary>v64</summary>

# v64 headset depth
Experimental per-eye diagnostic insets, raw nonlinear depth, not frame matched. Polling alternates eyes every 250 ms, one outstanding request, 800 ms timeout. Local cache expires after 1.5 s; server samples may be up to 3 s old. Requires PhoneVR-depth.enable. Native runtime unverified.

</details>

<a id="release-v63"></a>
<details>
<summary>v63</summary>

# v63 behavioral perception
Three controller-selectable actor modes: behavior signature, physical exertion proxy, combat activity. Reuses existing actor snapshots, radar and projected markers; no new native API or scan. Unknown stamina is not interpreted as depletion. Behavior is a heuristic, not AI intent or creature-specific gait. No environmental sensing added. Native runtime unverified.

</details>

<a id="release-v62"></a>
<details>
<summary>v62</summary>

# v62 — Experimental projectile perception
Two controller modes: projectile motion and projectile danger. Current-cell loaded projectile references are sampled only on request, up to 64 results and 4096 inspected references. Velocity is estimated from successive positions; relative velocity accounts for player translation. Linear closest approach uses a two-second horizon and 180-unit radius. Existing radar and projected markers/optional trajectory lines are reused. No ownership, gravity, collision, trap or occlusion prediction. Fast projectiles can be missed between samples. Native CommonLib compilation and runtime are unverified. Portable C++ math and Node signal tests, v61 regression and UI syntax passed.

</details>

<a id="release-v61"></a>
<details>
<summary>v61</summary>

# v61 — Native light reference perception
Select Native light sources (experimental) in the world signal mode on the controller. Existing radar and projected placement, range and strength controls apply. The headset requests light sampling only in this mode. The main-thread task visits at most 4096 references in the player's current cell and emits at most 64 loaded light references within 4096 game units. Marker strength is a distance heuristic, not measured illumination. No neighboring exterior cells, equipped torches, shader lights, occlusion, actual light intensity/color, or light direction are guaranteed. Native CommonLib API compilation and runtime are unverified. Targeted Node signal and source checks passed; combined UI regression timed out.

</details>

<a id="release-v60"></a>
<details>
<summary>v60</summary>

# v60
Named preset writes now compare the exact previously read hex collection before replacement. Controller-only backup retrieval enables explicit, validated restoration using the existing shared-settings compare-and-swap. Diagnostics export uses an allowlist of numeric and boolean fields; no URLs, credentials or profile contents. Backup restore requires readable current settings; oversized or unreadable files still require manual repair. No automatic restore on startup. Native build and live browser integration unverified.

</details>

<a id="release-v59"></a>
<details>
<summary>v59</summary>

# v59 adaptive streaming
Four-second sampling, single in-flight update, peer identity checks, three clean samples before 8% recovery, 20% moderate and 35% severe reductions. Jitter thresholds 40/80 ms; stall means no received packets in a sample. Presets low 1500 kbps/20 FPS, balanced 4000/30, high 9000/45. FPS applies at next start; no live resolution or FPS changes. Disabling adaptation restores configured bitrate. Thresholds are heuristics, not measured CrossOver performance. Native compilation and live congestion tests remain open. Targeted adaptive and UI syntax tests passed; v58 rerun timed out.

</details>

<a id="release-v57"></a>
<details>
<summary>v57</summary>

# v57 configuration safeguards
- Export schema 7; import schema 6 or 7 using existing validation. No settings field changes.
- Active settings writes compare the exact previously read hex value with disk before replacing it. The serial HTTP worker makes this a compare-and-replace for plugin clients. External file edits are not synchronized.
- On conflict, local edits are saved in browser recovery storage and the next poll reads server settings. The previous server value is backed up to PhoneVR-shared.hex.bak before replacement. Manual backup restoration only.
- Old browser tabs must reload; writes without a base are rejected. Named server preset collection still uses last writer wins.
- Targeted v57, native UI and v22 tests passed. Native compilation and runtime not verified.

</details>

<a id="release-v56"></a>
<details>
<summary>v56</summary>

# v56 — Pairing and recovery
Controller-only GET /pair-link returns the existing headset credential. The controller can display a same-origin private pairing URL. No automatic discovery, credential rotation or QR code. Use trusted LAN/HTTPS; anyone with the link has headset access.
Browser API calls have a four-second timeout. Peer monitoring detects failed/closed states or disconnected for three seconds, clears the heartbeat and releases the video source. Remote start retries respect the reconnect checkbox after the first attempt. Stale track callbacks are ignored. Physical connection recovery and native compilation remain unverified.

</details>

<a id="release-v55"></a>
<details>
<summary>v55</summary>

# v55 lifecycle hardening
Serialize start/stop, recheck running under capture lock, join workers before clearing CPU and GPU capture caches, invalidate stopped session metadata, catch encoder worker creation failure and peer close exceptions. Source checks only; D3D resource release and shutdown behavior require Windows/CrossOver runtime validation.

</details>

<a id="release-v54"></a>
<details>
<summary>v54</summary>

# v54
Bounded regression runner, per-test JSON results and stricter GPU smoke assertion. Native runtime remains unverified.

</details>

<a id="release-v53"></a>
<details>
<summary>v53</summary>

# v53 stability

Bounded HTTP read/write loops, reject incomplete headers, release state lock before metadata send, reset running on socket startup failure, join old worker before restart and clear token buffers. HTTP remains serial; blocking socket calls may exceed loop deadlines by one socket timeout. Native build unverified.

</details>

<a id="release-v52"></a>
<details>
<summary>v52</summary>

# v52 stability repair
Fixed v51 cache fixture and integrated native metadata publishing and browser reception. Cache is peer-local, bounded to 64 records and 500 ms, rejects older generations and future local receipt times. HTTP history fallback polls at 100 ms only when the data channel is not open and roll correction is enabled. Missing metadata skips correction; no video buffering added. Invalid start requests no longer stop the current encoder. Removed duplicate CI test and nested v50 source tree. Targeted v49–v51 and native UI tests passed; broad regression attempt timed out. Windows build, data-channel negotiation and physical operation remain unverified. Roll correction remains opt-in.

</details>

<a id="release-v51"></a>
<details>
<summary>v51</summary>

# v51 experimental metadata transport
Unordered, zero-retransmission WebRTC data channel sends pose metadata after video submission. Browser cache holds 128 entries, accepts exact RTP matches up to two seconds old. HTTP lookup remains available when the channel is not open; missing records on an open channel skip correction. Sender skips metadata when buffered amount reaches 16 KiB. No new rendering passes. Native build, data channel negotiation and physical headset behavior unverified. Metadata may arrive after video; no waiting or added video buffering is introduced.

</details>

<a id="release-v50"></a>
<details>
<summary>v50</summary>

# v50
Optional matched-frame roll-only canvas correction, disabled by default. Exact RTP match, unchanged callback serial and media time, fresh tracking, response under 80ms, bounded rotation and cross-axis rejection required. One outstanding HTTP lookup, up to 60Hz when enabled, 500ms timeout. No full yaw/pitch reprojection, no asynchronous refresh warp, no depth correction. Canvas copy adds phone overhead; physical axis/sign and browser timing compatibility unverified. Strict guards may prevent any correction on some browsers. No native renderer changes.

</details>

<a id="release-v49"></a>
<details>
<summary>v49</summary>

# v49
Bounded 128-record native metadata history, two-second lookup expiry, exact RTP lookup and browser video-frame callback sampling at up to 4 Hz. Diagnostic only: no reprojection, no guarantee of browser RTP support or native RTP correspondence. History cleared on new offer, generation changes and encoder errors. Windows build and physical runtime not verified.

</details>

<a id="release-v48"></a>
<details>
<summary>v48</summary>

# v48 — Encoded frame metadata
Authenticated GET /frame-meta returns the latest H264 frame submitted to the WebRTC track, with generation, native pair sequence, RTP timestamp, two capture poses and CPU conversion/encoding/send-call duration. Metadata is published only after the send call returns, rejected after two seconds or generation change, and reset on new offer. This is a latest-only diagnostic, not a decoded-frame association or delivery acknowledgment. JPEG fallback is unchanged. No reprojection. Windows build and physical runtime unverified.

</details>

<a id="release-v47"></a>
<details>
<summary>v47</summary>

# v47 — Capture-time pose metadata
Passes the existing render-pair head quaternion into both capture hooks, preserves it through asynchronous readback, and snapshots both eye poses when a stereo pair is assembled. Status reports angular difference between eye poses, with unavailable data represented by -1. This is diagnostic only: no pose is attached to the encoded video, and no reprojection is enabled. Native compilation and actual pose provenance remain unverified.

</details>

<a id="release-v46"></a>
<details>
<summary>v46</summary>

# v46 — Native pair timing diagnostics
Tracks monotonic stereo pair assembly time and reports age and stream generation through the existing status endpoint. Browser pair-rate calculation rejects generation changes and invalid intervals. Pair age is server-side queue freshness, not capture-to-display latency or a timestamp attached to an encoded frame. No new rendering passes. Native build and runtime unverified.

</details>

<a id="release-v45"></a>
<details>
<summary>v45</summary>

# v45 presentation optimization
WebRTC presentation skips repeated media timestamps and avoids resizing the canvas unless physical viewport dimensions change. JPEG presentation also avoids redundant resizing. Both paths explicitly clear the canvas before painting. Old WebRTC animation loops terminate when their peer is replaced. This is a presentation optimization, not rotational reprojection; media timestamps are not native pose timestamps. Settings and overlays update on the next video frame. Actual latency and browser compatibility are unmeasured.

</details>

<a id="release-v44"></a>
<details>
<summary>v44</summary>

Optional roll-like screen-space motion suppression fits a robust translation and rotation field to existing per-eye flow vectors, correcting for image aspect ratio. Requires six vectors, spatial separation and 60% consensus; falls back to translation. Disabled by default, uses existing strength and shared controller settings. No camera pose, yaw/pitch or depth compensation; acceleration remains unchanged. No native changes. Windows/CrossOver runtime unverified.

</details>

<a id="release-v43"></a>
<details>
<summary>v43</summary>

# v43 — Bright-region perception
Optional Bright regions mode in the image-motion panel uses existing per-eye luminance sampling. Adjustable threshold, weighted centroids in 4x4 tiles, lens-mapped markers, shared controller settings. No new native hooks or network data. This detects bright image regions, not actual game light objects or illumination direction in world space. Disabled unless selected. Native runtime unverified.

</details>

<a id="release-v42"></a>
<details>
<summary>v42</summary>

# V42 — Actor movement channels

Adds horizontal locomotion, absolute vertical movement and relative recession signals, using existing tracked actor velocity and approach. Independent blend weights default to zero. Missing or untracked data is suppressed. No new native hooks. These are kinematic cues, not gait recognition, animation classification, or intent detection. Recession includes player movement. Controller settings use existing shared configuration. Native runtime unverified.

</details>

<a id="release-v41"></a>
<details>
<summary>v41</summary>

# V41 — Common image motion suppression
Controller setting 0–1 (default off) subtracts a robust per-eye median screen-space velocity from direction and velocity overlays only, when at least six vectors exist and 60% agree within a bounded tolerance. Acceleration remains raw. This is a translation heuristic, not camera-pose or depth-based compensation; moving crowds can be suppressed and camera rotation, parallax and sparse features remain unresolved. No additional rendering or network stream. Native runtime unverified.

</details>

<a id="release-v40"></a>
<details>
<summary>v40</summary>

# V40 — geometric depth diagnostics
Adds relative depth slope and foreground/background discontinuity previews on the controller. Red marks a locally nearer sample beside farther neighbors, blue marks a farther sample beside nearer neighbors. Strength controls gradient gain. Borders and invalid neighbors are excluded. These are image-space depth gradients, not calibrated surface normals or actor occlusion. No headset changes, extra renderer hooks or rendering passes. Native depth provenance and synchronization remain unverified; actor occlusion is intentionally not enabled.

</details>

<a id="release-v39"></a>
<details>
<summary>v39</summary>

# V39: configurable diagnostic depth sampling
Controller can select 32, 64 or 128 square samples and 1, 2 or 4 Hz per eye. Defaults remain 32 and 1 Hz. Settings are session-local and controller-authorized; depth opt-in file remains required. Packet length determines grid size; legacy consumers must retain defaults. Full texture staging copies remain necessary, so higher rates increase GPU transfer overhead. No occlusion or headset depth processing: exact frame alignment and depth provenance are not established. Windows compilation and runtime not verified.

</details>

<a id="release-v38"></a>
<details>
<summary>v38</summary>

# v38
Capture-time projection snapshots, per eye, with a 100 ms freshness gate and nonblocking projection lock. The snapshot travels with the asynchronous depth readback and is returned atomically with the 16-bit map via controller-only /depth-packet (two little-endian float32 planes followed by 1024 uint16 samples). Missing planes are zero and rejected in automatic mode. Eye changes during requests discard results. Legacy endpoints retained. This is not exact color/depth synchronization; no headset occlusion enabled. Native compilation and runtime remain unverified.

</details>

<a id="release-v37"></a>
<details>
<summary>v37</summary>

# v37 — Current projection diagnostics
Optional controller depth preview uses near/far planes from the current per-eye game projection, via authenticated controller endpoint. Rejects missing or older than 250 ms projection snapshots. Manual settings remain default. This is not capture-time projection metadata; eye routing and depth provenance remain unverified. No occlusion or self-motion compensation is implemented. No new rendering passes. Windows build and runtime untested.

</details>

<a id="release-v36"></a>
<details>
<summary>v36</summary>

# V36: diagnostic depth transformations
Controller-only grayscale, proximity color, depth fog, depth discontinuity contours and distance-dependent block sampling previews. Adjustable strength for fog, contours and block sampling. Invalid samples remain magenta; contours ignore invalid neighbors and do not wrap rows. Uses existing 32x32 per-eye maps and manual projection. These are transformations of diagnostic depth, not the live color stream; no synchronized headset effects or occlusion. No new native hooks or rendering passes. Native build and runtime remain unverified.

</details>

<a id="release-v35"></a>
<details>
<summary>v35</summary>

# V35: higher precision eye-tagged depth
The controller-only diagnostic endpoint now returns 1024 little-endian uint16 samples (0–65534 valid, 65535 invalid). Each capture is tagged with the existing color capture eye flag and submission timestamp; separate eye caches and probe intervals avoid overwriting the opposite eye. Stale and previous-session samples are rejected. Pending staging resources are discarded on device change. Controller selects either eye. This is not frame synchronization: eye mapping and scene depth provenance are unverified, and the two maps can have different capture times. No headset occlusion or automatic projection extraction is implemented. Depth remains opt-in. Native compilation and runtime validation required.

</details>

<a id="release-v34"></a>
<details>
<summary>v34</summary>

# V34 depth diagnostics
Opt-in depth capture now publishes a 32x32 raw depth map, quantized to 0–254 (255 invalid). Controller-only authenticated endpoint rejects stale or previous-session samples. Controller preview supports manual near/far perspective linearization and reversed Z. This is diagnostic only: no confirmed projection parameters, eye synchronization, or headset overlay. Quantization before linearization limits precision, especially at distance. Native Windows and CrossOver validation remain required. Enable using PhoneVR-depth.enable as in v33.

</details>

<a id="release-v33"></a>
<details>
<summary>v33</summary>

# v33 experimental depth readback
Opt in by creating an empty Data/SKSE/Plugins/PhoneVR-depth.enable before launching Skyrim. During streaming, attempts a staging copy at most once per second for matching single-sample, single-subresource depth textures. Nonblocking map on subsequent captures; sparse raw normalized depth statistics in controller diagnostics. Unsupported formats or failed copies may yield no data. Not linear distance, not synchronized to video, not an occlusion implementation. Full texture copy has overhead; disabled by default. Windows/CrossOver runtime unverified.

</details>

<a id="release-v32"></a>
<details>
<summary>v32</summary>

# V32
Experimental casting animation channel (IsCasting graph variable, unknown suppressed), independent blend weight defaults to zero. A once-per-second D3D11 bound depth-stencil descriptor probe during active capture reports dimensions, resource DXGI format and sample count. No depth pixels are copied, no extra render pass, no occlusion claims. Present-time binding may be absent or unrelated to scene depth. Native compile and runtime remain unverified. Projectiles and directional lights remain open.

</details>

<a id="release-v31"></a>
<details>
<summary>v31</summary>

# V31 spatial perception
Projected actor markers support distance fade, concentric distance rings and numeric distance labels in Skyrim units, alongside existing size and color modes. Markers are painted far-to-near. Invalid distances are rejected. Settings use the existing shared worldDepth control. This is actor-distance encoding, not depth-buffer extraction or occlusion. No new native API calls or rendering passes. Tests: test_v31, test_native_ui, test_world_ui, test_v30 passed locally. Windows compilation and physical devices not tested.

</details>

<a id="release-v30"></a>
<details>
<summary>v30</summary>

# v30: attack animation and predicted encounters
Adds optional attack animation graph sampling (`IsAttacking`; unknown=-1) and hostile encounter perception based on relative velocity, closest approach within two seconds and a 180 game-unit radius. Both channels are independently selectable and blendable, default weights zero. No additional rendering passes. Graph variable availability varies by actor and native API compilation is unverified. Encounter is a linear estimate, not collision detection or intent. Depth, light sources, spells and projectiles remain open. V30, V29, V28 and native UI tests passed; packaging test timed out. Windows and physical devices not tested.

</details>

<a id="release-v29"></a>
<details>
<summary>v29</summary>

# V29
Adds actor health depletion, stamina depletion and magicka signals, individually or blended with existing signals. Ratios use permanent actor values as reference, not guaranteed effective maximum; invalid values are suppressed. Adds stylized cat, moth, gecko and frog visual presets, not validated biological models. All new signal weights participate in shared settings. Native API compilation and runtime are unverified. Attack states, spells, projectiles, lights and depth remain open.

</details>

<a id="release-v28"></a>
<details>
<summary>v28</summary>

# V28: game-aware signals
Adds engine hostility classification, approaching-hostile heuristic, and weighted RGB/opacity blending of six signals. Exterior actor sampling now permits nearby high-process actors in the same worldspace across cell boundaries; interiors remain same-cell. Existing 64 actor and 4096 unit bounds remain. Hostility is not attack intent; markers are not occlusion tested. Controller settings synchronize through existing shared configuration. Native CommonLib calls require Windows build validation. No spells, projectiles, lights or actor-value sampling added yet.

</details>

<a id="release-v27"></a>
<details>
<summary>v27</summary>

# v27 — head tracking tuning
Controller-shared numeric settings: 20–60 Hz target (default 50), smoothing 0–200 ms (25), prediction 0–80 ms (20), independent rotation-vector axis gains 0–200%, overall angular dead zone and limit. Shortest-arc quaternion prediction, bounded extrapolation, normalized smoothing and reset on recenter. Sensor age and pose HTTP round-trip diagnostics are local to headset, not motion-to-photon latency. Axis labels follow existing orientation quaternion convention and require physical verification. One outstanding pose request at a time; actual rate depends on browser/network. No absolute drift correction or 6DoF. Existing native stale-pose identity fallback unchanged. HTTPS and initial sensor permission remain necessary. Tests: v27 math/settings, native JS syntax, v26 source checks, v25 permission tests passed. Windows build and physical runtime not tested.

</details>

<a id="release-v26"></a>
<details>
<summary>v26</summary>

# v26
H264 frame encoding runs in a separate worker, using the latest available stereo pair rather than a queued backlog. A mutex serializes encoder lifecycle and frame operations. HTTP signaling and JPEG fallback remain synchronous. Settings poll every 350 ms, remote state every 500 ms. Armed visible headset requests a screen wake lock and retries every two seconds; secure context and browser support required. Existing reconnect logic retained. Manual pairing remains. No native build or device test performed.

</details>

<a id="release-v25"></a>
<details>
<summary>v25</summary>

# v25 device permissions and shared presets
Controller uses PhoneVR-token.txt; headset uses PhoneVR-headset-token.txt (both in Data/SKSE/Plugins). Open /?token=VALUE on each device; the server selects the role, not the URL role parameter. Keep tokens private. Delete headset token file while Skyrim is stopped to rotate it. No automatic pairing or WebSocket yet. Use trusted LAN and existing HTTPS proxy. Controller can save/load/delete shared named presets, with 32 entries and 24,000 hex characters total; concurrent edits are last-writer-wins. No controller video preview. Native compilation and physical devices not tested. HTTP polling retained. Legacy equipment endpoint denied for both roles.

</details>

<a id="release-v24"></a>
<details>
<summary>v24</summary>

# V24 remote headset operation
Remote stop no longer explicitly exits fullscreen. Headset activation hides the setup bar; leaving fullscreen reveals it. Enable motion sensors locally before activation if needed. Controller can center lens regions using reported headset dimensions, nudge positions and sizes by 1 or 10 pixels, and request tracking recenter. Recenter requests are transient counters, not persistent settings. HTTP polling and shared token remain. Browser fullscreen, stream-start races and native compilation remain unverified. No game controls added.

</details>

<a id="release-v23"></a>
<details>
<summary>v23</summary>

# v23 remote controller
Open the v22 role URLs. On headset tap Enable headset and separately Enable tracking if desired. Controller buttons publish current settings and request idle (0), video (1), or calibration (2). The headset polls once per second and reports viewport, local activation, stream and tracking state. Status expires after four seconds. Desired mode is reset on plugin restart. Remote stop uses the existing local stop path, which exits fullscreen; restarting remotely may not restore fullscreen on browsers requiring a gesture. Controller-side viewport-based calibration buttons are disabled to prevent applying the wrong screen dimensions; enter headset coordinates manually using reported viewport. Both devices still share one token; role authorization, multi-headset support and WebSocket transport are not implemented. Start failures retry periodically. Native camera apply and resolution restart remain separate. No in-game controls added. Windows compilation and physical browser behavior unverified.

</details>

<a id="release-v22"></a>
<details>
<summary>v22</summary>

# v22 multi-device foundation
Open the existing token URL with `&role=controller` on the control phone and `&role=headset` on the headset. Publish settings from the controller, then start the headset and grant tracking/fullscreen permissions there. Changes to perception and lens placement propagate by 750 ms HTTP polling. Native camera changes still require Apply Profile; native resolution changes require restart. The active profile is persisted in Data/SKSE/Plugins/PhoneVR-shared.hex. Named profiles remain browser-local. Both roles share the existing token; roles are UI conventions, not security boundaries. Only one streaming receiver is supported. Equipment UI is retired; native legacy endpoint remains. Remote calibration, stream start/stop, separate role credentials and WebSocket transport are not implemented. Windows build and physical device testing are pending.

</details>

<a id="release-v21"></a>
<details>
<summary>v21</summary>

# V21
Opt-in equipment perception: in the phone perception panel enable equipment switching, equip a hand item, copy its displayed hexadecimal Form ID, choose a preset and Bind. Left hand wins when both are bound. Unequipping retains the last preset. Bindings are local to the browser and depend on the current load order. Existing weapons, shields and other hand objects can be used; no new ESP or Papyrus assets are supplied. This switches phone perception, not native eye camera geometry. Main-thread equipment sampling is independent of actor sampling. Native API compilation is unverified.

Diagnostics now report HTTP request RTT and mean decoder time; neither is glass-to-glass latency. Optical flow maps both vector endpoints through the radial correction; arrows crossing the mapping boundary are omitted. GPU exposure measurement remains unchanged. HTTPS and CrossOver validation still require physical devices.

</details>

<a id="release-v20"></a>
<details>
<summary>v20</summary>

# V20
Independent weights for combined actor signals; dominant signal wins. Approximate inverse radial mapping for projected actor markers and optical-flow origins (arrow directions remain unwarped). Strict profile validation before named/imported profile application, recovery snapshot, and WebRTC jitter diagnostics. Optional LAN HTTPS launcher: install Caddy, run `python3 PhoneVR/start_https.py 192.168.1.2` with actual Mac LAN IP, trust Caddy root CA on phone, use port 8443 and original token. No automatic certificate trust. Native equipment, full GPU exposure measurement, and end-to-end latency measurement remain open. No Windows or physical-device validation.

</details>

<a id="release-v19"></a>
<details>
<summary>v19</summary>

# v19: image motion
Optional phone-side block matching on a 64-pixel-wide luminance image per eye, sampled at most every 80 ms. Direction, normalized image velocity and approximate acceleration arrows; independent of actor metadata. Rejects ambiguous, low-texture and out-of-search matches. Off by default; disabled for nonzero lens distortion. Uses raw decoded imagery, not the transformed output. No extra Skyrim render passes. Camera motion is included; acceleration is a local correspondence estimate, not physical acceleration. Browser execution and native build remain unverified. In-game equipment remains open.

</details>

<a id="release-v18"></a>
<details>
<summary>v18</summary>

# v18
GPU delayed output uses a 64 MiB history allocation budget (excluding existing GPU buffers), up to 64 samples, independent per-eye selection. Startup uses oldest available sample; delay is approximate and resolution-dependent. Browser GPU execution unverified.

Optional Mac supervisor: close Skyrim, then run `python3 PhoneVR/supervise_mac.py --plugins '/path/to/Data/SKSE/Plugins' --prefs '/path/to/SkyrimPrefs.ini' --launch /path/to/foreground-launcher arg1`. The command must remain alive until Skyrim actually exits and return zero on normal exit; detached CrossOver launch commands are not supported. Save before requesting restart in the phone UI. Supervisor applies dimensions after exit, preserving other INI settings, then launches again. A stale arm file after forced termination must be removed manually after confirming no supervisor is running. No arbitrary phone-supplied commands. Native compilation and actual CrossOver lifecycle unverified.

Remaining: directional optical flow, velocity/acceleration, in-game items, full diagnostics and profile recovery, GPU exposure measurement, physical HTTPS and browser validation.

</details>

<a id="release-v17"></a>
<details>
<summary>v17</summary>

# v17 continuation

WebGL independent eye refresh rates now retain the previous eye region via a framebuffer blit when its configured interval has not elapsed. The other eye can update normally. Delay still uses the CPU fallback. Motion history compares consecutive uploaded source frames, not necessarily consecutive displayed eye frames. GPU execution has not been validated.

Optional HTTPS: install Caddy on the Mac, edit PhoneVR/https.Caddyfile to use the actual LAN hostname or IP, then run `caddy run --config https.Caddyfile --adapter caddyfile` from PhoneVR. Install and explicitly trust the Caddy local CA on the phone (only your own CA). Open the HTTPS address with the existing token query. Keep this on a trusted LAN; do not expose port 8766 to the internet. This is a reverse proxy, not integrated TLS; WebRTC connectivity still requires reachable ICE candidates. No automatic certificate installation is performed.

Open: GPU delay, directional motion/velocity/acceleration, automatic restart and post-shutdown persistence, in-game items, remaining diagnostics and profile work. Windows and physical browser validation remain open.

</details>

<a id="release-v16"></a>
<details>
<summary>v16</summary>

# V16 continuation
GPU temporal persistence uses ping-pong RGBA8 framebuffer textures; alpha stores the motion signal. Exposure uses a 32x16 CPU luminance meter and GPU gain, not a fully GPU reduction. Corrected radial tile sampling to center source tiles within each eye. Delay and independent update rate still use CPU fallback. Browser GPU smoke test timed out; native build and physical phone testing remain open. No automatic restart, HTTPS integration, in-game items or directional optical flow added in this release.

</details>

<a id="release-v15"></a>
<details>
<summary>v15</summary>

# V15 changes
Named local device profiles (32 maximum), recovery on named profile load, centered lens calibration with independent sizes, four new experimental presets, prediction duration and motion/approach mix controls, viewport/decoder diagnostics.

Not implemented: GPU temporal effects, directional image motion, automatic relaunch, in-game items, integrated HTTPS, improved lens distortion. Native compilation and phone testing remain required.

</details>

## Historical roadmap

<details>
<summary>Show archived documentation</summary>

# Roadmap v72–v120

Implementation and validation are separate. Blocked tasks remain tracked.

| Version | Features | Status |
|---|---|---|
| 72 | Controller UI consolidation, Context-sensitive controls, Additional animal presets, Obsolete equipment integration | Implemented; runtime unverified |
| 73 | Calibration sharing, Configuration acknowledgments, Failure explanations, Connection diagnostics | Partial; native acknowledgment open |
| 74 | JPEG presentation diagnostics, Thermal and battery indicators | Partial; thermal API unavailable |
| 75 | Chromatic aberration correction, Per-eye brightness and color, Overscan | Partial; native overscan open, GPU runtime unverified |
| 76 | Automatic optical calibration, Automatic resolution selection, CrossOver restart automation | Partial; layout estimate and resolution comparison tested; physical calibration and restart unverified |
| 77 | Automatic FPS adaptation, Controller preview, Multiple controller coordination | Partial; pacing and preview implemented, shared revision conflicts retained; runtime unverified |
| 78 | Continuous metadata matching, Metadata congestion recovery, Headset recovery | Partial; policy checks passed, runtime and late matching open |
| 79 | Compensated acceleration, GPU adaptive exposure | Partial; residual flow and GPU meter implemented; runtime unverified |
| 80 | Hardware H.264 encoding, Hardware capability detection | Partial; enumeration only; encoder backend open |
| 81 | Automatic hardware fallback | Partial; software recovery only |
| 82 | Apple VideoToolbox integration | Partial — standalone probe |
| 83 | GPU BGRA-to-YUV conversion, Reduced GPU readback | Partial (planar input only) |
| 84 | Zero-copy encoding, GPU depth processing | Partial: staging reuse; GPU sampling and zero-copy open |
| 85 | GPU motion estimation, Full GPU perception pipeline, GPU optical correction | Partial: radial warp; motion and full pipeline open |
| 86 | Creature-specific perception, Gait recognition | Partial: race colors and velocity patterns; animation gait open |
| 87 | Awareness perception, Intent perception, Trap perception | Partial: facing and hostile action proxies; traps open |
| 88 | Light direction perception, Light intensity perception, Material perception | Partial: source bearing and proximity proxies; emission, intensity and materials open |
| 89 | Sound visualization, Simulated echolocation, Simulated scent perception | Partial: movement and proximity proxies, depth bands |
| 90 | Thermal persistence, Weather perception, Time-of-day perception | Partial: simulated actor heat; weather/time open |
| 91 | Environmental context switching, Combined environmental signals | Partial — combined references and threat weighting; automatic switching open |
| 92 | Detailed timing breakdown, Network latency estimation, Dropped-frame diagnostics | Partial: interval receiver metrics; end-to-end timing open |
| 93 | Adaptive buffering, Resource monitoring, Automated benchmarks | Partial: receiver buffer hint; resource monitoring and benchmarks open |
| 94 | WebSocket control channel, Local device discovery | Partial: optional Bonjour advertisement; WebSocket open |
| 95 | Reliable native depth capture, Frame-synchronized depth, Physical distance perception | Partial: revision-safe depth cache; synchronization and physical distance open |
| 96 | Full-screen depth fog, Full-screen distance acuity, Full-screen depth coloring | Partial |
| 97 | Full-screen depth contours, Full-screen foreground emphasis, Full-screen surface perception | Partial |
| 98 | Actor occlusion filtering, Projectile occlusion filtering, Occlusion-aware motion perception | Partial |
| 99 | Depth-based silhouettes, Physical surface normals, Spatial mapping | Partial (distance bands only) |
| 100 | Native camera motion compensation, Player movement compensation, Headset movement compensation | Partial |
| 101 | Perspective motion compensation, Depth-dependent parallax | Partial |
| 102 | Tracking drift correction, Automatic tracking-axis calibration, Continuous render-pose matching | Partial |
| 103 | End-to-end latency measurement, Stereo consistency validation | Partial |
| 104 | True rotational reprojection, Asymmetric eye reprojection | Partial |
| 105 | Asynchronous timewarp, Independent headset refresh | Partial |
| 106 | Frame interpolation, Stereo synchronization | Partial |
| 107 | Depth-aware reprojection, Positional reprojection | Partial |
| 108 | 6DoF tracking, Asymmetric optical projection | Partial |
| 109 | Desktop refresh-rate independence, Native frame pacing | Partial |
| 110 | Demand-driven rendering, Black desktop optimization | Partial |
| 111 | Visible lens-region rendering, Selective postprocessing, Per-eye visibility culling | Partial |
| 112 | Native material extraction, Native illumination extraction | Partial |
| 113 | True offscreen rendering, Headless rendering, Virtual display integration | Partial (experimental sparse presentation only) |
| 114 | Live render-target resizing, Dynamic depth-buffer resizing, Custom swapchain management | Partial |
| 115 | Independent native eye resolutions, Foveated rendering, Variable-rate shading | Open |
| 116 | Simultaneous stereo rendering, Single-pass stereo, Independent simulation/rendering | Open |
| 117 | Custom deferred rendering, Object-ID buffers | Open |
| 118 | Physical thermal rendering, Spectral rendering, Multi-view rendering | Open |
| 119 | Compatibility, regression, benchmarks, resource and security audits | Open |
| 120 | Physical testing, recovery, packaging and stable release | Open |

### v73 status
Calibration sharing, failure explanations and connection diagnostics implemented; configuration acknowledgments partial (native application verification still open, follow-up v74).

### Foundation reset (v115)

See [v115 release notes](#release-v115). Existing roadmap milestones remain historical; v115 starts the completion-driven foundation work.

### v116 foundation increment
See [v116 release notes](#release-v116) for resource lifetime changes and validation limitations.

### v117 foundation increment
See [v117 release notes](#release-v117) for runtime diagnostics and outstanding capability work.

### v118 foundation increment
See [v118 release notes](#release-v118). Foundation remains partially validated.

### v119 encoder architecture
Software encoder backend extracted; hardware activation and fallback selection remain pending. See [v119 release notes](#release-v119).

</details>

## Former README release guide

<details>
<summary>Show archived documentation</summary>

See NATIVE-PHONEVR.md for the v8 experimental desktop-independent timing option.

V9: see NATIVE-PHONEVR.md for new phone perception and diagnostics controls.

## v11
See NATIVE-PHONEVR.md for experimental GPU, tracking and restart helper details.

## v12
Experimental game-aware actor radar: living actors, speed, approach, acceleration, combat state and combined signals. Uses bounded main-thread samples and authenticated metadata polling; see NATIVE-PHONEVR.md for limitations. No extra Skyrim render pass.

## v13
Experimental per-eye projected actor markers, distance encoding and velocity predictions; see NATIVE-PHONEVR.md for limitations.

### v14
See NATIVE-PHONEVR.md for performance maintenance and limitations.

See [[v18 release notes](#release-v18)](#release-v18) for GPU delay and optional foreground restart supervisor.

See [[v19 release notes](#release-v19)](#release-v19) for experimental image motion controls.

See [V20 notes](#release-v20) for new controls and limitations.

## V21
See [V21 notes](#release-v21) for equipment bindings, diagnostics and limitations.

## v22
See [[v22 release notes](#release-v22)](#release-v22) for two-phone setup and limitations.

## v23
See [[v23 release notes](#release-v23)](#release-v23) for remote controller setup and limitations.

V24: see [V24 notes](#release-v24) for remote calibration and headset operation.

See [[v25 release notes](#release-v25)](#release-v25) for separate device credentials and shared presets.

See [v26 notes](#release-v26) for worker and wake-lock changes.

## v27
See [[v27 release notes](#release-v27)](#release-v27) for controller-shared head tracking tuning and limitations.

See [V28 notes](#release-v28) for hostility, blended signals and exterior sampling.

See [v29 release notes](#release-v29) for resource perception and new visual presets.

## v30
See [V30 notes](#release-v30) for attack and encounter perception.

See [V31 spatial perception](#release-v31).

See [V32 notes](#release-v32) for casting and depth diagnostics.
# v33 experimental depth readback
Opt in by creating an empty Data/SKSE/Plugins/PhoneVR-depth.enable before launching Skyrim. During streaming, attempts a staging copy at most once per second for matching single-sample, single-subresource depth textures. Nonblocking map on subsequent captures; sparse raw normalized depth statistics in controller diagnostics. Unsupported formats or failed copies may yield no data. Not linear distance, not synchronized to video, not an occlusion implementation. Full texture copy has overhead; disabled by default. Windows/CrossOver runtime unverified.

See [V34 depth diagnostics](#release-v34).

See [V35 notes](#release-v35) for higher precision eye-tagged depth diagnostics.

- [V36 depth visualization](#release-v36)

See [v37 notes](#release-v37).

See [V38 notes](#release-v38).

See [V39 notes](#release-v39).

See [V40 notes](#release-v40) for geometric depth diagnostics.

See [V41 notes](#release-v41).

See [V42 notes](#release-v42).

See [v43 notes](#release-v43).

## v44
See [[v44 release notes](#release-v44)](#release-v44).

- [v45 presentation optimization](#release-v45)

- [v46 timing diagnostics](#release-v46)

See [v47 pose metadata notes](#release-v47).

See [v48 notes](#release-v48).

## v49
See [v49 release notes](#release-v49) for sampled exact RTP matching.

See [v50 release notes](#release-v50) for experimental roll correction.

See [v51 notes](#release-v51).

## v51
See [V51 notes](#release-v51).

See [v52 stability notes](#release-v52).

## v53
See [[v53 release notes](#release-v53)](#release-v53).

See [v54 notes](#release-v54).

See [v54 notes](#release-v54).

- [v55 lifecycle hardening](#release-v55)

See [v56 notes](#release-v56).

See [v57 configuration safeguards](#release-v57).

See [v59 streaming notes](#release-v59).

See [v60 notes](#release-v60) for recovery and diagnostics.

- [v61 native light perception](#release-v61)

- [v62 projectile perception](#release-v62)

See [v63 behavioral perception](#release-v63).

See [v64 release notes](#release-v64) for experimental headset depth.

## v65
Depth inset fog, acuity and foreground emphasis with shared strength and cutoff controls. Raw nonlinear depth only; not frame synchronized.

## v66
See [[v66 release notes](#release-v66)](#release-v66) for headset spatial geometry modes.

See [[v67 release notes](#release-v67)](#release-v67) for depth layers and occlusion cues.

- v68: optional radial expansion motion suppression; see [v68 release notes](#release-v68).

See [v69 tracking notes](#release-v69).

- [v70 experimental screen correction](#release-v70)

- [v71 presentation diagnostics](#release-v71)

## v72 tracking
[Roadmap](#historical-roadmap) · [Backlog](BACKLOG.json) · [Changelog](CHANGELOG.md) · [Validation](VALIDATION.md)

See [v73 notes](#release-v73).

# v74
JPEG responses carry X-PhoneVR-Pair generation:sequence. Browser counts unique successfully painted pairs and repeat responses per measurement window. Battery API is optional; unsupported temperature is explicitly unavailable. Native configuration acknowledgment remains partial. No native build or physical testing performed. Targeted v74 logic/source checks and JS syntax passed.

## v75
Optional per-eye optical RGB gain, chromatic correction and digital margins. WebGL2 required for nonneutral optical adjustments.

[v76 notes](#release-v76)

v77: Live WebRTC sender pacing cap (10–60 FPS), optional raw stereo JPEG preview at 1 Hz without extending stream lifetime, and controller edits limited to shared settings fields. Existing exact revision conflict protection retained. No controller ownership lease or independent controller identities. Encoder internal rate control remains configured at startup; runtime unverified. Tests: test_v77, test_v76, test_native_ui passed.


v81: OpenH264 reinitialization after three encode errors, maximum two per session; preserves bitrate/FPS and requests keyframe. Normal skips excluded. Hardware backend and hardware fallback remain open. Portable recovery policy and UI syntax passed; native compilation and runtime unverified.

## v82
Standalone macOS VideoToolbox hardware-only H.264 synthetic frame probe. Run python3 PhoneVR/probe_videotoolbox.py on macOS with Xcode command line tools. No Skyrim frame transport or WebRTC integration. Swift build/runtime unverified; Python syntax and non-macOS rejection checked. OpenH264 unchanged.

## v86 — Creature and locomotion perception
Race form ID color signatures, velocity-based locomotion and direction-change modes. Unknown race and invalid velocity samples suppressed. Colors may collide and change with load order; no semantic species or animation gait classification. Windows build and physical runtime unverified.

v87: facing-player and hostile action proxies integrated into world perception. Facing uses actor yaw and relative horizontal position; hostile intent uses attack, casting, combat and tracked approach. No line-of-sight, AI detection, target verification or trap detection. Portable C++ and JS tests and native UI syntax passed; Windows/CrossOver runtime unverified.

v88: Added light source bearing (player-relative hue) and proximity (distance-only inverse-square-like weight) modes using existing native light references. Both use radar/projected overlays and existing controller settings. No actual emission direction, intensity, shadows or material extraction. Passed ci/test_v88.py, ci/test_v61.py and ci/test_native_ui.py; native runtime unverified.


## v89

v89 adds movement-based sound proxy and actor-distance scent proxy in World perception, and static normalized depth bands in Live depth. No audio event hooks, acoustic propagation, scent history or raycasting. Existing depth capture opt-in required. Targeted v89, v88 and native UI syntax tests passed; Windows and CrossOver unverified.

v90: Optional persistent actor exertion heat, fast warming and slow cooling, bounded 64 actor cache, reset on missing samples or mode exit. Simulated heat only; no physical temperatures, spatial trails, weather or game time. Targeted v90, v89 and UI syntax tests passed; native runtime unverified.


v91: Combined environment and adaptive threat context modes request actor, light and projectile references together. Fixed threat-priority weights, no automatic weather/time switching. Targeted Node and UI syntax checks passed; native runtime unverified.


v92: interval WebRTC receiver bitrate, decode FPS, decoder drops, packet loss, decode and buffer timing; reject reset counters and old peers; serialize diagnostic polling. Physical end-to-end latency and native drop attribution remain open.


v93: Optional WebRTC receiver jitterBufferTarget hint (0–80 ms), adjusted every four seconds with +20/-5 ms bounds. Congestion proxy, not measured packet loss. Manual mode restores null target. Unsupported receivers retain browser defaults. Fixed stale peer diagnostic ownership. Tests v93, v92 and native UI syntax passed. Physical browser support, Windows build, CrossOver, resource monitoring and benchmarks remain unverified/open.

Optional local discovery: see [v94 notes](#release-v94).


v95: Depth configuration revisions reject obsolete pending GPU readbacks, reset probe timers and diagnostics, and reject samples older than three seconds. Portable revision tests, variable depth grid tests and native UI syntax passed. Windows build, actual scene depth source, frame synchronization and physical distance remain unverified.


## v96
v96 adds experimental fullscreen fog, depth color and tiled distance acuity using raw depth. Fullscreen effects skip radial distortion, digital margins and enabled reprojection; local cache age limited to 500 ms, not capture age. No exact frame matching or physical distance. Acuity uses 16x16 tiles per eye and is not benchmarked.
Targeted signal, UI syntax and v95 depth revision checks passed.


v97: Added fullscreen contour, foreground darkening and relative slope overlays. Invalid samples and invalid gradient neighbors are transparent. Foreground cutoff uses normalized raw depth, not physical distance. Existing optical/reprojection restrictions and freshness limits retained. Targeted v97, v96 and native UI tests passed; Windows and physical runtime unverified.


## v98

v98: Optional projected marker depth filtering, conservative neighborhood comparison, server depth age header, predicted endpoint checks, invalid blend color fix. Depth is not frame synchronized; age excludes transport time; unknown depth preserves markers. No full trail clipping or image-motion occlusion. Windows/CrossOver unverified.
Targeted tests: v98, v97 and native UI passed.


v99: Experimental fullscreen logarithmic distance bands using capture projection planes; invalid samples transparent. Fullscreen freshness includes server sample age. No persistent mapping, physical normals or silhouettes. Windows and headset runtime unverified.
Targeted tests: v99, v97 and native UI passed.

## v100
Experimental matched-frame headset roll compensation uses exact RTP metadata, bounded pose changes and image consensus. Existing image-only compensation is fallback. Native camera and player translation compensation remain open. No Windows or physical headset validation. Existing rotation checkbox enables the experiment; no new setting. Metadata may arrive too late for flow sampling.
Targeted v100, native UI syntax and v79 checks passed.

## v101
Experimental first-order pinhole rotational flow using matched headset poses, assumed 90-degree vertical FOV, and 70% image agreement with spatial coverage. Enabled by existing rotation and expansion controls. Falls back to roll or image-only compensation. Depth-dependent parallax remains open; physical axes, FOV, timing and performance unverified.
Targeted v101, v100 and native UI syntax tests passed.

v102: Sensor discontinuity recovery preserves the last relative orientation across gaps over 250 ms or implausible angular jumps, resetting velocity and smoothing history. This does not correct slow drift and may discard legitimate rapid movement. Automatic axis calibration and continuous render-pose matching remain open.

See [v103 frame timing diagnostics](#release-v103).

## v104

Experimental opt-in WebGL2 inverse rotational ray warp, separate eye poses, assumed symmetric 90-degree vertical FOV. Requires neutral optics, full eye regions, no world/flow/depth overlays. Rejects rotations above 0.08 rad; black outside source; no correction on failure. Axis mapping, shader execution, calibrated asymmetric projection, performance and physical runtime unverified. No asynchronous refresh.

Tests passed: ci/test_v104.py, ci/test_native_ui.py, ci/test_v50.py.


## v105

Experimental browser animation-frame rotational refresh from immutable presentation. Requires perspective and roll reprojection enabled, exact media-time match, sensor and frame age <=150 ms, and existing neutral-optics restrictions. Restores original on rejection. No hardware vsync guarantee; GPU runtime and Windows/CrossOver unverified. Per-refresh canvas copies and GPU uploads may be expensive.

Passed: test_v105.py, test_v104.py, test_native_ui.py.

## v106

v106 records GPU copy submission times per eye, rejects captures older than 100 ms, clears pending eye freshness on device changes, and exposes pairSkewMs and rejectedPairs in status, live diagnostics and export. Rejection count is process lifetime. No motion interpolation or physical synchronization guarantee. Windows and headset runtime unverified.

Passed: ci/test_v106.py, ci/test_native_ui.py, ci/test_v105.py.

## v107

v107 adds a standalone C++ reference forward positional warp with calibrated pinhole intrinsics, linear/reversed depth, nearest-depth collision resolution and explicit holes. Not wired to live capture or headset; frame-matched depth and measured translation remain required. No hole filling or combined rotation. Windows and headset unverified.

Portable reference test: ci/test_v107.py.


## v108
v108 adds validated near-plane asymmetric frustum to pixel-intrinsics conversion for the CPU positional warp reference. Tests cover unequal horizontal and vertical bounds, invalid inputs and asymmetric image mapping. No live projection integration or 6DoF tracking. Windows and headset unverified.
Passed: ci/test_v108.py, ci/test_v107.py, ci/test_native_ui.py.


v109: Reset native pacing when disabled; avoid mutating engine present interval; bound four GPU query polling loops to 100 ms each. Timeout allows execution to proceed without confirmed GPU completion; runtime safety requires testing. Present remains tied to swap chain. No true desktop independence. Tests: test_v109.py, test_v108.py, test_native_ui.py passed. Windows and CrossOver unverified.


v110: Release idle GPU staging resources, stop encoder once per observed idle transition, and suppress black desktop when the last stereo pair is older than 500 ms. No engine draw suppression or headless rendering. Windows/CrossOver runtime unverified.


v111: Conservative per-eye headset overlay culling for projected markers, light circles and flow arrows. Trails retain existing clipping. Full-eye processing and native geometry unchanged. Padding is heuristic (24/48/80+ pixels); edge labels may differ. Tests: v111, native UI, v110 passed. Windows and headset runtime unverified.

## v112
v112 adds an opt-in controller resource inventory. During an active matching stream, a five-second request window samples each eye at most once per second before Present. OM render targets, depth and PS/VS/CS SRV slots are enumerated; 2D texture and view formats, dimensions, samples, mips, array size and bind flags are exported. No pixel readback, material identification, shader interception or illumination extraction. COM references are scoped. Other shader stages and earlier passes are not inspected. Windows compilation and runtime are unverified.

# v113 — Experimental sparse desktop presentation
Opt in by creating Data/SKSE/Plugins/PhoneVR-sparse-present.enable and setting bPhoneVRIndependent=1 in SkyrimPrefs.ini [Display], then restart. Requires active stream, black desktop, fresh stereo pair, successful staging copy submission, windowed legacy blt swap chain. Skips the two explicit hook Present calls when eligible, flushes GPU commands, and permits a normal Present at least every 250 ms while eligible. Defaults off. Flip-model and fullscreen chains are excluded. Other engine Present calls are unaffected. This is not offscreen or headless rendering; the window and swap chain remain required. No measured speedup or Windows/CrossOver runtime validation. Remove marker and restart to disable. Portable exhaustive policy test (512 combinations), v109/v110 regression and native UI syntax passed.

## v114
v114: Invalidate stereo pairs, pending color/depth readbacks, metadata and resource inventory when observed swapchain dimensions, format or sample count change. This prevents reuse of stale published data after an observed transition. No engine ResizeBuffers call or live resolution control is implemented. Windows/CrossOver runtime unverified.
Source transition checks, v113 and v110 regression passed.

</details>

