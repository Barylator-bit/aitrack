<p align="center"> <img src="Images/banner.png" alt="AITracker 2.0 — webcam head tracking for OpenTrack"> </p> <p align="center"> Head tracking with an ordinary webcam — no markers, no extra hardware.<br> An actively maintained fork of <a href="https://github.com/AIRLegend/aitrack">AIRLegend/aitrack</a> (v0.7.1). </p>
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
