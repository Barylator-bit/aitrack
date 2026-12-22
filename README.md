<p align="center">
  <img src="Images/banner.png" alt="AITracker 2.0 — webcam head tracking for OpenTrack">
</p>


---

## What it is

AITracker 2.0 detects your face in the webcam image, finds its key points (eyes, nose, face outline) with neural networks, and computes the position and rotation of your head. The result is sent to **[OpenTrack](https://github.com/opentrack/opentrack)**, which passes it on to games and simulators (DCS, MSFS, Elite Dangerous, ETS2 and many more).

The original project has not been updated for years. This fork fixes bugs, adds diagnostics and refreshes the look.

## What's new in AITracker 2 (compared to the original AITrack 0.7.1)

**Tracking**
- **One Euro filter** instead of a simple moving average for "Landmark stabilization" — suppresses jitter more when your head is still, while adding less lag to fast movements.
- The pose solver (solvePnP) starts from the previous pose instead of fixed values — fewer jumps.
- **Fixed face calibration** ("Calibrate Face"): in the original it did not measure the user's face, and the result was not kept after a restart.
- Fixed selection of the face closest to the centre of the frame (when several people are in view).
- Safeguards against crashes when the face is at the edge of the frame or the camera returns an empty frame.
- **Only checked poses go to OpenTrack**: solvePnP must succeed, the values must be sensible and the face points must fit the 3D model. A rejected frame does not affect the next one; in the preview its face points turn **orange** (pink = sent).
- Nothing is computed or sent when the camera delivers no new frame. After 3 seconds without images tracking stops with a message, and *Start* works again.
- *Calibrate Face* averages several frames with a correctly detected face (at least 3) and keeps the previous calibration otherwise.
- Changing the camera, resolution or FOV takes effect immediately — the pose solver is rebuilt (previously it kept the old camera geometry until a restart).

**Interface**
- **Dark theme** (including a dark title bar on Windows 10/11).
- **Minimize to tray**: minimizing hides AITracker in the system tray. Click the icon to restore it; right-click for *Show*, *Start/Stop tracking* and *Quit*.
- **Preview colors** in *Configuration* — pick the colors of the face box and of the face points (sent / rejected pose). Defaults: blue box, green points, orange for rejected poses.
- **"Restore defaults"** button in *Configuration* — resets all settings, including the face calibration (asks for confirmation first).
- **"Camera settings (Windows)"** button — quick access to brightness, contrast and camera reset.
- Automatic update checks removed.

**Under the hood**
- Clear message when a model file is missing; *Start* and calibration are blocked until another model is chosen.
- `prefs.ini`: out-of-range values are replaced with defaults, and the ONNX thread settings are actually read.
- The ONNX model session is freed when the model changes (it used to stay in memory).
- More robust UDP sender (Winsock error handling, sender correctly recreated after an IP/port change). The OpenTrack packet format is unchanged.
- Ships its own, correct `onnxruntime.dll` (previously the program could silently pick up the system copy bundled with Windows).
- Smaller package (unused Qt graphics libraries removed).
- Diagnostics: a once-per-second summary of timings, pose checks and frame rate (see *Diagnostics*).
- The default preview target is 15 frames per second; tracking and sending to OpenTrack still run on every camera frame.
- Automated builds with GitHub Actions (on the current Node 24 runtime).
- Leftover CMake-generated project files and unused images removed from the repository.

## Requirements

- Windows 10 or 11, 64-bit
- A webcam (built-in or USB)
- [OpenTrack](https://github.com/opentrack/opentrack/releases)
- [Microsoft Visual C++ Redistributable (x64)](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist) — already installed on most gaming PCs

## Download

Published versions (if any) are under **[Releases](../../releases)**. Every build is also available under **[Actions](../../actions)** → latest successful "Build AITracker (Windows)" run → **Artifacts**:

| Artifact | Contents | When to download |
|---|---|---|
| `AITracker-v2.NNN-setup` | Windows installer (`AITracker-v2.NNN-setup.exe`) | easiest install / update |
| `AITracker-v2.NNN-windows-x64` | portable program (exe, libraries, models) | no installation, run from any folder |
| `AITracker-v2.NNN-tylko-exe` | `AITracker.exe` only (< 1 MB) | updates — replace the exe in your existing folder |

**Installer:** run `AITracker-v2.NNN-setup.exe`. It installs for the current user into `%LOCALAPPDATA%\Programs\AITracker` (no administrator rights needed), adds a Start menu entry (and optionally a desktop shortcut) and an uninstaller in *Settings → Apps*. If the Microsoft Visual C++ 2015–2022 runtime is missing, the installer adds it (Windows asks for permission). Installing a newer version over an older one keeps your settings and face calibration; uninstalling removes them.

**Portable:** extract the ZIP to any folder and run `AITracker.exe`. Requires the Microsoft Visual C++ 2015–2022 x64 runtime (already present on most PCs).

The files are not code-signed, so Windows may show *Windows protected your PC* — click *More info* → *Run anyway*.

Upgrading from a build older than v2.101? The program file is now called `AITracker.exe` (previously `AITrack.exe`) — delete the old `AITrack.exe` and update any shortcuts. Settings (`prefs.ini`) and your OpenTrack profile stay as they are.

### Version numbers

Every successful build of the `master` branch gets the next version number — **v2.101, v2.102, v2.103, …** — shown in the window title and in the artifact names, and marked with a matching git tag. Test builds of other branches carry the upcoming number plus the branch name (e.g. `v2.105-etap2`) and do not use up a number.

## Quick start with OpenTrack

1. In **OpenTrack**, set **Input: UDP over network** (port **4242**) and press **Start**.
2. In **AITracker**, open **Configuration**:
   - choose your camera, resolution (e.g. 640×480) and FPS,
   - enter your distance from the camera in metres (*Distance*) and the camera's field of view (*Camera FOV*),
   - pick a model (*Fast* is a good starting point),
   - click **Apply**.
3. Sit straight, look at the camera and click **Calibrate Face**.
4. Click **Start tracking**.
5. Response curves and smoothing are set in OpenTrack.

**Ctrl+T shortcut** — with *Start/Stop Tracking shortcut* enabled, it starts and stops tracking even while AITracker is in the background (e.g. during a game).

## Tips

- **Smoothness depends mostly on the camera.** AITracker processes a frame in about 15 ms, but many built-in laptop webcams deliver only around 10 frames per second, especially in poor light. Good lighting on your face or an external 30–60 FPS webcam helps more than any program setting.
- **Image too dark or looks odd?** Click *Camera settings (Windows)* and reset the camera settings there.
- Keep your whole head in the frame — a cropped top of the head can break tracking.
- **Camera stalls:** if a working camera stops delivering frames for 3 seconds, AITracker reopens it and keeps trying for up to a minute before stopping. *Stop tracking* works during that time.
- **Reporting a problem:** `log.txt` is the current session, `log.1.txt` to `log.5.txt` are the previous ones (1 = most recent).

## Camera and lighting tests

With tracking stopped, open **Configuration → Camera benchmark**. **Compare lighting** uses the chosen exposure and compares Off, Adaptive gamma (default) and Low light (gamma plus luminance CLAHE). Keep your face in view. Each trial warms up for 2 seconds and measures for about 4 seconds. No frames are saved or sent. **Compare modes** checks backend combinations without changing exposure. Camera indices may differ across backends. Manual exposure may persist in Windows.

The test runs camera reads and tracking sequentially. Results include valid poses per second, face counts and p95 processing time on accepted frames. At least 90% of frames must yield valid poses for a recommendation. Within 0.5 valid poses/s prefer lower latency. Confirm with OK and Apply. See camera-test.txt. For an optional 30 FPS preview use Performance → Preview FPS. Live tracking is paced by the newest camera frame. In log.txt, queue p95 measures the wait from capture completion until processing starts. UDP p95 also includes correction, tracking and the send attempt. Neither includes sensor or game latency.

## Performance settings

Open **Configuration → Performance…**, select a preset and confirm with **OK → Apply**.
Existing configurations retain full detection every frame until you opt in to ROI tracking.

| Preset | Landmark model | CPU threads | Detect every | Preview target |
| --- | --- | ---: | ---: | ---: |
| Eco | Very-Fast | 1 | 8 frames | 5 FPS |
| Gaming | Fast | 2 | 5 frames | 15 FPS |
| Quality | Medium | 4 | 2 frames | 30 FPS |

Between full detections the crop follows the centroid of the last valid facial landmarks.
The detector runs again on the same frame if the pose fails, and on the next frame after large movement.
It prefers the closest face to the last crop when multiple faces are visible. This is spatial continuity, not identity recognition.
For rapid turns or unreliable results set **Detect every N frames** to 1. Calibration always uses full detection.

**Auto benchmark** runs a separate process without camera access. It warms up each model and tests 24 synthetic crops per combination with 1, 2 and 4 threads. It prefers Fast with the fewest threads meeting a half-frame budget (then Very-Fast, then other models). If none fits it picks the lowest measured p95. Hover over the suggestion for timings. Only model and worker count change. To print results directly, run `AITracker.exe --benchmark 60` from the program directory. This measures landmark inference and image preparation, excluding camera capture, face detector, pose solving and game load.

## Diagnostics

Run AITracker from a command prompt and save its output to a file:

```
AITracker.exe > timings.txt
```

Once per second AITracker writes a summary of the last second:

```
[Stats] 30.0 FPS | AI 7.30 ms | UDP p95 8.20 ms | rejected 0 | face 30/30, pose ok 30 | reproj avg 0.0130 max 0.0180 | preview 15.0 fps | missed 0 | replaced 0
```

- FPS counts processed frames. AI is mean tracking time including pose validation.
- UDP p95 measures the 95th percentile from completed camera read to the send attempt for valid poses. A value of -1 indicates no samples. It excludes sensor exposure and OpenTrack/game processing.
- Rejected counts failed pose checks among detected faces. Reproj is normalized reprojection error.
- Preview counts frames prepared for display. It drops to zero when minimized or hidden.
- Missed counts unsuccessful reads. Replaced counts unread frames superseded by newer ones in the one-frame mailbox.

Compare the same camera, lighting, FPS and game scene with detection intervals 1 and 5. Check the title bar and log.txt. Test rapid turns, covering the camera, tray restore and several Stop/Start cycles. Compare p95, accepted poses per second and game frame time.

For a line per frame (as in earlier versions), set `AITRACK_DEBUG_FRAMES=1` before starting:

```
set AITRACK_DEBUG_FRAMES=1
AITracker.exe > timings.txt
```

The `[Camera]` lines at the start show how the camera was opened (backend, resolution, pixel format, FPS).

For experiments, a different camera access method can be chosen with the `AITRACK_CAM` environment variable (`dshow` — default, `mjpg`, `msmf`, `msmf_mjpg`):

```
set AITRACK_CAM=msmf
AITracker.exe > timings.txt
```

## Building from source

The project is built automatically by GitHub Actions (`.github/workflows/build-aitrack.yml`): **Actions** → **Build AITracker (Windows)** → **Run workflow**.

Locally: Visual Studio 2022 (MSVC v143) and Qt 5.15.2 (msvc2019_64). Qt Visual Studio Tools are not needed — the project uses the `QtMsBuild` folder from this repository.

1. `git clone --recursive` (spdlog is a submodule).
2. In PowerShell: `.\scripts\get-dependencies.ps1` — downloads OpenCV 4.6.0, libusb 1.0.23 and ONNX Runtime 1.20.1 into `Dependencies\` and verifies each file's SHA256 checksum (needs 7-Zip).
3. For manual packaging install Python 3.11 with `pip install onnx==1.17.0 numpy==1.26.4`. After copying models to the output folder, run `python scripts/prepare-model.py models/lm_fast_exp1.onnx dist/AITracker/models/lm_fast_exp1.onnx` (adjust the output path). This specializes the legacy Very-Fast model to one frame per call. Leave the source model unchanged. Both Windows workflows do this automatically.
4. Build `Camera.sln` in *Release x64* with `/p:QtInstall=<path to Qt 5.15.2 msvc2019_64>`.
5. Check the result without a camera: `AITracker.exe --self-test` loads every model, runs it on test images and checks the 48-byte OpenTrack packet (exit code 0 = OK). GitHub Actions runs this after every build.

### Releases

**Actions** → **Release AITracker (draft)** → *Run workflow* with a version (e.g. `v2.103`) prepares a **draft** release with the ZIP of that build and its SHA256 checksum. Nothing is public until the draft is published on GitHub. Pushing a tag `release-v2.NNN` does the same.

## Known limitations

- **Alpha** version — tested in MSFS 2024 flights; the pose-rejection threshold is still being tuned.
- Manual brightness/exposure control from inside AITracker has been disabled (camera drivers remembered bad values); use the Windows camera settings instead.
- Windows only.

## Credits and license

AITracker 2.0 is based on the original AITrack by **[AIRLegend](https://github.com/AIRLegend/aitrack)** and contributors. The neural network models come from the original project.

Licensed under the **MIT** license — see [LICENSE](LICENSE). Third-party licenses are in the [LICENSES](LICENSES) folder.
