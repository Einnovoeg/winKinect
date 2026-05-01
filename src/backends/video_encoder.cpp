#include "video_encoder.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wmcodecdsp.h>
#include <codecapi.h>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mf.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "wmcodecdsp.lib")

static bool gMFInitialized = false;

static void EnsureMFInitialized() {
    if (!gMFInitialized) {
        HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
        if (SUCCEEDED(hr)) {
            gMFInitialized = true;
        }
    }
}

VideoEncoder::VideoEncoder() {
    EnsureMFInitialized();
}

VideoEncoder::~VideoEncoder() {
    finalize();
}

bool VideoEncoder::initialize(int width, int height, const std::wstring& outputPath) {
    if (initialized_) {
        return false;
    }

    width_ = (width + 1) & ~1;
    height_ = (height + 1) & ~1;
    outputPath_ = outputPath;

    if (!createSinkWriter()) {
        return false;
    }

    initialized_ = true;
    frameCount_ = 0;
    firstFrame_ = true;
    return true;
}

bool VideoEncoder::createSinkWriter() {
    IMFMediaType* videoType = nullptr;
    IMFMediaType* inputType = nullptr;

    HRESULT hr = MFCreateSinkWriterFromURL(outputPath_.c_str(), nullptr, nullptr, &sinkWriter_);
    if (FAILED(hr)) {
        return false;
    }

    hr = MFCreateMediaType(&videoType);
    if (FAILED(hr)) {
        return false;
    }
    hr = videoType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    hr = videoType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    hr = videoType->SetUINT32(MF_MT_AVG_BITRATE, 5000000);
    hr = videoType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    hr = MFSetAttributeSize(videoType, MF_MT_FRAME_SIZE, width_, height_);
    hr = MFSetAttributeRatio(videoType, MF_MT_FRAME_RATE, 30, 1);
    hr = MFSetAttributeRatio(videoType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

    hr = sinkWriter_->AddStream(videoType, &videoStreamIndex_);

    hr = MFCreateMediaType(&inputType);
    if (FAILED(hr)) {
        return false;
    }
    hr = inputType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    hr = inputType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    hr = inputType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    hr = MFSetAttributeSize(inputType, MF_MT_FRAME_SIZE, width_, height_);
    hr = MFSetAttributeRatio(inputType, MF_MT_FRAME_RATE, 30, 1);
    hr = MFSetAttributeRatio(inputType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

    hr = sinkWriter_->SetInputMediaType(videoStreamIndex_, inputType, nullptr);

    if (FAILED(hr)) {
        return false;
    }

    hr = sinkWriter_->BeginWriting();
    if (FAILED(hr)) {
        return false;
    }

    if (videoType) videoType->Release();
    if (inputType) inputType->Release();
    return true;
}

bool VideoEncoder::addFrame(const std::vector<uint8_t>& rgbData, int width, int height) {
    if (!initialized_ || sinkWriter_ == nullptr) {
        return false;
    }

    if (width != width_ || height != height_) {
        return false;
    }

    IMFSample* sample = nullptr;
    IMFMediaBuffer* buffer = nullptr;

    const DWORD bufferSize = width_ * height_ * 4;

    HRESULT hr = MFCreateSample(&sample);
    if (FAILED(hr)) {
        return false;
    }

    hr = MFCreateMemoryBuffer(bufferSize, &buffer);
    if (FAILED(hr)) {
        sample->Release();
        return false;
    }

    BYTE* data = nullptr;
    hr = buffer->Lock(&data, nullptr, nullptr);
    if (FAILED(hr)) {
        buffer->Release();
        sample->Release();
        return false;
    }

    std::memcpy(data, rgbData.data(), bufferSize);
    buffer->Unlock();

    buffer->SetCurrentLength(bufferSize);
    sample->AddBuffer(buffer);

    if (firstFrame_) {
        sample->SetSampleTime(0);
        firstFrame_ = false;
    } else {
        LONGLONG time = (frameCount_ * 10000000LL) / 30;
        sample->SetSampleTime(time);
    }
    sample->SetSampleDuration(333333);

    hr = sinkWriter_->WriteSample(videoStreamIndex_, sample);

    buffer->Release();
    sample->Release();

    if (FAILED(hr)) {
        return false;
    }

    frameCount_++;
    return true;
}

bool VideoEncoder::finalize() {
    if (!initialized_) {
        return true;
    }

    if (sinkWriter_ != nullptr) {
        sinkWriter_->Finalize();
        sinkWriter_->Release();
        sinkWriter_ = nullptr;
    }

    initialized_ = false;
    return true;
}