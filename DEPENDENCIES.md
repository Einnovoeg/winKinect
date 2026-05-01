# Dependencies

## Runtime

- Windows 11.
- Kinect v1 or Kinect v2 hardware with external power.
- Kinect v2 requires a stable USB 3 connection.
- Microsoft Kinect runtime/driver installation for the attached device generation.

Release executables embed the official Kinect runtime installer packages so users can install the required drivers from inside the GUI. Driver installation still modifies Windows and may require administrator approval.

## Build

- CMake 3.20 or newer.
- A Windows-targeting C++17 toolchain.
- MinGW-w64 is the tested build path.
- Windows resource compiler support, such as `windres`.
- OpenGL, Shell API, Setup API, COM, Common Controls, and Windows Media Foundation import libraries from the Windows toolchain.

## Local Resource Cache

`resources/bin/` is a local build cache and is ignored by git. The current portable build uses:

- `resources/bin/Kinect20.dll`
- `resources/bin/Kinect/v1.8/Redist/KinectRuntime-v1.8-Setup.exe`
- `resources/bin/Kinect/v2.0_1409/Redist/KinectRuntime-v2.0_1409-Setup.exe`
- `resources/bin/Kinect/v2.0_1409/Redist/MSKinectLangPack_enUS.msi`

Do not commit full SDK folders, sample projects, cache files, or local build output to the source repository.

## Bundled Source

- Dear ImGui is included in `third_party/imgui` and used for the GUI.
- First-party code dynamically loads Kinect SDK functions at runtime; it does not require Microsoft Kinect import libraries at link time.

## App Assets

Regenerate app icons with:

```bash
python3 resources/generate_app_icon.py
```
