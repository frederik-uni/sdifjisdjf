# Validation

## v127
- Passed: all `ci/test_*.py` including `test_gpu.py`, `ci/gpu_v127.py`, and all portable `tests/*_test.cpp` except `video_encoder_test.cpp` (not run).
- Passed: motion, interpolation and depth reprojection matched known answers in headless Chrome with software rendering.
- Passed: position data over HTTP and WebSocket against the stubbed server under ASan/UBSan.
- Correction to v126: the `test_gpu.py` failure was a product bug, not a limitation of the test machine.
- Not done: Windows compilation, WebXR on a device, GPU speed on a phone.

## v126
- Passed: all `ci/test_*.py` except `test_gpu.py`; all portable `tests/*_test.cpp` except `video_encoder_test.cpp` (needs OpenH264, not run).
- Passed: the full page loaded in headless Chrome in both roles; every depth and world mode drew without errors; reprojection moved content the right way.
- Passed: the HTTP and WebSocket code from `NativePhone.cpp`, compiled on macOS with Windows calls stubbed, ran against a test client under ASan/UBSan.
- Failed: `test_gpu.py` in headless Chrome on macOS ("WebGL draw failed"). The unmodified v125 source fails the same way there.
- Not done: any Windows compilation. D3D11, Media Foundation and Skyrim code was only read against the library headers.

## v72
- Passed: test_v72.py, test_v21.py, test_native_ui.py.
- Timed out: test_v22.py.
- Full regression, browser interaction and native runtime unverified.

## Production matrix
- [ ] Windows x64 DLL compilation
- [ ] GitHub CI packaging
- [ ] Skyrim SE
- [ ] Skyrim AE
- [ ] SKSE and Address Library
- [ ] CrossOver
- [ ] D3DMetal
- [ ] DXVK
- [ ] ReShade
- [ ] ENB
- [ ] Community Shaders
- [ ] Large modlists
- [ ] iPhone headset
- [ ] Android headset
- [ ] Two-phone operation
- [ ] Physical lens calibration
- [ ] Stereo eye orientation
- [ ] Native rendering resolution
- [ ] WebRTC streaming
- [ ] WebGL perception
- [ ] Tracking axes
- [ ] Physical reprojection
- [ ] Complete regression suite
- [ ] Memory leaks
- [ ] GPU resource leaks
- [ ] Thread safety
- [ ] Malformed requests
- [ ] Network security
- [ ] Save/load
- [ ] Cell transitions
- [ ] Shutdown and restart
- [ ] Crash recovery
- [ ] Long-duration streaming
- [ ] End-to-end performance benchmarks on Windows/Skyrim

The Ubuntu CI job runs a CPU microbenchmark for RGBA → I420 and I420 → NV12 at 720p, 1080p and 1440p. Download `conversion-benchmark.csv` from the workflow run. Timings are informational, with no pass/fail threshold; they do not measure GPU capture, encoding, or streaming latency.

The controller-only **Runtime health** action reports Skyrim process working set and private committed memory in bytes and cumulative CPU time in milliseconds. Failed Windows queries omit their metrics. These are measurements of the whole game process, not the plugin in isolation.

## v73
- Passed: test_v73.py, test_v72.py, test_native_ui.py.
- Native build, full regression and physical tests unverified.

# v74
JPEG responses carry X-PhoneVR-Pair generation:sequence. Browser counts unique successfully painted pairs and repeat responses per measurement window. Battery API is optional; unsupported temperature is explicitly unavailable. Native configuration acknowledgment remains partial. No native build or physical testing performed. Targeted v74 logic/source checks and JS syntax passed.

## v75
Passed test_v75, test_v72, test_v73, test_v74 and test_native_ui. Shader execution, native compilation and physical calibration unverified.

# v76

Controller estimates centered landscape lens regions from a fresh headset status response, with 50–100% region scale and even dimensions capped at 2048. This is geometry estimation, not measurement of physical optics. Native resolution verification compares observed swapchain dimensions to desired settings; it does not prove all renderer settings applied or that observation is fresh. Publish-and-restart uses existing opt-in Mac supervisor, synchronizes settings and stops headset desired mode first. Save game before restart. Actual CrossOver restart and Windows build unverified.

Tests passed: ci/test_v76.py, ci/test_native_ui.py, ci/test_v75.py. Full suite not run.

v77: Live WebRTC sender pacing cap (10–60 FPS), optional raw stereo JPEG preview at 1 Hz without extending stream lifetime, and controller edits limited to shared settings fields. Existing exact revision conflict protection retained. No controller ownership lease or independent controller identities. Encoder internal rate control remains configured at startup; runtime unverified. Tests: test_v77, test_v76, test_native_ui passed.

v78: continuous exact RTP cache lookup, HTTP history fallback after 350 ms metadata silence, foreground video/JPEG stall watchdog (8 s), bounded retry backoff (3–30 s). No late-frame matching or physical recovery validation. Targeted v78 and UI syntax checks passed; final v77 rerun timed out.

## v79
Passed: test_v79.py, test_v68.py, test_v72.py, test_native_ui.py. GPU shader execution, native compilation, full regression and physical testing not performed.


v80: Native UI syntax test passed; native capability probe not compiled or executed.


v81: OpenH264 reinitialization after three encode errors, maximum two per session; preserves bitrate/FPS and requests keyframe. Normal skips excluded. Hardware backend and hardware fallback remain open. Portable recovery policy and UI syntax passed; native compilation and runtime unverified.

## v82
Standalone macOS VideoToolbox hardware-only H.264 synthetic frame probe. Run python3 PhoneVR/probe_videotoolbox.py on macOS with Xcode command line tools. No Skyrim frame transport or WebRTC integration. Swift build/runtime unverified; Python syntax and non-macOS rejection checked. OpenH264 unchanged.

v83: extracted CPU I420 reference conversion and added planar encoder input. GPU shader, staging and capture integration remain open. Portable C++ color tests passed; Windows build unverified.

v84: reuse compatible depth staging textures across captures; discard on map failure or device/format/size change. Clear cached grids on configuration changes and reject pending results with mismatched grid size. Full depth readback remains; GPU sampling and zero-copy are not implemented. Variable depth grid and native UI tests passed; Windows compilation and runtime unverified.

v85: integrated WebGL2 radial lens warp for GPU-enabled headset presentation, with per-eye cropped sampling, black out-of-range pixels and existing tiled fallback. Native UI syntax passed. Shader execution, visual alignment and performance unverified. GPU motion estimation and full GPU pipeline remain open.

## v86
Passed: ci/test_v86.py, ci/test_v63.py, ci/test_native_ui.py. Native compilation, race API runtime, animation gait and physical headset verification outstanding.

v87: facing-player and hostile action proxies integrated into world perception. Facing uses actor yaw and relative horizontal position; hostile intent uses attack, casting, combat and tracked approach. No line-of-sight, AI detection, target verification or trap detection. Portable C++ and JS tests and native UI syntax passed; Windows/CrossOver runtime unverified.

v88: Added light source bearing (player-relative hue) and proximity (distance-only inverse-square-like weight) modes using existing native light references. Both use radar/projected overlays and existing controller settings. No actual emission direction, intensity, shadows or material extraction. Passed ci/test_v88.py, ci/test_v61.py and ci/test_native_ui.py; native runtime unverified.


## v89

v89 adds movement-based sound proxy and actor-distance scent proxy in World perception, and static normalized depth bands in Live depth. No audio event hooks, acoustic propagation, scent history or raycasting. Existing depth capture opt-in required. Targeted v89, v88 and native UI syntax tests passed; Windows and CrossOver unverified.

v90: Optional persistent actor exertion heat, fast warming and slow cooling, bounded 64 actor cache, reset on missing samples or mode exit. Simulated heat only; no physical temperatures, spatial trails, weather or game time. Targeted v90, v89 and UI syntax tests passed; native runtime unverified.


v91: Combined environment and adaptive threat context modes request actor, light and projectile references together. Fixed threat-priority weights, no automatic weather/time switching. Targeted Node and UI syntax checks passed; native runtime unverified.


v92: interval WebRTC receiver bitrate, decode FPS, decoder drops, packet loss, decode and buffer timing; reject reset counters and old peers; serialize diagnostic polling. Physical end-to-end latency and native drop attribution remain open. Tests: v92, native UI and v91 passed.


v93: Optional WebRTC receiver jitterBufferTarget hint (0–80 ms), adjusted every four seconds with +20/-5 ms bounds. Congestion proxy, not measured packet loss. Manual mode restores null target. Unsupported receivers retain browser defaults. Fixed stale peer diagnostic ownership. Tests v93, v92 and native UI syntax passed. Physical browser support, Windows build, CrossOver, resource monitoring and benchmarks remain unverified/open.

## v94
Passed: `python ci/test_v94.py` (registration arguments, validation and loopback TCP reachability); `python ci/test_native_ui.py`. Actual Bonjour advertisement, Mac/phone discovery, native compilation and runtime not tested.


v95: Depth configuration revisions reject obsolete pending GPU readbacks, reset probe timers and diagnostics, and reject samples older than three seconds. Portable revision tests, variable depth grid tests and native UI syntax passed. Windows build, actual scene depth source, frame synchronization and physical distance remain unverified.

The headset’s **Center depth readout (game units)** reconstructs axial depth from the center of each eye’s recent depth grid and its projection planes. It hides the reading when the planes are invalid or too few center samples are valid. It does not report meters, off-axis range, or exact video-frame depth. Like the fullscreen silhouette overlay, it is disabled when distortion, digital margins, or reprojection would prevent alignment.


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
Tests: v102, v69 and native UI syntax passed. Windows and headset unverified.

## v103

Targeted timing, v102 tracking and native UI syntax tests passed. Physical latency and stereo validation remain open.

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
Targeted inventory source/access, native UI syntax and v111 tests passed.

# v113 — Experimental sparse desktop presentation
Opt in by creating Data/SKSE/Plugins/PhoneVR-sparse-present.enable and setting bPhoneVRIndependent=1 in SkyrimPrefs.ini [Display], then restart. Requires active stream, black desktop, fresh stereo pair, successful staging copy submission, windowed legacy blt swap chain. Skips the two explicit hook Present calls when eligible, flushes GPU commands, and permits a normal Present at least every 250 ms while eligible. Defaults off. Flip-model and fullscreen chains are excluded. Other engine Present calls are unaffected. This is not offscreen or headless rendering; the window and swap chain remain required. No measured speedup or Windows/CrossOver runtime validation. Remove marker and restart to disable. Portable exhaustive policy test (512 combinations), v109/v110 regression and native UI syntax passed.

## v114
v114: Invalidate stereo pairs, pending color/depth readbacks, metadata and resource inventory when observed swapchain dimensions, format or sample count change. This prevents reuse of stale published data after an observed transition. No engine ResizeBuffers call or live resolution control is implemented. Windows/CrossOver runtime unverified.
Source transition checks, v113 and v110 regression passed.
# v115 — Foundation hardening, first increment

- Validate encoder dimensions, FPS and bitrate before replacing an existing session; reject out-of-range live bitrate updates.
- Invalidate published stereo frames and metadata on same-size D3D device replacement.
- Stop logging the controller bearer token and refuse identical controller/headset credentials. Existing token files and plaintext LAN transport remain unchanged.
- Add portable stream-limit boundary tests to CI.
- Preserve all 120 legacy backlog statuses with an explicit native-validation caveat. This is not a feature-by-feature implementation audit.

Validation: five portable C++ test executables compiled and exited successfully; v114 source checks, native UI syntax, JS syntax, geometry and four resolution tests passed. Windows DLL build, full regression suite, CrossOver, GPU device replacement and physical headset tests not run. No claim of completed v116–118 foundation milestones. Remaining work includes resource ownership audit, lifecycle diagnostics, dependency gating, and Windows build validation.
