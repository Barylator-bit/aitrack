#pragma once
#include "CaptureOptions.h"

struct CameraSettings
{
	CaptureOptions capture;
    int exposure;
	int gain;
	int fps;
	int width;
	int height;

	CameraSettings();
	CameraSettings(const CameraSettings&) = default;
	~CameraSettings();
};

