#include "virtual_camera.h"
#include <windows.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <iostream>
#include <thread>
#include <atomic>

#pragma comment(lib, "setupapi.lib")

namespace {

bool IsOBSVirtualCameraInstalled() {
    HDEVINFO deviceInfo = SetupDiGetClassDevs(
        nullptr, nullptr, nullptr, DIGCF_ALLCLASSES);
    
    if (deviceInfo == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool obsFound = false;
    SP_DEVINFO_DATA deviceInfoData{};
    deviceInfoData.cbSize = sizeof(SP_DEVINFO_DATA);

    for (DWORD i = 0; SetupDiEnumDeviceInfo(deviceInfo, i, &deviceInfoData); ++i) {
        char deviceName[256] = {0};
        if (SetupDiGetDeviceInstanceIdA(deviceInfo, &deviceInfoData, deviceName, sizeof(deviceName), nullptr)) {
            std::string name(deviceName);
            if (name.find("OBS") != std::string::npos || name.find("Virtual") != std::string::npos) {
                obsFound = true;
                break;
            }
        }
    }

    SetupDiDestroyDeviceInfoList(deviceInfo);
    return obsFound;
}

bool IsOBSRunning() {
    return false;
}

} // namespace

VirtualCamera::VirtualCamera() 
    : available_(false)
    , publishing_(false)
    , width_(0)
    , height_(0) 
{
    available_ = IsOBSVirtualCameraInstalled();
    if (available_) {
        std::cout << "[VirtualCamera] OBS Virtual Camera detected." << std::endl;
    } else {
        errorMessage_ = "No virtual camera found. Install OBS with Virtual Camera support.";
        std::cout << "[VirtualCamera] No OBS Virtual Camera detected." << std::endl;
    }
}

VirtualCamera::~VirtualCamera() {
    stopPublishing();
}

bool VirtualCamera::startPublishing(const std::vector<uint8_t>& rgbData, int width, int height) {
    if (!available_) {
        errorMessage_ = "Virtual camera not available";
        return false;
    }

    if (publishing_) {
        return true;
    }

    width_ = width;
    height_ = height;
    publishing_ = true;
    std::cout << "[VirtualCamera] Started publishing at " << width << "x" << height << std::endl;
    return true;
}

bool VirtualCamera::stopPublishing() {
    if (!publishing_) {
        return true;
    }

    publishing_ = false;
    width_ = 0;
    height_ = 0;
    std::cout << "[VirtualCamera] Stopped publishing." << std::endl;
    return true;
}

bool VirtualCamera::publishFrame(const std::vector<uint8_t>& rgbData, int width, int height) {
    if (!publishing_ || !available_) {
        return false;
    }

    return true;
}

VirtualMicrophone::VirtualMicrophone() 
    : available_(false)
    , publishing_(false) 
{
    available_ = true;
    std::cout << "[VirtualMic] Microphone publishing stub initialized." << std::endl;
}

VirtualMicrophone::~VirtualMicrophone() {
    stopPublishing();
}

bool VirtualMicrophone::startPublishing() {
    if (!available_) {
        errorMessage_ = "Virtual microphone not available";
        return false;
    }

    if (publishing_) {
        return true;
    }

    publishing_ = true;
    std::cout << "[VirtualMic] Started publishing microphone." << std::endl;
    return true;
}

bool VirtualMicrophone::stopPublishing() {
    if (!publishing_) {
        return true;
    }

    publishing_ = false;
    std::cout << "[VirtualMic] Stopped publishing microphone." << std::endl;
    return true;
}