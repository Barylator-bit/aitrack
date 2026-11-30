#include "OCVCamera.h"

#include <cmath>
#include <cstring>
#include <iostream>


OCVCamera::OCVCamera(int width, int height, int fps, int index) :
	Camera(width, height, fps),
	size(0, 0),
	cap(),
	cam_index(index)
{
	CV_BACKEND = cv::CAP_DSHOW;
	if (!is_camera_available())
	{
		// Check again with Media foundation backend
		CV_BACKEND = cv::CAP_MSMF;
		if (!is_camera_available())
			throw std::runtime_error("No compatible camera found.");
	}
	is_valid = true;


	if (width < 0 || height < 0)
	{
		this->width = cam_native_width;
		this->height = cam_native_height;
	}

	if (fps < 30)
		this->fps = cam_native_fps;

	// (w oryginale było "exposure, gain = -1;", co ustawiało tylko gain)
	exposure = -1;
	gain = -1;
}

OCVCamera::~OCVCamera()
{
	stop_camera();
}

bool OCVCamera::is_camera_available()
{
	bool available = false;

	cap.open(cam_index, CV_BACKEND);
	available = cap.isOpened();
	if (available)
	{
		cv::Mat frame;
		cap.read(frame);
		if (frame.empty())
			return false;

		cam_native_width = (int)cap.get(cv::CAP_PROP_FRAME_WIDTH);
		cam_native_height = (int)cap.get(cv::CAP_PROP_FRAME_HEIGHT);
		cam_native_fps = std::max(30, (int)cap.get(cv::CAP_PROP_FPS));
		cap.release();
	}
	return available;
}

void OCVCamera::start_camera()
{
	cap.open(cam_index, CV_BACKEND);
	if (!cap.isOpened())
	{
		throw std::runtime_error("No compatible camera found.");
	}

	// Force its properties each time we start the camera
	// because if we force them with the device switched off
	// bugs will occur (tiling, for example).
	cap.set(cv::CAP_PROP_FRAME_WIDTH, this->width);
	cap.set(cv::CAP_PROP_FRAME_HEIGHT, this->height);
	cap.set(cv::CAP_PROP_FPS, this->fps);

	// Ekspozycja: program NIE wysyła już żadnych wartości ekspozycji do kamery
	// (każda kamera ma inny zakres, a sterownik zapamiętuje ustawienie także po zamknięciu programu).
	// Zamiast tego, gdy "Custom brightness" jest zaznaczone, przy pierwszym starcie śledzenia
	// w danym uruchomieniu programu otwieramy natywne okno ustawień sterownika kamery.
	// Tam użytkownik ustawia ekspozycję/jasność suwakami samej kamery i może zaznaczyć "Auto".
	static bool settings_dialog_shown = false;
	if (exposure >= 0 && !settings_dialog_shown)
	{
		settings_dialog_shown = true;
		bool ok = cap.set(cv::CAP_PROP_SETTINGS, 1);
		std::cout << "[Camera] Driver settings dialog " << (ok ? "opened" : "NOT available for this backend") << std::endl;
	}

	std::cout << "[Camera] Backend: " << cap.getBackendName()
		<< "  size: " << cap.get(cv::CAP_PROP_FRAME_WIDTH) << "x" << cap.get(cv::CAP_PROP_FRAME_HEIGHT)
		<< "  fps (reported): " << cap.get(cv::CAP_PROP_FPS)
		<< "  exposure (reported): " << cap.get(cv::CAP_PROP_EXPOSURE)
		<< std::endl;
}

void OCVCamera::stop_camera()
{
	cap.release();
}

void OCVCamera::get_frame(uint8_t* buffer)
{
	cv::Mat frame;
	cap.read(frame);

	// Pusta klatka (np. chwilowy błąd sterownika) - zostawiamy poprzednią zawartość bufora.
	if (frame.empty())
		return;

	// Jeśli sterownik zignorował żądaną rozdzielczość, dopasuj klatkę do rozmiaru bufora,
	// zamiast pisać poza nim.
	if (frame.cols != this->width || frame.rows != this->height)
		cv::resize(frame, frame, cv::Size(this->width, this->height));

	cv::flip(frame, frame, 1);

	if (frame.isContinuous())
		std::memcpy(buffer, frame.data, (size_t)frame.cols * frame.rows * 3);
	else
		for (int r = 0; r < frame.rows; r++)
			std::memcpy(buffer + (size_t)r * frame.cols * 3, frame.ptr(r), (size_t)frame.cols * 3);
}

void OCVCamera::set_settings(CameraSettings& settings)
{
	this->width = settings.width > 0 ? settings.width : this->cam_native_width;
	this->height = settings.height > 0 ? settings.height : this->cam_native_height;
	this->fps = settings.fps >= 30 ? settings.fps : this->cam_native_fps;

	// Ekspozycja z GUI (suwak 0..254, albo -1 gdy "Custom brightness" odznaczone).
	// Stosowana w start_camera(). Gain na razie pomijamy (różne zakresy w różnych kamerach).
	this->exposure = (float)settings.exposure;
}

CameraSettings OCVCamera::get_settings()
{
	return CameraSettings();
}
