#include "backend.h"
#include "frame_export.h"
#include "portable_runtime.h"
#include "video_encoder.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int kColorWidth = 1920;
constexpr int kColorHeight = 1080;
constexpr int kDepthWidth = 512;
constexpr int kDepthHeight = 424;
constexpr int kInfraredWidth = 512;
constexpr int kInfraredHeight = 424;
constexpr int kColorImageFormatBgra = 3;

using TIMESPAN = long long;

struct IKinectSensor;
struct IColorFrameSource;
struct IColorFrameReader;
struct IColorFrame;
struct IDepthFrameSource;
struct IDepthFrameReader;
struct IDepthFrame;
struct IInfraredFrameSource;
struct IInfraredFrameReader;
struct IInfraredFrame;
struct IFrameDescription;

template <typename T>
void SafeRelease(T*& value) {
    if (value) {
        value->lpVtbl->Release(value);
        value = nullptr;
    }
}

struct IFrameDescriptionVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IFrameDescription*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IFrameDescription*);
    ULONG (STDMETHODCALLTYPE* Release)(IFrameDescription*);
    HRESULT (STDMETHODCALLTYPE* get_Width)(IFrameDescription*, int*);
    HRESULT (STDMETHODCALLTYPE* get_Height)(IFrameDescription*, int*);
    HRESULT (STDMETHODCALLTYPE* get_HorizontalFieldOfView)(IFrameDescription*, float*);
    HRESULT (STDMETHODCALLTYPE* get_VerticalFieldOfView)(IFrameDescription*, float*);
    HRESULT (STDMETHODCALLTYPE* get_DiagonalFieldOfView)(IFrameDescription*, float*);
    HRESULT (STDMETHODCALLTYPE* get_LengthInPixels)(IFrameDescription*, unsigned int*);
    HRESULT (STDMETHODCALLTYPE* get_BytesPerPixel)(IFrameDescription*, unsigned int*);
};

struct IFrameDescription {
    const IFrameDescriptionVtbl* lpVtbl;
};

struct IColorFrameVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IColorFrame*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IColorFrame*);
    ULONG (STDMETHODCALLTYPE* Release)(IColorFrame*);
    HRESULT (STDMETHODCALLTYPE* get_RawColorImageFormat)(IColorFrame*, int*);
    HRESULT (STDMETHODCALLTYPE* get_FrameDescription)(IColorFrame*, IFrameDescription**);
    HRESULT (STDMETHODCALLTYPE* CopyRawFrameDataToArray)(IColorFrame*, UINT, BYTE*);
    HRESULT (STDMETHODCALLTYPE* AccessRawUnderlyingBuffer)(IColorFrame*, UINT*, BYTE**);
    HRESULT (STDMETHODCALLTYPE* CopyConvertedFrameDataToArray)(IColorFrame*, UINT, BYTE*, int);
    HRESULT (STDMETHODCALLTYPE* CreateFrameDescription)(IColorFrame*, int, IFrameDescription**);
    HRESULT (STDMETHODCALLTYPE* get_ColorCameraSettings)(IColorFrame*, void**);
    HRESULT (STDMETHODCALLTYPE* get_RelativeTime)(IColorFrame*, TIMESPAN*);
    HRESULT (STDMETHODCALLTYPE* get_ColorFrameSource)(IColorFrame*, IColorFrameSource**);
};

struct IColorFrame {
    const IColorFrameVtbl* lpVtbl;
};

struct IColorFrameReaderVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IColorFrameReader*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IColorFrameReader*);
    ULONG (STDMETHODCALLTYPE* Release)(IColorFrameReader*);
    HRESULT (STDMETHODCALLTYPE* SubscribeFrameArrived)(IColorFrameReader*, HANDLE*);
    HRESULT (STDMETHODCALLTYPE* UnsubscribeFrameArrived)(IColorFrameReader*, HANDLE);
    HRESULT (STDMETHODCALLTYPE* GetFrameArrivedEventData)(IColorFrameReader*, HANDLE, void**);
    HRESULT (STDMETHODCALLTYPE* AcquireLatestFrame)(IColorFrameReader*, IColorFrame**);
    HRESULT (STDMETHODCALLTYPE* get_IsPaused)(IColorFrameReader*, BOOLEAN*);
    HRESULT (STDMETHODCALLTYPE* put_IsPaused)(IColorFrameReader*, BOOLEAN);
    HRESULT (STDMETHODCALLTYPE* get_ColorFrameSource)(IColorFrameReader*, IColorFrameSource**);
};

struct IColorFrameReader {
    const IColorFrameReaderVtbl* lpVtbl;
};

struct IColorFrameSourceVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IColorFrameSource*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IColorFrameSource*);
    ULONG (STDMETHODCALLTYPE* Release)(IColorFrameSource*);
    HRESULT (STDMETHODCALLTYPE* SubscribeFrameCaptured)(IColorFrameSource*, HANDLE*);
    HRESULT (STDMETHODCALLTYPE* UnsubscribeFrameCaptured)(IColorFrameSource*, HANDLE);
    HRESULT (STDMETHODCALLTYPE* GetFrameCapturedEventData)(IColorFrameSource*, HANDLE, void**);
    HRESULT (STDMETHODCALLTYPE* get_IsActive)(IColorFrameSource*, BOOLEAN*);
    HRESULT (STDMETHODCALLTYPE* OpenReader)(IColorFrameSource*, IColorFrameReader**);
    HRESULT (STDMETHODCALLTYPE* CreateFrameDescription)(IColorFrameSource*, int, IFrameDescription**);
    HRESULT (STDMETHODCALLTYPE* get_FrameDescription)(IColorFrameSource*, IFrameDescription**);
    HRESULT (STDMETHODCALLTYPE* get_KinectSensor)(IColorFrameSource*, IKinectSensor**);
};

struct IColorFrameSource {
    const IColorFrameSourceVtbl* lpVtbl;
};

struct IDepthFrameVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IDepthFrame*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IDepthFrame*);
    ULONG (STDMETHODCALLTYPE* Release)(IDepthFrame*);
    HRESULT (STDMETHODCALLTYPE* CopyFrameDataToArray)(IDepthFrame*, UINT, UINT16*);
    HRESULT (STDMETHODCALLTYPE* AccessUnderlyingBuffer)(IDepthFrame*, UINT*, UINT16**);
    HRESULT (STDMETHODCALLTYPE* get_FrameDescription)(IDepthFrame*, IFrameDescription**);
    HRESULT (STDMETHODCALLTYPE* get_RelativeTime)(IDepthFrame*, TIMESPAN*);
    HRESULT (STDMETHODCALLTYPE* get_DepthFrameSource)(IDepthFrame*, IDepthFrameSource**);
    HRESULT (STDMETHODCALLTYPE* get_DepthMinReliableDistance)(IDepthFrame*, USHORT*);
    HRESULT (STDMETHODCALLTYPE* get_DepthMaxReliableDistance)(IDepthFrame*, USHORT*);
};

struct IDepthFrame {
    const IDepthFrameVtbl* lpVtbl;
};

struct IDepthFrameReaderVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IDepthFrameReader*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IDepthFrameReader*);
    ULONG (STDMETHODCALLTYPE* Release)(IDepthFrameReader*);
    HRESULT (STDMETHODCALLTYPE* SubscribeFrameArrived)(IDepthFrameReader*, HANDLE*);
    HRESULT (STDMETHODCALLTYPE* UnsubscribeFrameArrived)(IDepthFrameReader*, HANDLE);
    HRESULT (STDMETHODCALLTYPE* GetFrameArrivedEventData)(IDepthFrameReader*, HANDLE, void**);
    HRESULT (STDMETHODCALLTYPE* AcquireLatestFrame)(IDepthFrameReader*, IDepthFrame**);
    HRESULT (STDMETHODCALLTYPE* get_IsPaused)(IDepthFrameReader*, BOOLEAN*);
    HRESULT (STDMETHODCALLTYPE* put_IsPaused)(IDepthFrameReader*, BOOLEAN);
    HRESULT (STDMETHODCALLTYPE* get_DepthFrameSource)(IDepthFrameReader*, IDepthFrameSource**);
};

struct IDepthFrameReader {
    const IDepthFrameReaderVtbl* lpVtbl;
};

struct IDepthFrameSourceVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IDepthFrameSource*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IDepthFrameSource*);
    ULONG (STDMETHODCALLTYPE* Release)(IDepthFrameSource*);
    HRESULT (STDMETHODCALLTYPE* SubscribeFrameCaptured)(IDepthFrameSource*, HANDLE*);
    HRESULT (STDMETHODCALLTYPE* UnsubscribeFrameCaptured)(IDepthFrameSource*, HANDLE);
    HRESULT (STDMETHODCALLTYPE* GetFrameCapturedEventData)(IDepthFrameSource*, HANDLE, void**);
    HRESULT (STDMETHODCALLTYPE* get_IsActive)(IDepthFrameSource*, BOOLEAN*);
    HRESULT (STDMETHODCALLTYPE* OpenReader)(IDepthFrameSource*, IDepthFrameReader**);
    HRESULT (STDMETHODCALLTYPE* get_DepthMinReliableDistance)(IDepthFrameSource*, UINT16*);
    HRESULT (STDMETHODCALLTYPE* get_DepthMaxReliableDistance)(IDepthFrameSource*, UINT16*);
    HRESULT (STDMETHODCALLTYPE* get_FrameDescription)(IDepthFrameSource*, IFrameDescription**);
    HRESULT (STDMETHODCALLTYPE* get_KinectSensor)(IDepthFrameSource*, IKinectSensor**);
};

struct IDepthFrameSource {
    const IDepthFrameSourceVtbl* lpVtbl;
};

struct IInfraredFrameVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IInfraredFrame*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IInfraredFrame*);
    ULONG (STDMETHODCALLTYPE* Release)(IInfraredFrame*);
    HRESULT (STDMETHODCALLTYPE* CopyFrameDataToArray)(IInfraredFrame*, UINT, UINT16*);
    HRESULT (STDMETHODCALLTYPE* AccessUnderlyingBuffer)(IInfraredFrame*, UINT*, UINT16**);
    HRESULT (STDMETHODCALLTYPE* get_FrameDescription)(IInfraredFrame*, IFrameDescription**);
    HRESULT (STDMETHODCALLTYPE* get_RelativeTime)(IInfraredFrame*, TIMESPAN*);
    HRESULT (STDMETHODCALLTYPE* get_InfraredFrameSource)(IInfraredFrame*, IInfraredFrameSource**);
};

struct IInfraredFrame {
    const IInfraredFrameVtbl* lpVtbl;
};

struct IInfraredFrameReaderVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IInfraredFrameReader*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IInfraredFrameReader*);
    ULONG (STDMETHODCALLTYPE* Release)(IInfraredFrameReader*);
    HRESULT (STDMETHODCALLTYPE* SubscribeFrameArrived)(IInfraredFrameReader*, HANDLE*);
    HRESULT (STDMETHODCALLTYPE* UnsubscribeFrameArrived)(IInfraredFrameReader*, HANDLE);
    HRESULT (STDMETHODCALLTYPE* GetFrameArrivedEventData)(IInfraredFrameReader*, HANDLE, void**);
    HRESULT (STDMETHODCALLTYPE* AcquireLatestFrame)(IInfraredFrameReader*, IInfraredFrame**);
    HRESULT (STDMETHODCALLTYPE* get_IsPaused)(IInfraredFrameReader*, BOOLEAN*);
    HRESULT (STDMETHODCALLTYPE* put_IsPaused)(IInfraredFrameReader*, BOOLEAN);
    HRESULT (STDMETHODCALLTYPE* get_InfraredFrameSource)(IInfraredFrameReader*, IInfraredFrameSource**);
};

struct IInfraredFrameReader {
    const IInfraredFrameReaderVtbl* lpVtbl;
};

struct IInfraredFrameSourceVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IInfraredFrameSource*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IInfraredFrameSource*);
    ULONG (STDMETHODCALLTYPE* Release)(IInfraredFrameSource*);
    HRESULT (STDMETHODCALLTYPE* SubscribeFrameCaptured)(IInfraredFrameSource*, HANDLE*);
    HRESULT (STDMETHODCALLTYPE* UnsubscribeFrameCaptured)(IInfraredFrameSource*, HANDLE);
    HRESULT (STDMETHODCALLTYPE* GetFrameCapturedEventData)(IInfraredFrameSource*, HANDLE, void**);
    HRESULT (STDMETHODCALLTYPE* get_IsActive)(IInfraredFrameSource*, BOOLEAN*);
    HRESULT (STDMETHODCALLTYPE* OpenReader)(IInfraredFrameSource*, IInfraredFrameReader**);
    HRESULT (STDMETHODCALLTYPE* get_FrameDescription)(IInfraredFrameSource*, IFrameDescription**);
    HRESULT (STDMETHODCALLTYPE* get_KinectSensor)(IInfraredFrameSource*, IKinectSensor**);
};

struct IInfraredFrameSource {
    const IInfraredFrameSourceVtbl* lpVtbl;
};

struct IKinectSensorVtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(IKinectSensor*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(IKinectSensor*);
    ULONG (STDMETHODCALLTYPE* Release)(IKinectSensor*);
    HRESULT (STDMETHODCALLTYPE* SubscribeIsAvailableChanged)(IKinectSensor*, HANDLE*);
    HRESULT (STDMETHODCALLTYPE* UnsubscribeIsAvailableChanged)(IKinectSensor*, HANDLE);
    HRESULT (STDMETHODCALLTYPE* GetIsAvailableChangedEventData)(IKinectSensor*, HANDLE, void**);
    HRESULT (STDMETHODCALLTYPE* Open)(IKinectSensor*);
    HRESULT (STDMETHODCALLTYPE* Close)(IKinectSensor*);
    HRESULT (STDMETHODCALLTYPE* get_IsOpen)(IKinectSensor*, BOOLEAN*);
    HRESULT (STDMETHODCALLTYPE* get_IsAvailable)(IKinectSensor*, BOOLEAN*);
    HRESULT (STDMETHODCALLTYPE* get_ColorFrameSource)(IKinectSensor*, IColorFrameSource**);
    HRESULT (STDMETHODCALLTYPE* get_DepthFrameSource)(IKinectSensor*, IDepthFrameSource**);
    HRESULT (STDMETHODCALLTYPE* get_BodyFrameSource)(IKinectSensor*, void**);
    HRESULT (STDMETHODCALLTYPE* get_BodyIndexFrameSource)(IKinectSensor*, void**);
    HRESULT (STDMETHODCALLTYPE* get_InfraredFrameSource)(IKinectSensor*, IInfraredFrameSource**);
    HRESULT (STDMETHODCALLTYPE* get_LongExposureInfraredFrameSource)(IKinectSensor*, void**);
    HRESULT (STDMETHODCALLTYPE* get_AudioSource)(IKinectSensor*, void**);
    HRESULT (STDMETHODCALLTYPE* OpenMultiSourceFrameReader)(IKinectSensor*, DWORD, void**);
    HRESULT (STDMETHODCALLTYPE* get_CoordinateMapper)(IKinectSensor*, void**);
    HRESULT (STDMETHODCALLTYPE* get_UniqueKinectId)(IKinectSensor*, UINT, WCHAR*);
    HRESULT (STDMETHODCALLTYPE* get_KinectCapabilities)(IKinectSensor*, DWORD*);
};

struct IKinectSensor {
    const IKinectSensorVtbl* lpVtbl;
};

using GetDefaultKinectSensorFn = HRESULT (WINAPI*)(IKinectSensor**);

std::string HResultText(HRESULT hr) {
    std::ostringstream out;
    out << "0x" << std::hex << std::setw(8) << std::setfill('0')
        << static_cast<unsigned long>(hr);
    return out.str();
}

std::string WideToUtf8(const WCHAR* value) {
    if (!value || value[0] == L'\0') {
        return {};
    }

    const int needed = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) {
        return {};
    }

    std::string converted(static_cast<std::size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value, -1, converted.data(), needed, nullptr, nullptr);
    return converted;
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
        "Kinect20.dll",
        PortableRuntimeDirectory().empty() ? "Kinect20.dll" : PortableRuntimeDirectory() + "\\Kinect20.dll",
        executable_dir + "\\Kinect20.dll",
        executable_dir + "\\resources\\bin\\Kinect20.dll",
        "resources\\bin\\Kinect20.dll",
        "C:\\Windows\\System32\\Kinect20.dll",
        "C:\\Program Files\\Microsoft SDKs\\Kinect\\v2.0_1409\\Redist\\Kinect20.dll",
        "C:\\Program Files\\Microsoft SDKs\\Kinect\\v2.0_1409\\bin\\Kinect20.dll",
        "C:\\Program Files (x86)\\Microsoft SDKs\\Kinect\\v2.0_1409\\Redist\\Kinect20.dll",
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

class KinectV2Device final : public KinectDevice {
public:
    explicit KinectV2Device(IKinectSensor* sensor) : sensor_(sensor) {}

    ~KinectV2Device() override {
        stopVideoRecording();
        SafeRelease(color_reader_);
        SafeRelease(depth_reader_);
        SafeRelease(infrared_reader_);
        if (sensor_) {
            sensor_->lpVtbl->Close(sensor_);
            SafeRelease(sensor_);
        }
    }

    bool initialize() {
        if (!sensor_) {
            return false;
        }

        HRESULT hr = sensor_->lpVtbl->Open(sensor_);
        if (FAILED(hr)) {
            std::cerr << "[Kinect v2] Failed to open sensor: " << HResultText(hr) << "\n";
            return false;
        }

        bool opened_any = false;

        IColorFrameSource* color_source = nullptr;
        hr = sensor_->lpVtbl->get_ColorFrameSource(sensor_, &color_source);
        if (SUCCEEDED(hr) && color_source) {
            hr = color_source->lpVtbl->OpenReader(color_source, &color_reader_);
            opened_any = opened_any || SUCCEEDED(hr);
        }
        SafeRelease(color_source);

        IDepthFrameSource* depth_source = nullptr;
        hr = sensor_->lpVtbl->get_DepthFrameSource(sensor_, &depth_source);
        if (SUCCEEDED(hr) && depth_source) {
            hr = depth_source->lpVtbl->OpenReader(depth_source, &depth_reader_);
            opened_any = opened_any || SUCCEEDED(hr);
        }
        SafeRelease(depth_source);

        IInfraredFrameSource* infrared_source = nullptr;
        hr = sensor_->lpVtbl->get_InfraredFrameSource(sensor_, &infrared_source);
        if (SUCCEEDED(hr) && infrared_source) {
            hr = infrared_source->lpVtbl->OpenReader(infrared_source, &infrared_reader_);
            opened_any = opened_any || SUCCEEDED(hr);
        }
        SafeRelease(infrared_source);

        if (!opened_any) {
            std::cerr << "[Kinect v2] Sensor opened, but no frame readers could be created.\n";
        }

        last_frame_.rgb_width = kColorWidth;
        last_frame_.rgb_height = kColorHeight;
        last_frame_.depth_width = kDepthWidth;
        last_frame_.depth_height = kDepthHeight;
        last_frame_.ir_width = kInfraredWidth;
        last_frame_.ir_height = kInfraredHeight;
        return opened_any;
    }

    void update() override {
        bool changed = false;
        changed = updateColorFrame() || changed;
        changed = updateDepthFrame() || changed;
        changed = updateInfraredFrame() || changed;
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
    bool setTilt(int) override { return false; }
    bool setLed(int) override { return false; }
    bool setManualExposure(int) override { return false; }
    bool setIrBrightness(int) override { return false; }
    bool supportsDepth() const override { return true; }
    bool supportsMotor() const override { return false; }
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
        if (!color_reader_) {
            return false;
        }

        IColorFrame* color_frame = nullptr;
        HRESULT hr = color_reader_->lpVtbl->AcquireLatestFrame(color_reader_, &color_frame);
        if (FAILED(hr) || !color_frame) {
            return false;
        }

        std::vector<std::uint8_t> bgra(static_cast<std::size_t>(kColorWidth * kColorHeight * 4));
        hr = color_frame->lpVtbl->CopyConvertedFrameDataToArray(
            color_frame,
            static_cast<UINT>(bgra.size()),
            bgra.data(),
            kColorImageFormatBgra);
        SafeRelease(color_frame);

        if (FAILED(hr)) {
            return false;
        }

        last_frame_.rgb_width = kColorWidth;
        last_frame_.rgb_height = kColorHeight;
        last_frame_.rgb.resize(static_cast<std::size_t>(kColorWidth * kColorHeight * 3));

        for (int y = 0; y < kColorHeight; ++y) {
            for (int x = 0; x < kColorWidth; ++x) {
                const int source_x = mirror_enabled_ ? (kColorWidth - 1 - x) : x;
                const std::size_t src = static_cast<std::size_t>(y * kColorWidth + source_x) * 4;
                const std::size_t dst = static_cast<std::size_t>(y * kColorWidth + x) * 3;
                last_frame_.rgb[dst + 0] = bgra[src + 2];
                last_frame_.rgb[dst + 1] = bgra[src + 1];
                last_frame_.rgb[dst + 2] = bgra[src + 0];
            }
        }

        return true;
    }

    bool updateDepthFrame() {
        if (!depth_reader_) {
            return false;
        }

        IDepthFrame* depth_frame = nullptr;
        HRESULT hr = depth_reader_->lpVtbl->AcquireLatestFrame(depth_reader_, &depth_frame);
        if (FAILED(hr) || !depth_frame) {
            return false;
        }

        last_frame_.depth_width = kDepthWidth;
        last_frame_.depth_height = kDepthHeight;
        last_frame_.depth.resize(static_cast<std::size_t>(kDepthWidth * kDepthHeight));
        hr = depth_frame->lpVtbl->CopyFrameDataToArray(
            depth_frame,
            static_cast<UINT>(last_frame_.depth.size()),
            last_frame_.depth.data());
        SafeRelease(depth_frame);
        return SUCCEEDED(hr);
    }

    bool updateInfraredFrame() {
        if (!infrared_reader_) {
            return false;
        }

        IInfraredFrame* infrared_frame = nullptr;
        HRESULT hr = infrared_reader_->lpVtbl->AcquireLatestFrame(infrared_reader_, &infrared_frame);
        if (FAILED(hr) || !infrared_frame) {
            return false;
        }

        std::vector<std::uint16_t> raw(static_cast<std::size_t>(kInfraredWidth * kInfraredHeight));
        hr = infrared_frame->lpVtbl->CopyFrameDataToArray(
            infrared_frame,
            static_cast<UINT>(raw.size()),
            raw.data());
        SafeRelease(infrared_frame);

        if (FAILED(hr)) {
            return false;
        }

        last_frame_.ir_width = kInfraredWidth;
        last_frame_.ir_height = kInfraredHeight;
        last_frame_.ir.resize(raw.size());
        for (std::size_t i = 0; i < raw.size(); ++i) {
            last_frame_.ir[i] = static_cast<std::uint8_t>(std::min<std::uint16_t>(raw[i] >> 8, 255));
        }
        return true;
    }

    IKinectSensor* sensor_ = nullptr;
    IColorFrameReader* color_reader_ = nullptr;
    IDepthFrameReader* depth_reader_ = nullptr;
    IInfraredFrameReader* infrared_reader_ = nullptr;
    FrameData last_frame_;
    bool has_new_frame_ = false;
    bool mirror_enabled_ = false;
    int recording_width_ = 0;
    int recording_height_ = 0;
    std::unique_ptr<VideoEncoder> video_encoder_;
    std::vector<std::uint8_t> argb_buffer_;
};

class KinectV2Backend final : public KinectBackend {
public:
    KinectV2Backend() {
        const HRESULT co_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        co_initialized_ = SUCCEEDED(co_hr);

        dll_ = TryLoadRuntime(&runtime_path_);
        if (!dll_) {
            detail_ = "Kinect20.dll was not found. Install Kinect for Windows Runtime 2.0 or SDK 2.0.";
            return;
        }

        get_default_sensor_ = reinterpret_cast<GetDefaultKinectSensorFn>(
            GetProcAddress(dll_, "GetDefaultKinectSensor"));
        if (!get_default_sensor_) {
            detail_ = "Kinect20.dll loaded but GetDefaultKinectSensor was not exported.";
            return;
        }

        detail_ = "Kinect v2 runtime loaded from " + runtime_path_;
    }

    ~KinectV2Backend() override {
        if (dll_) {
            FreeLibrary(dll_);
        }
        if (co_initialized_) {
            CoUninitialize();
        }
    }

    const char* name() const override { return "Kinect v2 SDK"; }

    ProbeResult probe() override {
        if (!get_default_sensor_) {
            return {false, detail_};
        }

        IKinectSensor* sensor = nullptr;
        const HRESULT hr = get_default_sensor_(&sensor);
        if (FAILED(hr) || !sensor) {
            return {true, detail_ + "; runtime available, no default sensor returned (" + HResultText(hr) + ")."};
        }

        BOOLEAN is_available = FALSE;
        const HRESULT available_hr = sensor->lpVtbl->get_IsAvailable(sensor, &is_available);
        SafeRelease(sensor);

        if (FAILED(available_hr)) {
            return {true, detail_ + "; sensor availability query failed (" + HResultText(available_hr) + ")."};
        }
        return {true, detail_ + (is_available ? "; sensor available." : "; no Kinect v2 sensor currently available.")};
    }

    std::vector<DeviceInfo> listDevices() override {
        std::vector<DeviceInfo> devices;
        if (!get_default_sensor_) {
            return devices;
        }

        IKinectSensor* sensor = nullptr;
        const HRESULT hr = get_default_sensor_(&sensor);
        if (FAILED(hr) || !sensor) {
            return devices;
        }

        BOOLEAN is_available = FALSE;
        sensor->lpVtbl->get_IsAvailable(sensor, &is_available);
        if (is_available) {
            WCHAR id_buffer[256] = {};
            std::string serial = "DefaultKinectV2";
            if (SUCCEEDED(sensor->lpVtbl->get_UniqueKinectId(sensor, 256, id_buffer))) {
                const std::string converted = WideToUtf8(id_buffer);
                if (!converted.empty()) {
                    serial = converted;
                }
            }
            devices.push_back({"v2_default", serial, KinectGeneration::kV2, "Kinect v2"});
        }
        SafeRelease(sensor);
        return devices;
    }

    std::unique_ptr<KinectDevice> openDevice(const std::string&) override {
        if (!get_default_sensor_) {
            return nullptr;
        }

        IKinectSensor* sensor = nullptr;
        const HRESULT hr = get_default_sensor_(&sensor);
        if (FAILED(hr) || !sensor) {
            std::cerr << "[Kinect v2] GetDefaultKinectSensor failed: " << HResultText(hr) << "\n";
            return nullptr;
        }

        auto device = std::make_unique<KinectV2Device>(sensor);
        if (!device->initialize()) {
            return nullptr;
        }
        return device;
    }

    KinectGeneration generation() const override { return KinectGeneration::kV2; }

private:
    HMODULE dll_ = nullptr;
    GetDefaultKinectSensorFn get_default_sensor_ = nullptr;
    bool co_initialized_ = false;
    std::string runtime_path_;
    std::string detail_;
};

} // namespace

std::unique_ptr<KinectBackend> CreateKinectV2Backend() {
    return std::make_unique<KinectV2Backend>();
}
