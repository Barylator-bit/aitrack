#include "OCVCamera.h"
#include <iostream>
#include <chrono>
#include <thread>
#include <algorithm>
#include <cmath>

using CamClock=std::chrono::steady_clock;
namespace {
double fpsFromGaps(const std::vector<double>& gaps) {
    double ms=0;
    for (double t:gaps) ms+=t;
    return ms>0 ? 1000.*gaps.size()/ms : 0;
}
}
bool cameraMathTest() {
    CaptureOptions options;
    if (!options.valid() || fpsFromGaps({})!=0) return false;
    options.format=99;
    if (options.valid()) return false;
    for (int n : {15,30,60}) {
        std::vector<double> gaps(n,1000./n);
        if (std::abs(fpsFromGaps(gaps)-n)>1e-6) return false;
    }
    return true;
}
int cameraCommand(int argc,char** argv) {
    try {
        if (argc!=3 && argc!=10) return 2;
        const int index=std::stoi(argv[2]);
        if (index<0 || index>4) return 2;
        if (argc==3) {
            NativeVideo device(index);
            device.list();
            return 0;
        }
        CameraSettings s;
        s.width=std::stoi(argv[3]); s.height=std::stoi(argv[4]); s.fps=std::stoi(argv[5]);
        s.capture.backend=std::stoi(argv[6]); s.capture.format=std::stoi(argv[7]);
        s.capture.exposureMode=std::stoi(argv[8]); s.capture.exposureValue=std::stoi(argv[9]);
        if (!s.capture.valid() || s.width<1 || s.width>7680 || s.height<1 ||
            s.height>4320 || s.fps<1 || s.fps>240) return 2;
        OCVCamera camera(s.width,s.height,s.fps,index,false);
        camera.set_settings(s);
        std::vector<uint8_t> pixels(size_t(s.width)*s.height*3);
        camera.start_camera();
        const auto begin=CamClock::now();
        auto last=begin;
        std::vector<double> gaps;
        int missed=0;
        bool warm=false;
        while (CamClock::now()-begin < std::chrono::seconds(6)) {
            if (!camera.get_frame(pixels.data())) {
                ++missed;
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
                continue;
            }
            const auto now=CamClock::now();
            if (warm) gaps.push_back(std::chrono::duration<double,std::milli>(now-last).count());
            if (now-begin>=std::chrono::seconds(2)) warm=true;
            last=now;
        }
        std::cout << "INFO " << camera.capture_info() << std::endl;
        camera.stop_camera();
        if (gaps.size()<3) throw std::runtime_error("Too few frames");
        std::sort(gaps.begin(),gaps.end());
        std::cout << "RESULT " << fpsFromGaps(gaps) << " " << gaps[(95*gaps.size()-1)/100]
                  << " " << missed << std::endl;
        return 0;
    } catch (const std::exception& e) {
        std::cout << "ERROR " << e.what() << std::endl;
        return 1;
    }
}
