#ifndef VIDEO_ENCODER_H
#define VIDEO_ENCODER_H

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wmcodecdsp.h>
#include <string>
#include <vector>
#include <cstdint>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mf.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "wmcodecdsp.lib")

class VideoEncoder {
public:
    VideoEncoder();
    ~VideoEncoder();

    bool initialize(int width, int height, const std::wstring& outputPath);
    bool addFrame(const std::vector<uint8_t>& rgbData, int width, int height);
    bool finalize();

    bool isInitialized() const { return initialized_; }

private:
    bool initialized_ = false;
    int width_ = 0;
    int height_ = 0;
    std::wstring outputPath_;

    IMFSinkWriter* sinkWriter_ = nullptr;
    DWORD videoStreamIndex_ = 0;
    int frameCount_ = 0;
    bool firstFrame_ = true;

    bool createSinkWriter();
    bool writeFrame(const std::vector<uint8_t>& rgbData);
};

#endif // VIDEO_ENCODER_H