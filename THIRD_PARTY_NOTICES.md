# Third-Party Notices

This project uses or can package third-party components. Each component remains under its own license.

## Microsoft Kinect for Windows SDK and Runtime

- Purpose: Kinect v1/v2 runtime, driver installation, and sensor access.
- Local resource cache: `resources/bin/` may contain SDK/runtime redistributables during local builds.
- Release packaging: the GUI executable can embed the official Kinect v1/v2 runtime installers and a Kinect v2 DLL fallback.
- License notes: Microsoft Kinect SDK materials are licensed by Microsoft, not by this project. The SDK EULA allows distribution of listed redistributable code subject to Microsoft’s requirements. Do not rename the project or market it in a way that implies Microsoft endorsement.
- Telemetry notice from the Kinect v2 SDK EULA: when used with a Kinect for Windows v2 Sensor, Microsoft may collect non-identifying telemetry such as operating system, processor count, graphics chipset, memory, device type, locale, and time to improve Microsoft products and services.

## Dear ImGui

- Upstream: https://github.com/ocornut/imgui
- Purpose: immediate-mode GUI.
- License: MIT License. The upstream license text is in `third_party/imgui/LICENSE.txt`.

## MinGW-w64 Runtime

- Purpose: Windows C/C++ runtime support for MinGW builds.
- Packaging: statically linked where possible. Current release builds do not import `libstdc++-6.dll`, `libgcc_s_seh-1.dll`, or `libwinpthread-1.dll`.
- License: MinGW-w64 runtime licensing terms apply to any bundled or statically linked runtime components.

## OBS Studio / OBS Virtual Camera

- Upstream: https://github.com/obsproject/obs-studio
- Purpose: optional Windows virtual camera route.
- Packaging: OBS is not bundled.

## Redistribution Checklist

- Include `LICENSE` for first-party source.
- Include this notice file.
- Keep third-party license files intact.
- Do not upload full SDK drops, local cache folders, system files, or generated build artifacts to the source repository.
