#pragma once

#include <cstdint>
#include "CameraSettings.h"

class Camera
{
public:
	int width, height, fps;
	bool is_valid = false;

	virtual ~Camera() = default;
    virtual int device_index() const { return -1; }
    virtual std::string capture_info() const { return "Special camera"; }
    virtual void start_camera() = 0;
	virtual void stop_camera() = 0;
	/**
	* Copies the next frame (BGR, width x height x 3 bytes) into buffer.
	* @returns true only if a new, valid frame was written. On false the buffer
	*          content is undefined and must not be processed.
	*/
	virtual bool get_frame(uint8_t* buffer) = 0;
	virtual void set_settings(CameraSettings& settings) = 0;
	virtual CameraSettings get_settings() = 0;

	Camera(int width, int height, int fps) {
		this->width = width;
		this->height = height;
		this->fps = fps;
	}
};