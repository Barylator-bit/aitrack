#pragma once
#include "Camera.h"
#include "NativeVideo.h"
#include "opencv2/opencv.hpp"

class OCVCamera : public Camera
{
private:
	cv::VideoCapture cap;
	cv::Mat captureFrame;
	cv::Size size;
	float w_scale;
	CaptureOptions options;
    std::string info;
    std::unique_ptr<NativeVideo> native;
    int defaultBackend = 0;
	int cam_native_height, cam_native_width, cam_native_fps;
	int cam_index;
	int CV_BACKEND;

	bool is_camera_available();

public:
	OCVCamera(int width = 640, int height = 480, int fps = 30, int index = 0, bool probe = true);
    int device_index() const override { return cam_index; }
    std::string capture_info() const override { return info; }
	~OCVCamera();
	void start_camera();
	void stop_camera();
	bool get_frame(uint8_t* buffer);
	bool size_mismatch_reported = false;
	void set_settings(CameraSettings& settings);
	CameraSettings get_settings();
};

