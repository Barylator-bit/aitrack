#include "OCVCamera.h"
#include "LightCorrection.h"
#include "../tracker/TrackerFactory.h"
#include <cstring>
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
    for (int mode : {0,1,2}) {
        LightCorrection light;
        cv::Mat dark(120,160,CV_8UC3,cv::Scalar::all(24));
        light.apply(dark,mode);
        double mean=cv::mean(dark)[0];
        if (mode ? (mean<45 || mean>=210) : mean!=24) return false;
        LightCorrection daylight;
        cv::Mat bright(120,160,CV_8UC3,cv::Scalar::all(160));
        daylight.apply(bright,mode);
        if (cv::mean(bright)[0]!=160 || daylight.gamma!=1) return false;
        for (int i=0;i<30;++i) {
            bright.setTo(cv::Scalar::all(160));
            light.apply(bright,mode);
        }
        if (light.gamma!=1) return false;
    }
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
        const bool faceTest=argc==18;
        if (argc!=3 && argc!=10 && !faceTest) return 2;
        if (std::strcmp(argv[1],"--synthetic-camera-test")==0 && !faceTest) return 2;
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
        std::unique_ptr<TrackerWrapper> tracker;
        std::unique_ptr<IFilter> filter;
        LightCorrection light;
        FaceData d{};
        if (faceTest) {
            s.capture.light=std::stoi(argv[10]);
            int model=std::stoi(argv[11]), threads=std::stoi(argv[12]), interval=std::stoi(argv[13]);
            int stabilize=std::stoi(argv[14]);
            float distance=std::stof(argv[15]), fov=std::stof(argv[16]), scale=std::stof(argv[17]);
            if (!s.capture.valid() || model<0 || model>3 || threads<1 || threads>64 ||
                interval<1 || interval>8 || !(distance>0 && distance<=5) ||
                !(fov>=10 && fov<=179) || !(scale>=.5f && scale<=2)) return 2;
            TrackerFactory factory("./models/");
            tracker=factory.buildTracker(s.width,s.height,distance,fov,factory.get_type(model),scale,1,1,threads);
            if (!tracker || !tracker->is_valid()) throw std::runtime_error("Tracker unavailable. Check models.");
            tracker->set_interval(interval);
            if (stabilize) filter=std::make_unique<EAFilter>(132);
            std::cout << "INFO model=" << model << " threads=" << threads << " ROI=" << interval
                      << " light=" << s.capture.light << std::endl;
        }
        const bool simulate=faceTest && std::strcmp(argv[1],"--synthetic-camera-test")==0;
        OCVCamera camera(s.width,s.height,s.fps,index,false);
        camera.set_settings(s);
        std::vector<uint8_t> pixels(size_t(s.width)*s.height*3);
        if (!simulate) camera.start_camera();
        cv::Mat image(s.height,s.width,CV_8UC3,pixels.data());
        int faces=0,poses=0;
        std::vector<double> timings;
        double luma=0, gammaSum=0;
        bool hadPose=false;
        auto lastPose=CamClock::now();
        const auto begin=CamClock::now();
        auto last=begin;
        std::vector<double> gaps;
        int missed=0;
        bool warm=false;
        while (simulate ? gaps.size()<8 : CamClock::now()-begin < std::chrono::seconds(6)) {
            if (simulate) image.setTo(cv::Scalar::all(20));
            else if (!camera.get_frame(pixels.data())) {
                ++missed;
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
                continue;
            }
            const auto now=CamClock::now();
            if (warm) gaps.push_back(std::chrono::duration<double,std::milli>(now-last).count());
            if (tracker) {
                light.apply(image,s.capture.light);
                tracker->predict(image,d,filter);
                const auto done=CamClock::now();
                const bool valid=d.face_detected && d.pose_valid;
                if (valid) { lastPose=done; hadPose=true; }
                else if (hadPose && done-lastPose>std::chrono::seconds(1)) {
                    tracker->reset_state(); hadPose=false;
                }
                if (warm) {
                    if (d.face_detected) ++faces;
                    if (valid) {
                        ++poses;
                        timings.push_back(std::chrono::duration<double,std::milli>(done-now).count());
                    }
                    luma+=light.brightness;
                    gammaSum+=light.gamma;
                }
            }
            if (simulate || now-begin>=std::chrono::seconds(2)) warm=true;
            last=now;
        }
        std::cout << "INFO " << camera.capture_info() << std::endl;
        camera.stop_camera();
        if (gaps.size()<3) throw std::runtime_error("Too few frames");
        std::sort(gaps.begin(),gaps.end());
        std::cout << "RESULT " << fpsFromGaps(gaps) << " " << gaps[(95*gaps.size()-1)/100]
                  << " " << missed;
        if (tracker) {
            std::sort(timings.begin(),timings.end());
            const double p95=timings.empty() ? -1 : timings[(95*timings.size()-1)/100];
            std::cout << " " << faces << " " << poses << " " << gaps.size() << " " << p95
                      << " " << luma/gaps.size() << " " << gammaSum/gaps.size();
        }
        std::cout << std::endl;
        return 0;
    } catch (const std::exception& e) {
        std::cout << "ERROR " << e.what() << std::endl;
        return 1;
    }
}
