#include "backend.h"
#include "frame_export.h"
#include "portable_runtime.h"
#include "video_encoder.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr DWORD kNuiInitializeUsesColor = 0x00000002;
constexpr DWORD kNuiInitializeUsesDepth = 0x00000020;
constexpr DWORD kNuiImageStreamFlagSuppressNoData = 0x00010000;
constexpr int kNuiImageTypeColor = 1;
constexpr int kNuiImageTypeDepth = 4;
constexpr int kNuiImageResolution320x240 = 1;
constexpr int kNuiImageResolution640x480 = 2;
constexpr int kColorWidth = 640;
constexpr int kColorHeight = 480;
constexpr int kDepthWidth = 320;
constexpr int kDepthHeight = 240;

struct NuiLockedRect {
    INT pitch = 0;
    INT size = 0;
    BYTE* bits = nullptr;
};

struct NuiImageViewArea {
    int digital_zoom = 0;
    LONG center_x = 0;
    LONG center_y = 0;
};

struct INuiFrameTexture;

struct NuiImageFrame {
    LARGE_INTEGER timestamp = {};
    DWORD frame_number = 0;
    int image_type = 0;
    int resolution = 0;
    INuiFrameTexture* frame_texture = nullptr;
    DWORD frame_flags = 0;
    NuiImageViewArea view_area = {};
};

struct NuiSurfaceDesc {
    UINT width = 0;
    UINT height = 0;
};

struct INuiFrameTextureVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(INuiFrameTexture*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(INuiFrameTexture*);
    ULONG (STDMETHODCALLTYPE* Release)(INuiFrameTexture*);
    INT (STDMETHODCALLTYPE* BufferLen)(INuiFrameTexture*);
    INT (STDMETHODCALLTYPE* Pitch)(INuiFrameTexture*);
    HRESULT (STDMETHODCALLTYPE* LockRect)(INuiFrameTexture*, UINT, NuiLockedRect*, RECT*, DWORD);
    HRESULT (STDMETHODCALLTYPE* GetLevelDesc)(INuiFrameTexture*, UINT, NuiSurfaceDesc*);
    HRESULT (STDMETHODCALLTYPE* UnlockRect)(INuiFrameTexture*, UINT);
};

struct INuiFrameTexture {
    const INuiFrameTextureVtbl* lpVtbl;
};

using NuiInitializeFn = HRESULT (WINAPI*)(DWORD);
using NuiShutdownFn = void (WINAPI*)();
using NuiGetSensorCountFn = HRESULT (WINAPI*)(int*);
using NuiImageStreamOpenFn = HRESULT (WINAPI*)(int, int, DWORD, DWORD, HANDLE, HANDLE*);
using NuiImageStreamGetNextFrameFn = HRESULT (WINAPI*)(HANDLE, DWORD, const NuiImageFrame**);
using NuiImageStreamReleaseFrameFn = HRESULT (WINAPI*)(HANDLE, const NuiImageFrame*);
using NuiCameraElevationSetAngleFn = HRESULT (WINAPI*)(LONG);

std::string HResultText(HRESULT hr) {
    std::ostringstream out;
    out << "0x" << std::hex << std::setw(8) << std::setfill('0')
        << static_cast<unsigned long>(hr);
    return out.str();
}

HMODULE TryLoadRuntime(std::string* loaded_path) {
    char module_path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, module_path, MAX_PATH);
    std::string executable_dir = module_path;
    const std::size_t slash = executable_dir.find_last_of("\\/");
    if (slash != std::string::npos) {
        executable_dir.resize(slash);
    }

    const std::vector<std::string> candidates = {
        "Kinect10.dll",
        PortableRuntimeDirectory().empty() ? "Kinect10.dll" : PortableRuntimeDirectory() + "\\Kinect10.dll",
        executable_dir + "\\Kinect10.dll",
        executable_dir + "\\resources\\bin\\Kinect\\v1.8\\bin\\Kinect10.dll",
        "resources\\bin\\Kinect\\v1.8\\bin\\Kinect10.dll",
        "C:\\Windows\\System32\\Kinect10.dll",
        "C:\\Program Files\\Microsoft SDKs\\Kinect\\v1.8\\bin\\Kinect10.dll",
        "C:\\Program Files (x86)\\Microsoft SDKs\\Kinect\\v1.8\\bin\\Kinect10.dll",
    };

    for (const std::string& candidate : candidates) {
        HMODULE dll = LoadLibraryExA(candidate.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (dll) {
            if (loaded_path) {
                *loaded_path = candidate;
            }
            return dll;
        }
    }
    return nullptr;
}

struct KinectV1Api {
    HMODULE dll = nullptr;
    NuiInitializeFn initialize = nullptr;
    NuiShutdownFn shutdown = nullptr;
    NuiGetSensorCountFn get_sensor_count = nullptr;
    NuiImageStreamOpenFn image_stream_open = nullptr;
    NuiImageStreamGetNextFrameFn image_stream_get_next_frame = nullptr;
    NuiImageStreamReleaseFrameFn image_stream_release_frame = nullptr;
    NuiCameraElevationSetAngleFn camera_elevation_set_angle = nullptr;
    std::string runtime_path;
};

bool LoadApi(KinectV1Api& api) {
    api.dll = TryLoadRuntime(&api.runtime_path);
    if (!api.dll) {
        return false;
    }

    api.initialize = reinterpret_cast<NuiInitializeFn>(GetProcAddress(api.dll, "NuiInitialize"));
    api.shutdown = reinterpret_cast<NuiShutdownFn>(GetProcAddress(api.dll, "NuiShutdown"));
    api.get_sensor_count = reinterpret_cast<NuiGetSensorCountFn>(GetProcAddress(api.dll, "NuiGetSensorCount"));
    api.image_stream_open = reinterpret_cast<NuiImageStreamOpenFn>(GetProcAddress(api.dll, "NuiImageStreamOpen"));
    api.image_stream_get_next_frame =
        reinterpret_cast<NuiImageStreamGetNextFrameFn>(GetProcAddress(api.dll, "NuiImageStreamGetNextFrame"));
    api.image_stream_release_frame =
        reinterpret_cast<NuiImageStreamReleaseFrameFn>(GetProcAddress(api.dll, "NuiImageStreamReleaseFrame"));
    api.camera_elevation_set_angle =
        reinterpret_cast<NuiCameraElevationSetAngleFn>(GetProcAddress(api.dll, "NuiCameraElevationSetAngle"));

    return api.initialize && api.shutdown && api.get_sensor_count && api.image_stream_open &&
           api.image_stream_get_next_frame && api.image_stream_release_frame;
}

class KinectV1Device final : public KinectDevice {
public:
    explicit KinectV1Device(KinectV1Api api) : api_(api) {}

    ~KinectV1Device() override {
        stopVideoRecording();
        if (color_event_) {
            CloseHandle(color_event_);
        }
        if (depth_event_) {
            CloseHandle(depth_event_);
        }
        if (api_.shutdown) {
            api_.shutdown();
        }
        if (api_.dll) {
            FreeLibrary(api_.dll);
        }
    }

    bool initialize() {
        const HRESULT hr = api_.initialize(kNuiInitializeUsesColor | kNuiInitializeUsesDepth);
        if (FAILED(hr)) {
            std::cerr << "[Kinect v1] NuiInitialize failed: " << HResultText(hr) << "\n";
            return false;
        }

        color_event_ = CreateEventA(nullptr, TRUE, FALSE, nullptr);
        depth_event_ = CreateEventA(nullptr, TRUE, FALSE, nullptr);

        HRESULT color_hr = api_.image_stream_open(
            kNuiImageTypeColor,
            kNuiImageResolution640x480,
            kNuiImageStreamFlagSuppressNoData,
            2,
            color_event_,
            &color_stream_);
        HRESULT depth_hr = api_.image_stream_open(
            kNuiImageTypeDepth,
            kNuiImageResolution320x240,
            kNuiImageStreamFlagSuppressNoData,
            2,
            depth_event_,
            &depth_stream_);

        last_frame_.rgb_width = kColorWidth;
        last_frame_.rgb_height = kColorHeight;
        last_frame_.depth_width = kDepthWidth;
        last_frame_.depth_height = kDepthHeight;
        last_frame_.ir_width = 0;
        last_frame_.ir_height = 0;

        if (FAILED(color_hr)) {
            std::cerr << "[Kinect v1] Color stream open failed: " << HResultText(color_hr) << "\n";
        }
        if (FAILED(depth_hr)) {
            std::cerr << "[Kinect v1] Depth stream open failed: " << HResultText(depth_hr) << "\n";
        }
        return SUCCEEDED(color_hr) || SUCCEEDED(depth_hr);
    }

    void update() override {
        bool changed = false;
        changed = updateColorFrame() || changed;
        changed = updateDepthFrame() || changed;
        has_new_frame_ = has_new_frame_ || changed;
    }

    bool getFrame(FrameData& frame) override {
        if (!has_new_frame_) {
            return false;
        }
        frame = last_frame_;
        has_new_frame_ = false;
        return true;
    }

    bool setMirror(bool enable) override {
        mirror_enabled_ = enable;
        return true;
    }

    bool setAutoExposure(bool) override { return false; }
    bool setAutoWhiteBalance(bool) override { return false; }
    bool setNearMode(bool) override { return false; }

    bool setTilt(int angle) override {
        if (!api_.camera_elevation_set_angle) {
            return false;
        }
        return SUCCEEDED(api_.camera_elevation_set_angle(std::clamp(angle, -27, 27)));
    }

    bool setLed(int) override { return false; }
    bool setManualExposure(int) override { return false; }
    bool setIrBrightness(int) override { return false; }
    bool supportsDepth() const override { return depth_stream_ != nullptr; }
    bool supportsMotor() const override { return api_.camera_elevation_set_angle != nullptr; }
    bool supportsAudioInput() const override { return true; }
    bool supportsLed() const override { return false; }
    bool canApplyImageControls() const override { return true; }
    float getAudioLevel() override { return 0.0f; }
    bool setAudioEnabled(bool) override { return false; }

    bool exportFrame(const std::string& path, const FrameData& frame) override {
        return ExportFrameToPath(path, frame);
    }

    bool supportsVideoEncoding() const override { return true; }

    bool startVideoRecording(const std::string& path, int width, int height) override {
        if (video_encoder_) {
            return false;
        }

        auto encoder = std::make_unique<VideoEncoder>();
        std::wstring wide_path(path.begin(), path.end());
        if (!encoder->initialize(width, height, wide_path)) {
            return false;
        }

        recording_width_ = width;
        recording_height_ = height;
        argb_buffer_.assign(static_cast<std::size_t>(width * height * 4), 0);
        video_encoder_ = std::move(encoder);
        return true;
    }

    bool appendVideoFrame(const FrameData& frame) override {
        if (!video_encoder_ || frame.rgb.empty()) {
            return false;
        }
        if (frame.rgb_width != recording_width_ || frame.rgb_height != recording_height_) {
            return false;
        }

        const std::uint8_t* src = frame.rgb.data();
        for (int i = 0; i < recording_width_ * recording_height_; ++i) {
            argb_buffer_[i * 4 + 0] = 0;
            argb_buffer_[i * 4 + 1] = src[i * 3 + 0];
            argb_buffer_[i * 4 + 2] = src[i * 3 + 1];
            argb_buffer_[i * 4 + 3] = src[i * 3 + 2];
        }
        return video_encoder_->addFrame(argb_buffer_, recording_width_, recording_height_);
    }

    bool stopVideoRecording() override {
        if (!video_encoder_) {
            return false;
        }
        video_encoder_->finalize();
        video_encoder_.reset();
        argb_buffer_.clear();
        recording_width_ = 0;
        recording_height_ = 0;
        return true;
    }

private:
    bool updateColorFrame() {
        if (!color_stream_) {
            return false;
        }

        const NuiImageFrame* frame = nullptr;
        HRESULT hr = api_.image_stream_get_next_frame(color_stream_, 0, &frame);
        if (FAILED(hr) || !frame || !frame->frame_texture) {
            return false;
        }

        NuiLockedRect rect;
        hr = frame->frame_texture->lpVtbl->LockRect(frame->frame_texture, 0, &rect, nullptr, 0);
        if (SUCCEEDED(hr) && rect.bits && rect.size >= kColorWidth * kColorHeight * 4) {
            last_frame_.rgb_width = kColorWidth;
            last_frame_.rgb_height = kColorHeight;
            last_frame_.rgb.resize(static_cast<std::size_t>(kColorWidth * kColorHeight * 3));

            for (int y = 0; y < kColorHeight; ++y) {
                const BYTE* row = rect.bits + static_cast<std::size_t>(y) * rect.pitch;
                for (int x = 0; x < kColorWidth; ++x) {
                    const int source_x = mirror_enabled_ ? (kColorWidth - 1 - x) : x;
                    const std::size_t src = static_cast<std::size_t>(source_x) * 4;
                    const std::size_t dst = static_cast<std::size_t>(y * kColorWidth + x) * 3;
                    last_frame_.rgb[dst + 0] = row[src + 2];
                    last_frame_.rgb[dst + 1] = row[src + 1];
                    last_frame_.rgb[dst + 2] = row[src + 0];
                }
            }
        }
        frame->frame_texture->lpVtbl->UnlockRect(frame->frame_texture, 0);
        api_.image_stream_release_frame(color_stream_, frame);
        return SUCCEEDED(hr);
    }

    bool updateDepthFrame() {
        if (!depth_stream_) {
            return false;
        }

        const NuiImageFrame* frame = nullptr;
        HRESULT hr = api_.image_stream_get_next_frame(depth_stream_, 0, &frame);
        if (FAILED(hr) || !frame || !frame->frame_texture) {
            return false;
        }

        NuiLockedRect rect;
        hr = frame->frame_texture->lpVtbl->LockRect(frame->frame_texture, 0, &rect, nullptr, 0);
        if (SUCCEEDED(hr) && rect.bits && rect.size >= kDepthWidth * kDepthHeight * 2) {
            last_frame_.depth_width = kDepthWidth;
            last_frame_.depth_height = kDepthHeight;
            last_frame_.depth.resize(static_cast<std::size_t>(kDepthWidth * kDepthHeight));

            for (int y = 0; y < kDepthHeight; ++y) {
                const auto* row = reinterpret_cast<const std::uint16_t*>(
                    rect.bits + static_cast<std::size_t>(y) * rect.pitch);
                for (int x = 0; x < kDepthWidth; ++x) {
                    last_frame_.depth[static_cast<std::size_t>(y * kDepthWidth + x)] =
                        static_cast<std::uint16_t>(row[x] >> 3);
                }
            }
        }
        frame->frame_texture->lpVtbl->UnlockRect(frame->frame_texture, 0);
        api_.image_stream_release_frame(depth_stream_, frame);
        return SUCCEEDED(hr);
    }

    KinectV1Api api_;
    HANDLE color_stream_ = nullptr;
    HANDLE depth_stream_ = nullptr;
    HANDLE color_event_ = nullptr;
    HANDLE depth_event_ = nullptr;
    FrameData last_frame_;
    bool has_new_frame_ = false;
    bool mirror_enabled_ = false;
    int recording_width_ = 0;
    int recording_height_ = 0;
    std::unique_ptr<VideoEncoder> video_encoder_;
    std::vector<std::uint8_t> argb_buffer_;
};

class KinectV1Backend final : public KinectBackend {
public:
    KinectV1Backend() {
        if (!LoadApi(api_)) {
            detail_ = "Kinect10.dll was not found. Install Kinect for Windows Runtime 1.8 or SDK 1.8.";
            if (api_.dll) {
                FreeLibrary(api_.dll);
                api_.dll = nullptr;
            }
            return;
        }
        detail_ = "Kinect v1 runtime loaded from " + api_.runtime_path;
    }

    ~KinectV1Backend() override {
        if (api_.dll) {
            FreeLibrary(api_.dll);
        }
    }

    const char* name() const override { return "Kinect v1 SDK"; }

    ProbeResult probe() override {
        if (!api_.get_sensor_count) {
            return {false, detail_};
        }

        int count = 0;
        const HRESULT hr = api_.get_sensor_count(&count);
        if (FAILED(hr)) {
            return {true, detail_ + "; sensor count failed (" + HResultText(hr) + ")."};
        }

        std::ostringstream out;
        out << detail_ << "; " << count << " Kinect v1 sensor" << (count == 1 ? "" : "s") << " detected.";
        return {true, out.str()};
    }

    std::vector<DeviceInfo> listDevices() override {
        std::vector<DeviceInfo> devices;
        if (!api_.get_sensor_count) {
            return devices;
        }

        int count = 0;
        if (FAILED(api_.get_sensor_count(&count))) {
            return devices;
        }

        for (int i = 0; i < count; ++i) {
            devices.push_back({"v1_" + std::to_string(i),
                               "KinectV1-" + std::to_string(i),
                               KinectGeneration::kV1,
                               "Kinect v1"});
        }
        return devices;
    }

    std::unique_ptr<KinectDevice> openDevice(const std::string&) override {
        KinectV1Api device_api;
        if (!LoadApi(device_api)) {
            return nullptr;
        }

        auto device = std::make_unique<KinectV1Device>(device_api);
        if (!device->initialize()) {
            return nullptr;
        }
        return device;
    }

    KinectGeneration generation() const override { return KinectGeneration::kV1; }

private:
    KinectV1Api api_;
    std::string detail_;
};

} // namespace

std::unique_ptr<KinectBackend> CreateKinectV1Backend() {
    return std::make_unique<KinectV1Backend>();
}
