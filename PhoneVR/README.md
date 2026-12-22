# PhoneVR Coordinate

A local, single-phone Skyrim SBS streaming server and coordinate calibration tool. Requires Python 3 (standard library only), Chrome or Edge on the computer, and a phone browser on the same trusted Wi-Fi. No Cloudflare, account, npm install or SteamVR required for the server.

## Start

1. Extract the archive. Open Terminal in the `PhoneVR-Coordinate` directory.
2. Run `python3 server.py` (Windows: `py server.py`). Optional: `--port 8765`.
3. Open the **PC/Mac** URL printed in Terminal in Chrome/Edge. Keep the sender tab visible and active; minimized/background browsers may throttle canvas capture.
4. Open the printed **Phone** URL on the phone, including the fragment after `#`. Use the LAN address, not `localhost`. If a firewall prompt appears, allow access on your private network. Do not expose this port to the internet. This is HTTP, not encrypted or authenticated beyond a random session token. One sender and one phone per server session.

## Info: measure, verify, save

The home page has exactly two main options: **Info** and **Stream**. Rotate the phone to landscape first. Enter fullscreen if available; iOS Safari may require Add to Home Screen for a larger viewport. Use the same display mode while calibrating and streaming. Coordinates are canvas pixels (`innerWidth × devicePixelRatio`), not necessarily the manufacturer's native panel resolution. The grid displays the actual canvas size and repeats absolute X and Y labels throughout the screen. X increases rightward; Y increases downward. Blue labels are X; gold labels are Y. The origin is the top-left of the browser display area. The right edge is the exclusive coordinate `width`.

1. Tap **Info → Show coordinate grid**, put the phone in the headset, and note the visible edges for each eye. Tap the grid to return. You can change grid spacing to 25/50/100/200 px.
2. Enter absolute coordinates: left eye `(x1,y1)` to `(x2,y2)`; right eye `(x3,y3)` to `(x4,y4)`. Left and right eye ranges must lie in their corresponding screen halves. Use any rectangle or tap **Fit largest square in each range** to center an inscribed square.
3. Tap **Verify range**. Only the entered regions contain a grid and a bright outline; outside is black. Tap anywhere to return. Enter a signed verification margin or use −10/+10. Positive expands all edges, negative shrinks, and bounds are clipped at the eye half and display edges. Margin is preview-only. Edit actual coordinates if you want to commit a changed range.
4. Tap **Save calibration**. It persists in phone browser storage and is sent to the computer. If the browser viewport changes, Info rescales the draft and asks you to verify/save again; the stream preserves the saved aspect with letterboxing until recalibrated.

## Native Skyrim resolution

The sender displays the proposed square per-eye framebuffer (largest calibrated rectangle dimension, multiplied by render scale, rounded to even pixels and clamped 320–2048). This is a conservative square source; it may render extra pixels if the chosen regions are rectangular. Download the plan and close Skyrim. Preview with:

```
python3 apply_resolution.py ~/Downloads/phonevr-native-plan.json
```

Apply using the same command with `--apply`. The script backs up `SkyrimPrefs.ini`; use `--list` and `--prefs /path/to/SkyrimPrefs.ini` if more than one candidate exists. Restart Skyrim via SKSE. This configures smaller native render targets; it does not install a native scissor/stencil hook. CrossOver and Skyrim may override resolution settings, so verify actual capture dimensions. No change to your AEVRSSE plugin is required.

## Stream

Enable ReShade 3DToElse SBS output in Skyrim. On the computer select Half SBS if each view is horizontally squeezed into half of the source; select Full SBS for unsqueezed SBS. Default mapping is Fill (crop); Fit preserves all imagery, with extra black if aspect differs. Click **Share Skyrim window**, choose the game window, and select **Stream** on the phone. The computer draws each source eye into its calibrated rectangle and blacks out everything else before encoding. The phone adds a final black mask. Dimensions toggle shows canvas resolution, decoded stream resolution and each saved region's width/height in the corners. Hide controls and toggle dimensions off for an unobstructed view; tap the screen to restore controls.

Transport defaults to Auto (WebRTC first, HTTP JPEG fallback after five seconds without a connection). Transport button cycles Auto, HTTP, WebRTC. HTTP fallback uses latest JPEG frames only, defaults to 20 fps, and is less efficient/higher latency than WebRTC. It does not need secure-context WebRTC or additional dependencies on the phone. Neither transport provides head tracking, lens distortion, audio, or a native dual-eye game renderer. WebRTC/capture support depends on browser and local network; HTTP fallback still needs a working desktop capture. For actual VR, test with small camera angles and stop if discomfort occurs.

## Verification

`node test_geometry.js`, `python3 test_server.py`, `python3 test_resolution.py` passed in the development environment. `node --check app.js` and Python syntax validation passed. `test_browser.py` provides a synthetic browser integration test (requires Playwright and Chromium); it could not run here because local browser navigation was blocked by the environment. No physical phone, Skyrim or CrossOver end-to-end testing has been performed.
