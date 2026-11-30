![](Images/Logo.png)

<p align="center"> - The open head tracker - </p>

[![Build status](https://ci.appveyor.com/api/projects/status/18wa4pqqsge9m0x3?svg=true)](https://ci.appveyor.com/project/AIRLegend/aitrack)


What it is

AITrack detects your face in the webcam image, finds its key points (eyes, nose, face outline) with neural networks, and computes the position and rotation of your head. The result is sent to OpenTrack, which passes it on to games and simulators (DCS, MSFS, Elite Dangerous, ETS2 and many more).

The original project has not been updated for years. This fork fixes bugs, adds diagnostics and refreshes the look.

What's new in v1.0-alpha (compared to 0.7.1)

Tracking

One Euro filter instead of a simple moving average for "Landmark stabilization" — suppresses jitter more when your head is still, while adding less lag to fast movements.
The pose solver (solvePnP) starts from the previous pose instead of fixed values — fewer jumps.
Fixed face calibration ("Calibrate Face"): in the original it did not measure the user's face, and the result was not kept after a restart.
Fixed selection of the face closest to the centre of the frame (when several people are in view).
Safeguards against crashes when the face is at the edge of the frame or the camera returns an empty frame.

Interface

Dark theme (including a dark title bar on Windows 10/11).
"Camera settings (Windows)" button — quick access to brightness, contrast and camera reset.
Automatic update checks removed.

Under the hood

Ships its own, correct onnxruntime.dll (previously the program could silently pick up the system copy bundled with Windows).
Smaller package (unused Qt graphics libraries removed).
Per-frame timing split into camera wait and computation (see Diagnostics).
Automated builds with GitHub Actions.
Requirements
Windows 10 or 11, 64-bit
A webcam (built-in or USB)
OpenTrack
Microsoft Visual C++ Redistributable (x64) — already installed on most gaming PCs
Download

Ready-to-run packages are under Actions → latest successful "Build AITrack (Windows)" run → Artifacts:

Artifact	Contents	When to download
AITrack-windows-x64	full program (exe, libraries, models)	first install
AITrack-tylko-exe	AITrack.exe only (< 1 MB)	updates — replace the exe in your existing folder

Extract to any folder and run AITrack.exe. No installation needed.

Quick start with OpenTrack
In OpenTrack, set Input: UDP over network (port 4242) and press Start.
In AITrack, open Configuration:
choose your camera, resolution (e.g. 640×480) and FPS,
enter your distance from the camera in metres (Distance) and the camera's field of view (Camera FOV),
pick a model (Fast is a good starting point),
click Apply.
Sit straight, look at the camera and click Calibrate Face.
Click Start tracking.
Response curves and smoothing are set in OpenTrack.

Ctrl+T shortcut — with Start/Stop Tracking shortcut enabled, it starts and stops tracking even while AITrack is in the background (e.g. during a game).

Tips
Smoothness depends mostly on the camera. AITrack processes a frame in about 15 ms, but many built-in laptop webcams deliver only around 10 frames per second, especially in poor light. Good lighting on your face or an external 30–60 FPS webcam helps more than any program setting.
Image too dark or looks odd? Click Camera settings (Windows) and reset the camera settings there.
Keep your whole head in the frame — a cropped top of the head can break tracking.
Thank you!

## Acknowledgements

- [inspirit](https://github.com/inspirit), for the PS3 C++ camera library which I used during development.
- [emilianavt](https://github.com/emilianavt/), for porting the original Pytorch pretrained landmark model to ONNX format.
