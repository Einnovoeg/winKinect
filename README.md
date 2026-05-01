# winKinect

`winKinect` is a Windows 11 graphical Kinect control center for Kinect v1 and Kinect v2 sensors. It opens directly into a GUI and does not expose a console or application command interface.

## What It Does

- Discovers Kinect v1 and Kinect v2 runtimes and connected sensors.
- Shows live RGB, infrared, and depth previews in a native Win32/OpenGL ImGui interface.
- Saves still images as PPM/PGM files.
- Exports scan bundles containing `color.ppm`, `infrared.pgm`, `depth_mm.pgm`, and `scan.ply`.
- Records RGB video to H.264/MP4 through Windows Media Foundation.
- Provides hardware controls where the active Kinect backend supports them.
- Includes GUI buttons to extract and launch the embedded official Kinect v1/v2 runtime installers.
- Includes an OBS Virtual Camera detection/publishing placeholder for future Windows camera routing.

## Portable Application Model

Release builds are a single Windows GUI executable. The executable embeds the app icon, Kinect v2 DLL fallback, and official Kinect v1/v2 runtime installer packages found in the local SDK resource cache.

Kinect USB drivers still must be installed into Windows because hardware drivers cannot be loaded from an app-local folder. Use the **System Integration** workspace in the GUI to launch the embedded Kinect runtime/driver installers when a machine does not already have the Microsoft runtime installed.

## Build

```bash
cmake -S . -B build -G Ninja -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_C_COMPILER=/path/to/x86_64-w64-mingw32-gcc \
  -DCMAKE_CXX_COMPILER=/path/to/x86_64-w64-mingw32-g++ \
  -DCMAKE_RC_COMPILER=/path/to/x86_64-w64-mingw32-windres
cmake --build build
```

The source build expects local Microsoft Kinect redistributable files under `resources/bin/`. That folder is intentionally ignored so full SDK drops and proprietary redistributables are not accidentally uploaded as normal source files.

## Run

Open `winKinect.exe`. The application launches directly into the control center window.

## Current Limitations

- Real Kinect hardware validation still needs to be completed on Windows 11 with Kinect v1 and Kinect v2 devices.
- Kinect v2 color/depth/infrared streaming is implemented through dynamically loaded SDK interfaces, but skeleton/body tracking is not implemented.
- Kinect v1 color/depth streaming is implemented through dynamically loaded Runtime 1.8 functions; v1 infrared and LED control are not complete.
- OBS Virtual Camera publishing is currently detection/control plumbing, not a full virtual camera frame sink.
- Direct Kinect microphone capture is represented in the GUI but still needs backend implementation.

## Help Wanted

If you use this repository and find an issue, please open a fix or document the failure mode. The highest-value areas are real hardware testing, Kinect v1/v2 edge-case fixes, full virtual camera publishing, microphone capture, and better point-cloud registration.

## Licensing

First-party source code is released under the MIT License. Microsoft Kinect redistributables, Dear ImGui, MinGW runtime components, OBS-related integrations, and any SDK materials remain governed by their own licenses. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and [DEPENDENCIES.md](DEPENDENCIES.md).

## Support

If this project is useful, you can support it at [buymeacoffee.com/einnovoeg](https://buymeacoffee.com/einnovoeg).
