#ifndef VIRTUAL_CAMERA_H
#define VIRTUAL_CAMERA_H

#include <string>
#include <vector>
#include <cstdint>

class VirtualCamera {
public:
    VirtualCamera();
    ~VirtualCamera();

    bool isAvailable() const { return available_; }
    bool startPublishing(const std::vector<uint8_t>& rgbData, int width, int height);
    bool stopPublishing();
    bool publishFrame(const std::vector<uint8_t>& rgbData, int width, int height);
    
    const char* lastError() const { return errorMessage_.c_str(); }

private:
    bool available_ = false;
    bool publishing_ = false;
    int width_ = 0;
    int height_ = 0;
    std::string errorMessage_;
};

class VirtualMicrophone {
public:
    VirtualMicrophone();
    ~VirtualMicrophone();

    bool isAvailable() const { return available_; }
    bool startPublishing();
    bool stopPublishing();
    
    const char* lastError() const { return errorMessage_.c_str(); }

private:
    bool available_ = false;
    bool publishing_ = false;
    std::string errorMessage_;
};

#endif // VIRTUAL_CAMERA_H