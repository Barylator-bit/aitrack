#pragma once
#include "CaptureOptions.h"
#include <memory>
#include <cstdint>

class NativeVideo {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    explicit NativeVideo(int index);
    ~NativeVideo();
    void list();
    std::string start(int width,int height,int fps,CaptureOptions options);
    bool read(uint8_t* output);
};
