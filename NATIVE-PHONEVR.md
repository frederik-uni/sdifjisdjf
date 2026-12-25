# Native PhoneVR v3 (experimental)

Create `Data/SKSE/Plugins/PhoneVR.enable` and start SKSE. Open the token URL from the AEVRSSE log on your phone, replacing `<computer-IP>` with the Mac LAN IP. Port 8766. Trusted LAN only: HTTP and bearer token are unencrypted. No port forwarding. No Python or Chrome sender is required for native streaming.

Use Info / verify to see a 10-pixel grid and exact one-pixel borders, edit physical pixel coordinates, and save calibration locally. Tap the canvas to exit. Set SkyrimPrefs.ini [Display] iSize W and iSize H to the requested equal per-eye dimensions before launching, in windowed mode. Disable ReShade for this experiment. Start Stream. The phone polls for compressed JPEG stereo pairs; audio is never captured. Black desktop presentation starts only after a pair is available. If requests stop, capture expires after three seconds. Remove the enable file and restart to disable.

Changes: reusable three-slot staging textures, nonblocking D3D11 Map, stale session generation rejection, JPEG encoding on the HTTP worker, client-side calibration preview and persistence. The existing upstream engine synchronization still blocks; this is not an end-to-end asynchronous renderer. JPEG polling is not WebRTC or interframe video. Both eyes still share one engine render size. The plugin refuses mismatched sizes instead of downscaling. Engine target allocation, live resizing, unequal eye sizes, offscreen rendering and selective shader passes are NOT implemented. The existing upstream runtime hooks remain unverified. Windows compilation and CrossOver testing are required. The legacy Python fallback is retained.

## v3 changes
The native UI exports a schema-2 rectangular resolution plan and reports observed game buffer dimensions. Transfer the JSON to the Mac, close Skyrim, run `python3 PhoneVR/apply_resolution.py phonevr-resolution.json --list` to locate preferences (or use `--prefs`), then run `python3 PhoneVR/apply_resolution.py phonevr-resolution.json --prefs /path/to/SkyrimPrefs.ini --apply`. Restart Skyrim. Both eyes still use the same dimensions. JPEG quality and desktop black/mirror are configurable. Repeated requests for the same stereo pair reuse compressed bytes. No live engine resizing, independent eye targets, H.264, WebRTC or shader bypass is claimed. Existing engine GPU waits remain unchanged because their ordering requirements are unverified.

## v4 experimental WebRTC / H.264
Select WebRTC H.264 (default) on the embedded phone page. The plugin offers a single video-only H.264 track over LAN ICE/DTLS/SRTP using libdatachannel. OpenH264 encodes the existing BGRA stereo pair after I420 conversion on the HTTP worker, capped at 30 encoded frames/s and targeting 4 Mbit/s. Eye height must be even. No audio, STUN/TURN, or external sender. Uncheck WebRTC to use the existing JPEG fallback. The token-protected HTTP signaling is not encrypted; use only a trusted LAN. One client at a time. No adaptive bitrate, hardware encoding, or live engine resizing. The Windows build and actual browser interoperability remain unverified. If connection fails, stop and use JPEG mode. Phone calibration and Skyrim resolution requirements remain unchanged.

## v5: phone-controlled native resolution

Enter a common even per-eye width and height (64–2048), verify lens positions, and select **Apply resolution to Skyrim**. The authenticated POST updates the active Windows Documents SkyrimPrefs.ini, creates a timestamped backup, and selects ordinary windowed mode. Save your game and quit normally, then relaunch via SKSE. The token changes on restart; open the new log URL. Check actual GPU resolution before streaming. If Skyrim overwrites preferences on exit, use the existing downloaded resolution plan and `PhoneVR/apply_resolution.py --apply` after closing the game. If multiple editions or a mod manager use different preferences, create `Data/SKSE/Plugins/PhoneVR-prefs-path.txt` containing the absolute Windows path to the active SkyrimPrefs.ini (one UTF-8 line). No forced termination or automatic restart. Windows build and CrossOver runtime are unverified.

## v6 controls (experimental)

Enter left/right lens dimensions and calculate a common even render size. The smaller region is center-cropped on the phone. Apply preferences, save in Skyrim, then request window close (WM_CLOSE) or quit manually. Relaunch SKSE manually. The close request is not a forced kill or a guarantee of saving. Preferences may still be overwritten on exit; use the offline utility if necessary.

The native token persists in Data/SKSE/Plugins/PhoneVR-token.txt; delete it while Skyrim is closed to rotate it. Keep it private, use only a trusted LAN. Reconnect is opt-in and works while the phone page remains open at the same host address. Video bitrate/FPS are encoder targets, not measured output. Diagnostics show produced stereo pairs, not decoded FPS or measured bandwidth. Effects checkboxes disable selected Skyrim INI settings on restart; unchecked boxes leave existing settings unchanged. The camera editor validates and replaces AEVRSSE.ini with a backup. Optical correction is an approximate tiled radial remap, not calibrated species optics; presets are generic strengths. Export/import contains local UI settings, not authentication tokens. No Windows compilation or in-game verification performed.

## v7 phone perception engine
The embedded phone UI adds independent per-eye light gain, contrast, global temporal exposure adaptation, luminance frame-difference motion emphasis, threshold, stationary visibility, peripheral weighting, decaying motion signal, reduced acuity and color modes (mono, approximate dichromatic, false color, contours). Presets are illustrative, not biological models. Settings participate in existing profile import/export. Neutral settings bypass processing. Active effects use CPU canvas pixel processing on the phone at a maximum 480 pixels on the longest eye axis; this can reduce detail and performance. No additional Skyrim render passes. Motion is image-space only and responds to camera movement; no actor/depth/velocity metadata, actual thermal/UV, trajectory prediction, item bindings or full original project parity. Windows build and phone runtime not verified.

## v8: desktop-independent timing (experimental)
In the phone settings enable Desktop-independent rendering, apply resolution, save your game, quit and restart through SKSE. This writes `iVSyncPresentInterval=0` and `bPhoneVRIndependent=1` under Display in SkyrimPrefs.ini. Unchecking and applying restores interval 1. The native plugin reads the mode at startup and forces the renderer interval and both explicit Present calls to zero. A monotonic software pacer caps outer draw cycles at approximately 60/s (two eye passes per cycle); no catch-up bursts. The stream FPS remains separately configurable. Diagnostics report the requested active timing mode, not measured display synchronization. The original GPU query waits remain. CrossOver/compositor throttling, engine physics timing, and shutdown preference persistence require real testing. Keep the game window open and unminimized. This is not a guarantee of 60 stereo pairs/s or complete independence from the display driver. Disable the option and restart if unstable.

## v9 phone perception additions
Each eye has local exposure (interpolated tile luminance), glare suppression, brightness-change trails, peripheral pixelation, update-rate cap (0 = unlimited), and approximate delay (0–500 ms, bounded frame queue). Red/green/blue channel filters and six additional presets are available. These are image-space approximations, not game metadata or optical measurements. Fit screen halves estimates calibration from the browser viewport; verify physically. WebRTC diagnostics report inbound RTP byte rate, decoded frame rate and cumulative dropped frames when exposed by the browser. Controls hide motion-dependent and transport-specific inputs. CPU processing remains capped at 480 pixels per eye's longest dimension; delay is approximate and can increase discomfort. No Windows build or device runtime validation performed for this release.

## v11 experimental update
WebGL2 accelerates supported image effects at native stereo resolution. CPU fallback remains for adaptation, temporal delay, rate limiting and persistent trails; GPU local exposure is a nine-sample approximation. The existing canvas lens warp remains. GPU shader smoke test is provided but Chromium timed out in the development environment.
Head tracking is opt-in, requires trusted HTTPS on mobile (use a separately configured same-origin HTTPS reverse proxy to port 8766), and sends relative quaternions at up to 20 Hz. Recenter before use; stale pose resets after 350 ms. Camera matrix changes do not guarantee matching engine culling, and orientation axes require device/game testing. No positional tracking. Do not expose the HTTP service publicly.
Adaptive bitrate optionally adjusts the OpenH264 target every four seconds using receiver packet loss; no congestion-control guarantee. Restart helper `PhoneVR/restart_mac.py PLAN --prefs PATH --launch COMMAND ...` runs only after explicit confirmation that Skyrim is closed. Supply your own working CrossOver SKSE launch command. It reapplies dimensions after shutdown and launches the command without a shell. No automatic phone-triggered host relaunch or HTTPS provisioning. In-game item switching not implemented. Windows build and CrossOver runtime unverified.

## v12 game-aware signals (experimental)
Enable Game-aware signals before starting either transport. Off is the default. The phone polls an authenticated `/world` endpoint every 150 ms while streaming. The endpoint schedules at most one outstanding SKSE main-thread task and returns a recent cached snapshot, not an engine pointer. Samples contain up to 64 living high-process actors in the player's current cell within 4096 game units. Motion uses successive world positions and elapsed monotonic time; approach is change in player-relative distance, including player movement. Combat means the actor is in combat, not necessarily hostile to the player. Acceleration is change in scalar speed, not a vector. First samples and discontinuities suppress motion signals. Stale snapshots expire after 750 ms. The display is a player-relative radar duplicated per eye, not head-relative or pixel-aligned, and may reveal actors behind walls. Thermal is a living-actor proxy, not actual temperature. Range and strength are configurable and persisted. No extra scene render pass is added. Exact per-eye projection, frame synchronization, material/light extraction, trajectories and occlusion remain open. Native compilation and in-game validation are required.

## v13 experimental spatial markers
Select Game-aware signals, then Projected markers. The plugin exports recent non-sky per-eye view-projection matrices and actor world positions/velocities. The phone clips projected points to the eye frustum and calibrated crop. Distance can control marker size or color; optional 250 ms linear velocity predictions draw a line. Radar remains the default. Projected mode is suppressed with nonzero lens distortion. Matrix coordinate origin, render pass selection, and actual alignment must be validated in Skyrim; metadata is asynchronous and not video-frame synchronized. Markers may appear through walls. This is not depth-buffer extraction, silhouette rendering, occlusion testing, or image self-motion compensation. No new rendering pass is added.

## v14 performance maintenance

GPU event barriers now submit the event before flushing and poll only the pending result (S_FALSE); failed query creation or device errors no longer cause an invalid dereference or endless error polling. Successful pending queries still block, preserving existing engine ordering. Readback slots carry submission serials so late older frames cannot overwrite newer frames for the same eye. BGRA capture skips redundant alpha writes (JPEG and I420 ignore alpha). H.264 packet assembly reuses its vector capacity. HTTP sockets request TCP_NODELAY. These changes are not measured performance improvements; Windows compilation and CrossOver runtime are unverified. Hardware encoding, native VideoToolbox bridging, complete barrier removal and end-to-end latency measurement remain open.
# v17 continuation

WebGL independent eye refresh rates now retain the previous eye region via a framebuffer blit when its configured interval has not elapsed. The other eye can update normally. Delay still uses the CPU fallback. Motion history compares consecutive uploaded source frames, not necessarily consecutive displayed eye frames. GPU execution has not been validated.

Optional HTTPS: install Caddy on the Mac, edit PhoneVR/https.Caddyfile to use the actual LAN hostname or IP, then run `caddy run --config https.Caddyfile --adapter caddyfile` from PhoneVR. Install and explicitly trust the Caddy local CA on the phone (only your own CA). Open the HTTPS address with the existing token query. Keep this on a trusted LAN; do not expose port 8766 to the internet. This is a reverse proxy, not integrated TLS; WebRTC connectivity still requires reachable ICE candidates. No automatic certificate installation is performed.

Open: GPU delay, directional motion/velocity/acceleration, automatic restart and post-shutdown persistence, in-game items, remaining diagnostics and profile work. Windows and physical browser validation remain open.
# v18
GPU delayed output uses a 64 MiB history allocation budget (excluding existing GPU buffers), up to 64 samples, independent per-eye selection. Startup uses oldest available sample; delay is approximate and resolution-dependent. Browser GPU execution unverified.

Optional Mac supervisor: close Skyrim, then run `python3 PhoneVR/supervise_mac.py --plugins '/path/to/Data/SKSE/Plugins' --prefs '/path/to/SkyrimPrefs.ini' --launch /path/to/foreground-launcher arg1`. The command must remain alive until Skyrim actually exits and return zero on normal exit; detached CrossOver launch commands are not supported. Save before requesting restart in the phone UI. Supervisor applies dimensions after exit, preserving other INI settings, then launches again. A stale arm file after forced termination must be removed manually after confirming no supervisor is running. No arbitrary phone-supplied commands. Native compilation and actual CrossOver lifecycle unverified.

Remaining: directional optical flow, velocity/acceleration, in-game items, full diagnostics and profile recovery, GPU exposure measurement, physical HTTPS and browser validation.
# V21
Opt-in equipment perception: in the phone perception panel enable equipment switching, equip a hand item, copy its displayed hexadecimal Form ID, choose a preset and Bind. Left hand wins when both are bound. Unequipping retains the last preset. Bindings are local to the browser and depend on the current load order. Existing weapons, shields and other hand objects can be used; no new ESP or Papyrus assets are supplied. This switches phone perception, not native eye camera geometry. Main-thread equipment sampling is independent of actor sampling. Native API compilation is unverified.

Diagnostics now report HTTP request RTT and mean decoder time; neither is glass-to-glass latency. Optical flow maps both vector endpoints through the radial correction; arrows crossing the mapping boundary are omitted. GPU exposure measurement remains unchanged. HTTPS and CrossOver validation still require physical devices.
# v25 device permissions and shared presets
Controller uses PhoneVR-token.txt; headset uses PhoneVR-headset-token.txt (both in Data/SKSE/Plugins). Open /?token=VALUE on each device; the server selects the role, not the URL role parameter. Keep tokens private. Delete headset token file while Skyrim is stopped to rotate it. No automatic pairing or WebSocket yet. Use trusted LAN and existing HTTPS proxy. Controller can save/load/delete shared named presets, with 32 entries and 24,000 hex characters total; concurrent edits are last-writer-wins. No controller video preview. Native compilation and physical devices not tested. HTTP polling retained. Legacy equipment endpoint denied for both roles.

## v126
Create empty files in `Data/SKSE/Plugins` to enable optional paths, then restart Skyrim:

| File | Effect |
| --- | --- |
| `PhoneVR-depth.enable` | Depth effects, occlusion and motion compensation |
| `PhoneVR-gpu-nv12.enable` | Convert to NV12 on the GPU for H.264; falls back to BGRA |
| `PhoneVR-hardware-encoder.enable` | Try the Media Foundation encoder first |
| `PhoneVR-videotoolbox.enable` | CrossOver: encode on the Mac's hardware; needs `videotoolbox_encoder.py` running |
| `PhoneVR-zero-copy.enable` | Windows, experimental: encode GPU textures without readback; no preview while active |
| `PhoneVR-first-person.enable` | See your own body in first person; settings in `PhoneVR-first-person.ini` |
| `PhoneVR-adaptive-bitrate.enable` | Lower bitrate when encoding falls behind |

- **Controllers:** only one controller page can change settings. Press **Take control** on another page to move control there.
- **Checking settings:** **Verify native settings** compares what the game uses with what you asked for.
- **Tracking:** if head movement goes the wrong way, enable tracking and press **Calibrate tracking axes** on the headset. Yaw and roll gains were swapped before v126, so check saved values if you changed them.
- **Overscan:** set it with the camera profile and apply the profile. The game renders a wider view and the phone crops it.
- **Simulated signals:** scent, heat and echo modes are visual effects, not measurements.

Routes added: `/ws`, `/clock`, `/applied` (both roles) and `/controller-lease` (controller). Controller requests without a lease id still work while nobody holds the lease.

## v127
- **Frame interpolation:** smoother motion at the cost of one frame of latency. It is off while roll correction is on.
- **Movement correction:** turn on roll correction, perspective warp and **Also correct movement with depth**. Needs `PhoneVR-depth.enable`, neutral optics and no overlays.
- **Neck model:** moves the camera slightly as you turn your head. Works on any phone.
- **Position tracking (WebXR):** press the button on the headset. Needs HTTPS, a browser with WebXR AR support and an uncovered rear camera. Movement is limited to one metre in each direction.
- **Lens grid:** adjust distortion until the lines look straight through your lenses.
- **Measure lens from photo:** turn on Lens grid, start the headset, and photograph one lens from where your eye would be. Then choose that photo on the controller. Keep it upright, sharp and centered. It measures distortion and color fringing. Repeat to confirm; the second values should match.
- **Spotlights aimed at you / Sun direction:** game-aware signal modes. The spotlight axis is unconfirmed.
- **Inspect scene materials and lights:** saves a JSON report of engine values while a stream is running.
- **Heat image:** simulated from creature type and movement, not temperature.

`/pose` accepts optional `p0`, `p1`, `p2` (right, up, back). Send all three or none, using the same integer mapping as the rotation, in metres.

## v128
- **Controller page:** follow the box at the top of **Play**. It goes from connecting the phone to starting the stream. Older sections of this file use the previous button names; lens setup is under **Phone & lenses**, checks and reports are under **Help & tests**.
- **Guided calibration:** press **Calibrate lenses** on **Play** or **Calibrate** under **Phone & lenses**. Wear the headset, listen to the instructions and answer with the space bar.
- **First-person body:** create `PhoneVR-first-person.enable` and restart. The log says `First-person body: on`, or why it is off. It stays off if any game code differs from what it expects, or if `ImprovedCameraSE.dll` is installed.
- **Comfort defaults:** your head is hidden, the camera follows your body rather than the animated head, and killmoves, ragdolls, deaths, feeding and transformations stay in third person. Change these in `PhoneVR-first-person.ini`.
- **Source and license:** based on [Improved Camera SE NG](https://github.com/ArranzCNL/ImprovedCameraSE-NG) by ArranzCNL, inmundano and contributors, under MPL 2.0. The adapted source is in `src/firstperson`.
