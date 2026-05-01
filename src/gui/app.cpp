#include "gui_app.h"

#include "backend.h"
#include "imgui.h"
#include "backends/imgui_impl_opengl2.h"
#include "backends/imgui_impl_win32.h"
#include "portable_runtime.h"
#include "virtual_camera.h"

#include <windows.h>
#include <GL/gl.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

constexpr int kDefaultWindowWidth = 1280;
constexpr int kDefaultWindowHeight = 860;
constexpr int kSidebarWidth = 392;
constexpr UINT_PTR kFrameTimerId = 1;

enum class Workspace {
    Control = 0,
    Capture,
    Hardware,
    System,
};

enum class StreamView {
    RGB = 0,
    Infrared,
    Depth,
};

struct Theme {
    const char* name;
    ImVec4 background_top;
    ImVec4 background_bottom;
    ImVec4 panel;
    ImVec4 panel_hover;
    ImVec4 accent;
    ImVec4 accent_soft;
    ImVec4 text;
    ImVec4 muted;
};

const Theme kThemes[] = {
    {"Midnight", ImVec4(0.03f, 0.08f, 0.12f, 1.0f), ImVec4(0.01f, 0.02f, 0.05f, 1.0f),
     ImVec4(0.08f, 0.13f, 0.18f, 0.92f), ImVec4(0.11f, 0.18f, 0.24f, 0.96f),
     ImVec4(0.12f, 0.79f, 0.93f, 1.0f), ImVec4(0.12f, 0.79f, 0.93f, 0.22f),
     ImVec4(0.94f, 0.98f, 1.00f, 1.0f), ImVec4(0.70f, 0.79f, 0.84f, 1.0f)},
    {"Obsidian", ImVec4(0.05f, 0.05f, 0.05f, 1.0f), ImVec4(0.00f, 0.00f, 0.00f, 1.0f),
     ImVec4(0.10f, 0.10f, 0.10f, 0.94f), ImVec4(0.18f, 0.18f, 0.18f, 0.96f),
     ImVec4(1.00f, 0.56f, 0.20f, 1.0f), ImVec4(1.00f, 0.56f, 0.20f, 0.22f),
     ImVec4(0.96f, 0.95f, 0.92f, 1.0f), ImVec4(0.72f, 0.70f, 0.66f, 1.0f)},
    {"Steel", ImVec4(0.11f, 0.15f, 0.18f, 1.0f), ImVec4(0.04f, 0.07f, 0.09f, 1.0f),
     ImVec4(0.16f, 0.20f, 0.24f, 0.94f), ImVec4(0.22f, 0.28f, 0.32f, 0.96f),
     ImVec4(0.50f, 0.82f, 0.58f, 1.0f), ImVec4(0.50f, 0.82f, 0.58f, 0.20f),
     ImVec4(0.94f, 0.98f, 0.96f, 1.0f), ImVec4(0.70f, 0.78f, 0.76f, 1.0f)},
};

struct DeviceRow {
    int backend_index = -1;
    DeviceInfo info;
};

struct TextureState {
    GLuint id = 0;
    int width = 0;
    int height = 0;
};

struct AppState {
    HWND hwnd = nullptr;
    bool running = true;
    bool connected = false;
    bool streaming = false;
    bool recording = false;
    bool publish_virtual_camera = false;
    bool mirror = false;
    bool auto_exposure = true;
    bool auto_white_balance = true;
    bool near_mode = false;
    bool audio_enabled = false;
    int tilt = 0;
    int led = 0;
    int manual_exposure_us = 33000;
    int ir_brightness = 12;
    int selected_theme = 0;
    int selected_device = 0;
    Workspace workspace = Workspace::Control;
    StreamView stream = StreamView::RGB;
    std::vector<std::unique_ptr<KinectBackend>> backends;
    std::vector<DeviceRow> devices;
    std::vector<std::string> backend_statuses;
    std::unique_ptr<KinectDevice> device;
    std::unique_ptr<VirtualCamera> virtual_camera;
    TextureState rgb_texture;
    TextureState ir_texture;
    TextureState depth_texture;
    FrameData last_frame;
    std::vector<std::uint8_t> ir_preview;
    std::vector<std::uint8_t> depth_preview;
    bool have_frame = false;
    int frames_received = 0;
    int frames_recorded = 0;
    std::string status = "Ready. Refresh devices to begin.";
    std::string log;
    std::string last_capture_path;
    std::string last_video_path;
};

AppState g_app;

ImU32 ColorU32(const ImVec4& color) {
    return ImGui::ColorConvertFloat4ToU32(color);
}

const Theme& CurrentTheme() {
    return kThemes[std::clamp(g_app.selected_theme, 0, static_cast<int>(std::size(kThemes)) - 1)];
}

void Tooltip(const char* text) {
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", text);
    }
}

void Log(const std::string& message) {
    g_app.status = message;
    g_app.log += message + "\n";
    std::cout << "[winKinect] " << message << "\n";
}

std::string GenerationLabel(KinectGeneration generation) {
    return generation == KinectGeneration::kV1 ? "Kinect v1" : "Kinect v2";
}

std::string Timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local_time{};
    localtime_s(&local_time, &time);
    std::ostringstream out;
    out << std::put_time(&local_time, "%Y%m%d-%H%M%S");
    return out.str();
}

std::filesystem::path CaptureRoot() {
    char user_profile[MAX_PATH] = {};
    if (GetEnvironmentVariableA("USERPROFILE", user_profile, MAX_PATH) > 0) {
        return std::filesystem::path(user_profile) / "Pictures" / "winKinect";
    }
    return std::filesystem::current_path() / "captures";
}

std::filesystem::path EnsureCaptureRoot() {
    std::filesystem::path root = CaptureRoot();
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    return root;
}

void ApplyTheme() {
    const Theme& theme = CurrentTheme();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.ChildRounding = 18.0f;
    style.FrameRounding = 10.0f;
    style.PopupRounding = 10.0f;
    style.GrabRounding = 10.0f;
    style.ScrollbarRounding = 12.0f;
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.WindowPadding = ImVec2(16, 16);
    style.FramePadding = ImVec2(12, 8);
    style.ItemSpacing = ImVec2(10, 10);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = theme.text;
    colors[ImGuiCol_TextDisabled] = theme.muted;
    colors[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_ChildBg] = theme.panel;
    colors[ImGuiCol_PopupBg] = theme.panel_hover;
    colors[ImGuiCol_Border] = ImVec4(1, 1, 1, 0.10f);
    colors[ImGuiCol_FrameBg] = ImVec4(theme.panel_hover.x, theme.panel_hover.y, theme.panel_hover.z, 0.72f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(theme.accent.x, theme.accent.y, theme.accent.z, 0.24f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(theme.accent.x, theme.accent.y, theme.accent.z, 0.34f);
    colors[ImGuiCol_TitleBg] = theme.panel;
    colors[ImGuiCol_TitleBgActive] = theme.panel_hover;
    colors[ImGuiCol_CheckMark] = theme.accent;
    colors[ImGuiCol_SliderGrab] = theme.accent;
    colors[ImGuiCol_SliderGrabActive] = theme.accent;
    colors[ImGuiCol_Button] = ImVec4(theme.accent.x, theme.accent.y, theme.accent.z, 0.22f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(theme.accent.x, theme.accent.y, theme.accent.z, 0.34f);
    colors[ImGuiCol_ButtonActive] = ImVec4(theme.accent.x, theme.accent.y, theme.accent.z, 0.48f);
    colors[ImGuiCol_Header] = ImVec4(theme.accent.x, theme.accent.y, theme.accent.z, 0.22f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(theme.accent.x, theme.accent.y, theme.accent.z, 0.32f);
    colors[ImGuiCol_HeaderActive] = ImVec4(theme.accent.x, theme.accent.y, theme.accent.z, 0.42f);
    colors[ImGuiCol_Tab] = theme.panel;
    colors[ImGuiCol_TabHovered] = theme.panel_hover;
    colors[ImGuiCol_TabActive] = theme.accent_soft;
}

void DrawBackground(const ImVec2& size) {
    const Theme& theme = CurrentTheme();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    draw->AddRectFilledMultiColor(
        ImVec2(0, 0),
        size,
        ColorU32(theme.background_top),
        ColorU32(theme.background_top),
        ColorU32(theme.background_bottom),
        ColorU32(theme.background_bottom));
    draw->AddCircleFilled(ImVec2(size.x * 0.78f, -120), 280, ColorU32(theme.accent_soft), 96);
    draw->AddCircleFilled(ImVec2(-80, size.y * 0.92f), 240, IM_COL32(255, 255, 255, 12), 96);
}

void DeleteTexture(TextureState& texture) {
    if (texture.id != 0) {
        glDeleteTextures(1, &texture.id);
        texture.id = 0;
    }
    texture.width = 0;
    texture.height = 0;
}

void UpdateTexture(TextureState& texture, int width, int height, const std::vector<std::uint8_t>& rgb) {
    if (width <= 0 || height <= 0 || rgb.empty()) {
        return;
    }
    if (texture.id == 0) {
        glGenTextures(1, &texture.id);
        glBindTexture(GL_TEXTURE_2D, texture.id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    } else {
        glBindTexture(GL_TEXTURE_2D, texture.id);
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    texture.width = width;
    texture.height = height;
}

void RefreshPreviewTextures(const FrameData& frame) {
    if (!frame.rgb.empty()) {
        UpdateTexture(g_app.rgb_texture, frame.rgb_width, frame.rgb_height, frame.rgb);
    }

    if (!frame.ir.empty()) {
        g_app.ir_preview.resize(frame.ir.size() * 3);
        for (std::size_t i = 0; i < frame.ir.size(); ++i) {
            const std::uint8_t value = frame.ir[i];
            g_app.ir_preview[i * 3 + 0] = value;
            g_app.ir_preview[i * 3 + 1] = value;
            g_app.ir_preview[i * 3 + 2] = value;
        }
        UpdateTexture(g_app.ir_texture, frame.ir_width, frame.ir_height, g_app.ir_preview);
    }

    if (!frame.depth.empty()) {
        g_app.depth_preview.resize(frame.depth.size() * 3);
        for (std::size_t i = 0; i < frame.depth.size(); ++i) {
            const std::uint16_t depth = frame.depth[i];
            const std::uint8_t value = depth == 0 ? 0 : static_cast<std::uint8_t>(std::min<int>(255, depth / 16));
            g_app.depth_preview[i * 3 + 0] = value;
            g_app.depth_preview[i * 3 + 1] = static_cast<std::uint8_t>(std::min<int>(255, value + 20));
            g_app.depth_preview[i * 3 + 2] = static_cast<std::uint8_t>(255 - value / 2);
        }
        UpdateTexture(g_app.depth_texture, frame.depth_width, frame.depth_height, g_app.depth_preview);
    }
}

void RefreshDevices() {
    g_app.backends.clear();
    g_app.backends.push_back(CreateKinectV1Backend());
    g_app.backends.push_back(CreateKinectV2Backend());
    g_app.backend_statuses.clear();
    g_app.devices.clear();

    for (int i = 0; i < static_cast<int>(g_app.backends.size()); ++i) {
        KinectBackend& backend = *g_app.backends[i];
        const ProbeResult probe = backend.probe();
        g_app.backend_statuses.push_back(std::string(backend.name()) + ": " + probe.detail);

        const std::vector<DeviceInfo> devices = backend.listDevices();
        for (const DeviceInfo& device : devices) {
            g_app.devices.push_back({i, device});
        }
    }

    if (g_app.devices.empty()) {
        g_app.selected_device = 0;
        Log("No Kinect sensors detected. Install the Kinect runtime and connect powered hardware.");
    } else {
        g_app.selected_device = std::clamp(g_app.selected_device, 0, static_cast<int>(g_app.devices.size()) - 1);
        Log("Detected " + std::to_string(g_app.devices.size()) + " Kinect device entry.");
    }
}

void DisconnectDevice() {
    if (g_app.recording && g_app.device) {
        g_app.device->stopVideoRecording();
    }
    g_app.recording = false;
    g_app.streaming = false;
    g_app.connected = false;
    g_app.have_frame = false;
    g_app.frames_received = 0;
    g_app.frames_recorded = 0;
    g_app.device.reset();
    DeleteTexture(g_app.rgb_texture);
    DeleteTexture(g_app.ir_texture);
    DeleteTexture(g_app.depth_texture);
    Log("Device disconnected.");
}

void ConnectSelectedDevice() {
    if (g_app.devices.empty()) {
        Log("No device selected. Refresh devices first.");
        return;
    }

    const DeviceRow& row = g_app.devices[std::clamp(g_app.selected_device, 0, static_cast<int>(g_app.devices.size()) - 1)];
    if (row.backend_index < 0 || row.backend_index >= static_cast<int>(g_app.backends.size())) {
        Log("Selected device references an invalid backend.");
        return;
    }

    if (g_app.connected) {
        DisconnectDevice();
    }

    g_app.device = g_app.backends[row.backend_index]->openDevice(row.info.id);
    if (!g_app.device) {
        Log("Failed to open " + row.info.name + ". Check power, USB, and Kinect runtime installation.");
        return;
    }

    g_app.connected = true;
    g_app.streaming = false;
    g_app.have_frame = false;
    g_app.frames_received = 0;
    g_app.frames_recorded = 0;
    g_app.device->setMirror(g_app.mirror);
    Log("Connected to " + row.info.name + " (" + row.info.serial + ").");
}

void PollDevice() {
    if (!g_app.connected || !g_app.streaming || !g_app.device) {
        return;
    }

    g_app.device->update();
    FrameData frame;
    if (!g_app.device->getFrame(frame)) {
        return;
    }

    g_app.last_frame = frame;
    g_app.have_frame = true;
    ++g_app.frames_received;
    RefreshPreviewTextures(g_app.last_frame);

    if (g_app.recording && g_app.device->appendVideoFrame(g_app.last_frame)) {
        ++g_app.frames_recorded;
    }

    if (g_app.publish_virtual_camera && g_app.virtual_camera && !g_app.last_frame.rgb.empty()) {
        g_app.virtual_camera->publishFrame(
            g_app.last_frame.rgb,
            g_app.last_frame.rgb_width,
            g_app.last_frame.rgb_height);
    }
}

void StartStopStreaming() {
    if (!g_app.connected || !g_app.device) {
        Log("Connect a Kinect device before starting a stream.");
        return;
    }
    g_app.streaming = !g_app.streaming;
    Log(g_app.streaming ? "Streaming started." : "Streaming stopped.");
}

void CaptureStill() {
    if (!g_app.device || !g_app.have_frame) {
        Log("No frame available to capture.");
        return;
    }

    const std::filesystem::path root = EnsureCaptureRoot();
    std::string filename;
    switch (g_app.stream) {
        case StreamView::RGB:
            filename = "rgb-" + Timestamp() + ".ppm";
            break;
        case StreamView::Infrared:
            filename = "infrared-" + Timestamp() + ".pgm";
            break;
        case StreamView::Depth:
            filename = "depth_mm-" + Timestamp() + ".pgm";
            break;
    }

    const std::filesystem::path path = root / filename;
    if (g_app.device->exportFrame(path.string(), g_app.last_frame)) {
        g_app.last_capture_path = path.string();
        Log("Saved still image: " + path.string());
    } else {
        Log("Could not save still image for the selected stream.");
    }
}

void CaptureScanBundle() {
    if (!g_app.device || !g_app.have_frame) {
        Log("No frame available for scan export.");
        return;
    }

    const std::filesystem::path root = EnsureCaptureRoot() / ("scan-" + Timestamp());
    std::error_code ec;
    std::filesystem::create_directories(root, ec);

    int written = 0;
    written += g_app.device->exportFrame((root / "color.ppm").string(), g_app.last_frame) ? 1 : 0;
    written += g_app.device->exportFrame((root / "infrared.pgm").string(), g_app.last_frame) ? 1 : 0;
    written += g_app.device->exportFrame((root / "depth_mm.pgm").string(), g_app.last_frame) ? 1 : 0;
    written += g_app.device->exportFrame((root / "scan.ply").string(), g_app.last_frame) ? 1 : 0;

    if (written > 0) {
        g_app.last_capture_path = root.string();
        Log("Saved scan bundle with " + std::to_string(written) + " files: " + root.string());
    } else {
        Log("Scan export failed because the current frame does not contain exportable data.");
    }
}

void ToggleRecording() {
    if (!g_app.device) {
        Log("Connect a device before recording.");
        return;
    }

    if (g_app.recording) {
        g_app.device->stopVideoRecording();
        g_app.recording = false;
        Log("Stopped recording: " + g_app.last_video_path);
        return;
    }

    if (!g_app.have_frame || g_app.last_frame.rgb.empty()) {
        Log("RGB frames are required before recording can start.");
        return;
    }

    const std::filesystem::path path = EnsureCaptureRoot() / ("video-" + Timestamp() + ".mp4");
    if (!g_app.device->startVideoRecording(path.string(), g_app.last_frame.rgb_width, g_app.last_frame.rgb_height)) {
        Log("Could not start H.264/MP4 recording. Media Foundation may be unavailable.");
        return;
    }

    g_app.last_video_path = path.string();
    g_app.frames_recorded = 0;
    g_app.recording = true;
    Log("Recording started: " + g_app.last_video_path);
}

TextureState ActiveTexture() {
    switch (g_app.stream) {
        case StreamView::RGB:
            return g_app.rgb_texture;
        case StreamView::Infrared:
            return g_app.ir_texture;
        case StreamView::Depth:
            return g_app.depth_texture;
    }
    return {};
}

const char* StreamName(StreamView view) {
    switch (view) {
        case StreamView::RGB:
            return "RGB";
        case StreamView::Infrared:
            return "Infrared";
        case StreamView::Depth:
            return "Depth";
    }
    return "Unknown";
}

void StatusBadge(const char* text, const ImVec4& color) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(color.x, color.y, color.z, 0.20f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(color.x, color.y, color.z, 0.28f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(color.x, color.y, color.z, 0.34f));
    ImGui::Button(text, ImVec2(0, 0));
    ImGui::PopStyleColor(3);
}

bool WorkspaceButton(const char* label, Workspace workspace) {
    const bool selected = g_app.workspace == workspace;
    if (selected) {
        ImGui::PushStyleColor(ImGuiCol_Button, CurrentTheme().accent_soft);
    }
    const bool clicked = ImGui::Button(label, ImVec2(-1, 38));
    if (selected) {
        ImGui::PopStyleColor();
    }
    Tooltip("Switch workspace.");
    if (clicked) {
        g_app.workspace = workspace;
    }
    return clicked;
}

bool StreamButton(StreamView stream) {
    const bool selected = g_app.stream == stream;
    if (selected) {
        ImGui::PushStyleColor(ImGuiCol_Button, CurrentTheme().accent_soft);
    }
    const bool clicked = ImGui::Button(StreamName(stream), ImVec2(110, 36));
    if (selected) {
        ImGui::PopStyleColor();
    }
    Tooltip("Choose the live stream used for preview and still capture.");
    if (clicked) {
        g_app.stream = stream;
    }
    return clicked;
}

void RenderHeader() {
    ImGui::Text("winKinect");
    ImGui::SameLine();
    ImGui::TextDisabled("v%s", KINECT_APP_VERSION);
    ImGui::TextWrapped("Kinect v1/v2 preview, capture, scan export, audio status, and Windows publishing control.");

    ImGui::Spacing();
    StatusBadge(g_app.connected ? "Connected" : "Disconnected", g_app.connected ? ImVec4(0.2f, 0.9f, 0.45f, 1) : ImVec4(0.9f, 0.25f, 0.22f, 1));
    ImGui::SameLine();
    StatusBadge(g_app.streaming ? "Streaming" : "Stopped", g_app.streaming ? CurrentTheme().accent : ImVec4(0.55f, 0.58f, 0.60f, 1));
    ImGui::SameLine();
    StatusBadge(g_app.recording ? "Recording" : "Recorder idle", g_app.recording ? ImVec4(1.0f, 0.15f, 0.15f, 1) : ImVec4(0.55f, 0.58f, 0.60f, 1));

    ImGui::Spacing();
    WorkspaceButton("Control", Workspace::Control);
    WorkspaceButton("Capture", Workspace::Capture);
    WorkspaceButton("Hardware", Workspace::Hardware);
    WorkspaceButton("System", Workspace::System);
}

void RenderControlWorkspace() {
    ImGui::Text("Device");
    if (ImGui::Button("Refresh Devices", ImVec2(-1, 42))) {
        RefreshDevices();
    }
    Tooltip("Re-scan installed Kinect runtimes and connected hardware.");

    std::string preview = g_app.devices.empty() ? "No Kinect detected" :
        GenerationLabel(g_app.devices[g_app.selected_device].info.generation) + " - " +
        g_app.devices[g_app.selected_device].info.serial;
    if (ImGui::BeginCombo("##device", preview.c_str())) {
        for (int i = 0; i < static_cast<int>(g_app.devices.size()); ++i) {
            const DeviceRow& row = g_app.devices[i];
            const std::string label = GenerationLabel(row.info.generation) + " - " + row.info.serial;
            const bool selected = i == g_app.selected_device;
            if (ImGui::Selectable(label.c_str(), selected)) {
                g_app.selected_device = i;
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    Tooltip("Select which connected Kinect sensor should be opened.");

    if (ImGui::Button(g_app.connected ? "Disconnect" : "Connect", ImVec2(-1, 42))) {
        g_app.connected ? DisconnectDevice() : ConnectSelectedDevice();
    }
    Tooltip("Open or release the selected Kinect sensor.");

    if (ImGui::Button(g_app.streaming ? "Stop Stream" : "Start Stream", ImVec2(-1, 42))) {
        StartStopStreaming();
    }
    Tooltip("Start or stop live frame polling for preview, capture, and recording.");

    ImGui::Separator();
    ImGui::Text("Preview Stream");
    StreamButton(StreamView::RGB);
    ImGui::SameLine();
    StreamButton(StreamView::Infrared);
    ImGui::SameLine();
    StreamButton(StreamView::Depth);

    ImGui::Separator();
    ImGui::TextWrapped("%s", g_app.status.c_str());

    ImGui::TextDisabled("Frames: %d", g_app.frames_received);
    ImGui::TextDisabled("Last capture: %s", g_app.last_capture_path.empty() ? "none" : g_app.last_capture_path.c_str());
}

void RenderCaptureWorkspace() {
    ImGui::Text("Capture");
    if (ImGui::Button("Capture Still", ImVec2(-1, 42))) {
        CaptureStill();
    }
    Tooltip("Save the selected preview stream. RGB uses PPM; infrared and depth use PGM.");

    if (ImGui::Button(g_app.recording ? "Stop Recording" : "Record RGB Video", ImVec2(-1, 42))) {
        ToggleRecording();
    }
    Tooltip("Record RGB frames to H.264/MP4 through Windows Media Foundation.");

    if (ImGui::Button("Capture Scan Bundle", ImVec2(-1, 42))) {
        CaptureScanBundle();
    }
    Tooltip("Export color.ppm, infrared.pgm, depth_mm.pgm, and scan.ply from the latest frame.");

    ImGui::Separator();
    ImGui::TextWrapped("Output folder:");
    ImGui::TextWrapped("%s", CaptureRoot().string().c_str());
    ImGui::TextDisabled("Recorded frames: %d", g_app.frames_recorded);
    ImGui::TextDisabled("Last video: %s", g_app.last_video_path.empty() ? "none" : g_app.last_video_path.c_str());
}

void RenderHardwareWorkspace() {
    ImGui::Text("Camera + Hardware");
    const bool controls_disabled = !g_app.device;
    if (controls_disabled) {
        ImGui::BeginDisabled();
    }

    if (ImGui::Checkbox("Mirror RGB", &g_app.mirror) && g_app.device) {
        g_app.device->setMirror(g_app.mirror);
    }
    Tooltip("Mirror RGB frames in software when supported.");

    if (ImGui::Checkbox("Auto Exposure", &g_app.auto_exposure) && g_app.device) {
        g_app.device->setAutoExposure(g_app.auto_exposure);
    }
    Tooltip("Request automatic RGB exposure from the backend.");

    if (ImGui::Checkbox("Auto White Balance", &g_app.auto_white_balance) && g_app.device) {
        g_app.device->setAutoWhiteBalance(g_app.auto_white_balance);
    }
    Tooltip("Request automatic RGB white balance from the backend.");

    if (ImGui::Checkbox("Near Mode", &g_app.near_mode) && g_app.device) {
        g_app.device->setNearMode(g_app.near_mode);
    }
    Tooltip("Enable Kinect v1 near mode when the active runtime supports it.");

    if (ImGui::SliderInt("Tilt", &g_app.tilt, -27, 27) && g_app.device) {
        g_app.device->setTilt(g_app.tilt);
    }
    Tooltip("Move the Kinect v1 tilt motor. Kinect v2 has no tilt motor.");

    if (ImGui::SliderInt("LED", &g_app.led, 0, 6) && g_app.device) {
        g_app.device->setLed(g_app.led);
    }
    Tooltip("Set Kinect LED mode when a backend exposes LED control.");

    if (ImGui::SliderInt("Manual Exposure", &g_app.manual_exposure_us, 1000, 200000) && g_app.device) {
        g_app.device->setManualExposure(g_app.manual_exposure_us);
    }
    Tooltip("Request a manual exposure value in microseconds.");

    if (ImGui::SliderInt("IR Brightness", &g_app.ir_brightness, 1, 50) && g_app.device) {
        g_app.device->setIrBrightness(g_app.ir_brightness);
    }
    Tooltip("Request infrared brightness adjustment when supported.");

    if (controls_disabled) {
        ImGui::EndDisabled();
    }

    ImGui::Separator();
    ImGui::TextWrapped("Support: depth %s, motor %s, audio input %s, LED %s",
        g_app.device && g_app.device->supportsDepth() ? "yes" : "no",
        g_app.device && g_app.device->supportsMotor() ? "yes" : "no",
        g_app.device && g_app.device->supportsAudioInput() ? "yes" : "no",
        g_app.device && g_app.device->supportsLed() ? "yes" : "no");
}

void RenderSystemWorkspace() {
    ImGui::Text("System Integration");
    ImGui::TextWrapped("%s", PortableRuntimeStatus().c_str());
    Tooltip("Shows where embedded portable runtime files were extracted for this Windows user.");

    if (ImGui::Button("Install Kinect v1 Runtime/Driver", ImVec2(-1, 42))) {
        std::string detail;
        if (LaunchPortableRuntimeInstaller("v1", &detail)) {
            Log(detail);
        } else {
            Log("Could not launch Kinect v1 runtime installer: " + detail);
        }
    }
    Tooltip("Extract and launch the embedded official Kinect for Windows Runtime 1.8 installer. Driver installation requires Windows administrator approval.");

    if (ImGui::Button("Install Kinect v2 Runtime/Driver", ImVec2(-1, 42))) {
        std::string detail;
        if (LaunchPortableRuntimeInstaller("v2", &detail)) {
            Log(detail);
        } else {
            Log("Could not launch Kinect v2 runtime installer: " + detail);
        }
    }
    Tooltip("Extract and launch the embedded official Kinect for Windows Runtime 2.0 installer. Driver installation requires Windows administrator approval.");

    ImGui::Separator();
    if (!g_app.virtual_camera) {
        g_app.virtual_camera = std::make_unique<VirtualCamera>();
    }

    const bool virtual_available = g_app.virtual_camera->isAvailable();
    ImGui::TextWrapped("OBS Virtual Camera: %s", virtual_available ? "detected" : g_app.virtual_camera->lastError());

    if (!virtual_available || !g_app.have_frame || g_app.last_frame.rgb.empty()) {
        ImGui::BeginDisabled();
    }
    if (ImGui::Checkbox("Publish RGB to Virtual Camera", &g_app.publish_virtual_camera)) {
        if (g_app.publish_virtual_camera) {
            if (!g_app.virtual_camera->startPublishing(g_app.last_frame.rgb, g_app.last_frame.rgb_width, g_app.last_frame.rgb_height)) {
                g_app.publish_virtual_camera = false;
                Log(g_app.virtual_camera->lastError());
            }
        } else {
            g_app.virtual_camera->stopPublishing();
        }
    }
    Tooltip("Start or stop sending RGB frames to the detected virtual camera integration.");
    if (!virtual_available || !g_app.have_frame || g_app.last_frame.rgb.empty()) {
        ImGui::EndDisabled();
    }

    ImGui::Separator();
    if (ImGui::Checkbox("Use Kinect Microphone Inside winKinect", &g_app.audio_enabled) && g_app.device) {
        if (!g_app.device->setAudioEnabled(g_app.audio_enabled)) {
            g_app.audio_enabled = false;
            Log("Direct Kinect microphone control is not implemented for the active backend.");
        }
    }
    Tooltip("Use the Kinect microphone stream inside winKinect when a backend implements it.");
    ImGui::ProgressBar(g_app.device ? g_app.device->getAudioLevel() : 0.0f, ImVec2(-1, 0), "Input level");
    Tooltip("Normalized microphone level for direct input.");

    ImGui::Separator();
    ImGui::TextWrapped("Backend status:");
    for (const std::string& status : g_app.backend_statuses) {
        ImGui::BulletText("%s", status.c_str());
    }

    ImGui::Separator();
    ImGui::TextWrapped("Theme");
    if (ImGui::BeginCombo("##theme", kThemes[g_app.selected_theme].name)) {
        for (int i = 0; i < static_cast<int>(std::size(kThemes)); ++i) {
            const bool selected = g_app.selected_theme == i;
            if (ImGui::Selectable(kThemes[i].name, selected)) {
                g_app.selected_theme = i;
                ApplyTheme();
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    Tooltip("Choose the Windows control center color theme.");
}

void RenderSidebar() {
    if (ImGui::BeginChild("Sidebar", ImVec2(kSidebarWidth, 0), true)) {
        RenderHeader();
        ImGui::Separator();
        switch (g_app.workspace) {
            case Workspace::Control:
                RenderControlWorkspace();
                break;
            case Workspace::Capture:
                RenderCaptureWorkspace();
                break;
            case Workspace::Hardware:
                RenderHardwareWorkspace();
                break;
            case Workspace::System:
                RenderSystemWorkspace();
                break;
        }
    }
    ImGui::EndChild();
}

void RenderPreview() {
    if (ImGui::BeginChild("PreviewPanel", ImVec2(0, 0), true)) {
        ImGui::Text("Live Preview");
        ImGui::SameLine();
        ImGui::TextDisabled("%s", StreamName(g_app.stream));
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 220);
        if (ImGui::Button("Capture", ImVec2(100, 34))) {
            CaptureStill();
        }
        Tooltip("Capture the selected stream.");
        ImGui::SameLine();
        if (ImGui::Button(g_app.recording ? "Stop REC" : "Record", ImVec2(100, 34))) {
            ToggleRecording();
        }
        Tooltip("Start or stop RGB video recording.");

        ImGui::Separator();
        const TextureState texture = ActiveTexture();
        const ImVec2 available = ImGui::GetContentRegionAvail();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(origin, ImVec2(origin.x + available.x, origin.y + available.y), IM_COL32(0, 0, 0, 220), 16.0f);

        if (texture.id != 0 && texture.width > 0 && texture.height > 0) {
            const float scale = std::min(available.x / static_cast<float>(texture.width),
                                         available.y / static_cast<float>(texture.height));
            const ImVec2 image_size(texture.width * scale, texture.height * scale);
            const ImVec2 image_pos(origin.x + (available.x - image_size.x) * 0.5f,
                                   origin.y + (available.y - image_size.y) * 0.5f);
            ImGui::SetCursorScreenPos(image_pos);
            ImGui::Image(static_cast<ImTextureID>(static_cast<std::uintptr_t>(texture.id)), image_size);
            draw->AddRect(image_pos, ImVec2(image_pos.x + image_size.x, image_pos.y + image_size.y),
                          ColorU32(CurrentTheme().accent_soft), 12.0f, 0, 2.0f);
        } else {
            ImGui::SetCursorScreenPos(ImVec2(origin.x + 28, origin.y + 28));
            ImGui::TextWrapped("No %s frame yet. Connect a device, start streaming, and wait for the first frame.",
                               StreamName(g_app.stream));
        }
    }
    ImGui::EndChild();
}

void RenderLogWindow() {
    if (ImGui::Begin("Session Log", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(g_app.log.c_str());
    }
    ImGui::End();
}

void RenderGui() {
    PollDevice();

    ImGui_ImplOpenGL2_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    DrawBackground(display);

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(display);
    ImGui::Begin("winKinectRoot", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoBackground);

    RenderSidebar();
    ImGui::SameLine();
    RenderPreview();
    ImGui::End();

    RenderLogWindow();

    ImGui::Render();
    glViewport(0, 0, static_cast<GLsizei>(display.x), static_cast<GLsizei>(display.y));
    glClearColor(0.02f, 0.03f, 0.04f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, w_param, l_param)) {
        return TRUE;
    }

    switch (msg) {
        case WM_CLOSE:
            g_app.running = false;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_TIMER:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, w_param, l_param);
    }
}

} // namespace

int RunGuiApp(int argc, char** argv) {
    (void)argc;
    (void)argv;

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(101));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = "winKinectWindowClass";
    RegisterClassExA(&wc);

    g_app.hwnd = CreateWindowExA(
        0,
        wc.lpszClassName,
        "winKinect Control Center",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        kDefaultWindowWidth,
        kDefaultWindowHeight,
        nullptr,
        nullptr,
        wc.hInstance,
        nullptr);

    if (!g_app.hwnd) {
        return -1;
    }

    HDC hdc = GetDC(g_app.hwnd);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 24;
    pfd.cDepthBits = 16;
    pfd.iLayerType = PFD_MAIN_PLANE;

    const int pixel_format = ChoosePixelFormat(hdc, &pfd);
    if (pixel_format == 0 || !SetPixelFormat(hdc, pixel_format, &pfd)) {
        ReleaseDC(g_app.hwnd, hdc);
        return -2;
    }

    HGLRC glrc = wglCreateContext(hdc);
    if (!glrc || !wglMakeCurrent(hdc, glrc)) {
        ReleaseDC(g_app.hwnd, hdc);
        return -3;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ApplyTheme();
    ImGui_ImplWin32_Init(g_app.hwnd);
    ImGui_ImplOpenGL2_Init();

    g_app.virtual_camera = std::make_unique<VirtualCamera>();
    RefreshDevices();
    SetTimer(g_app.hwnd, kFrameTimerId, 16, nullptr);

    MSG msg{};
    while (g_app.running) {
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
            if (msg.message == WM_QUIT) {
                g_app.running = false;
            }
        }

        RenderGui();
        SwapBuffers(hdc);
        Sleep(8);
    }

    KillTimer(g_app.hwnd, kFrameTimerId);
    DisconnectDevice();
    DeleteTexture(g_app.rgb_texture);
    DeleteTexture(g_app.ir_texture);
    DeleteTexture(g_app.depth_texture);
    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(glrc);
    ReleaseDC(g_app.hwnd, hdc);
    return 0;
}
