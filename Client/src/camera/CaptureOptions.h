#pragma once
#include <string>
#include <vector>

struct CaptureOptions {
    int light = 1; // 0 off, 1 adaptive gamma, 2 gamma + local luma contrast
    int backend = 0; // 0 legacy auto, 1 DirectShow, 2 Media Foundation
    int format = 0;  // 0 auto, 1 NV12, 2 YUY2, 3 MJPG
    int exposureMode = 0; // 0 leave alone, 1 auto, 2 manual
    int exposureValue = -6;
    bool valid() const {
        return light>=0 && light<=2 && backend >= 0 && backend <= 2 && format >= 0 && format <= 3 &&
            exposureMode >= 0 && exposureMode <= 2 && exposureValue >= -15 && exposureValue <= 0;
    }
    const char* name() const {
        static const char* names[] = {"Auto","NV12","YUY2","MJPG"};
        return valid() ? names[format] : "Invalid";
    }
};
