#ifndef BACKEND_H
#define BACKEND_H

#include <cstdint>
#include <string>
#include <vector>
#include <memory>
#include <chrono>

class KinectDevice;

enum class KinectGeneration { kV1, kV2 };

struct DeviceInfo {
    std::string id;
    std::string serial;
    KinectGeneration generation;
    std::string name;
};

struct ProbeResult {
    bool available;
    std::string detail;
};

struct FrameData {
    int width = 0;
    int height = 0;
    int rgb_width = 0;
    int rgb_height = 0;
    int ir_width = 0;
    int ir_height = 0;
    int depth_width = 0;
    int depth_height = 0;
    std::vector<uint8_t> rgb;
    std::vector<uint8_t> ir;
    std::vector<uint16_t> depth;
};

class KinectBackend {
public:
    virtual ~KinectBackend() = default;
    virtual const char* name() const = 0;
    virtual ProbeResult probe() = 0;
    virtual std::vector<DeviceInfo> listDevices() = 0;
    virtual std::unique_ptr<KinectDevice> openDevice(const std::string& id) = 0;
    virtual KinectGeneration generation() const = 0;
};

class KinectDevice {
public:
    virtual ~KinectDevice() = default;
    virtual void update() {}
    virtual bool getFrame(FrameData& frame) = 0;
    virtual bool setMirror(bool enable) = 0;
    virtual bool setAutoExposure(bool enable) = 0;
    virtual bool setAutoWhiteBalance(bool enable) = 0;
    virtual bool setNearMode(bool enable) = 0;
    virtual bool setTilt(int angle) = 0;
    virtual bool setLed(int mode) = 0;
    virtual bool setManualExposure(int us) = 0;
    virtual bool setIrBrightness(int level) = 0;
    virtual bool supportsDepth() const = 0;
    virtual bool supportsMotor() const = 0;
    virtual bool supportsAudioInput() const = 0;
    virtual bool supportsLed() const = 0;
    virtual bool canApplyImageControls() const = 0;
    virtual float getAudioLevel() = 0;
    virtual bool setAudioEnabled(bool enable) = 0;
    
    virtual bool exportFrame(const std::string& path, const FrameData& frame) = 0;
    virtual bool supportsVideoEncoding() const = 0;
    virtual bool startVideoRecording(const std::string& path, int width, int height) = 0;
    virtual bool appendVideoFrame(const FrameData& frame) = 0;
    virtual bool stopVideoRecording() = 0;
};

std::unique_ptr<KinectBackend> CreateKinectV1Backend();
std::unique_ptr<KinectBackend> CreateKinectV2Backend();

#endif // BACKEND_H
