#include "OCVCamera.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>


// Tryb kamery do eksperymentów, wybierany zmienną środowiskową AITRACK_CAM
// (ustawianą w wierszu poleceń przed uruchomieniem: set AITRACK_CAM=msmf):
//   brak / "dshow" -> DirectShow, jak w oryginale (domyślnie)
//   "mjpg"         -> DirectShow + wymuszony format MJPG
//   "msmf"         -> Media Foundation (to samo API, którego używa aplikacja Kamera w Windows)
//   "msmf_mjpg"    -> Media Foundation + wymuszony format MJPG
static std::string get_cam_mode()
{
	const char* v = std::getenv("AITRACK_CAM");
	return v ? std::string(v) : std::string("dshow");
}


OCVCamera::OCVCamera(int width, int height, int fps, int index) :
	Camera(width, height, fps),
	size(0, 0),
	cap(),
	cam_index(index)
{
	const std::string mode = get_cam_mode();
	const bool prefer_msmf = (mode.rfind("msmf", 0) == 0);

	CV_BACKEND = prefer_msmf ? cv::CAP_MSMF : cv::CAP_DSHOW;
	if (!is_camera_available())
	{
		// Spróbuj drugiego backendu
		CV_BACKEND = prefer_msmf ? cv::CAP_DSHOW : cv::CAP_MSMF;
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
		// Media Foundation często zwraca kilka pustych klatek zaraz po otwarciu,
		// więc próbujemy kilka razy zanim uznamy kamerę za niedostępną.
		cv::Mat frame;
		for (int i = 0; i < 15 && frame.empty(); i++)
			cap.read(frame);
		if (frame.empty())
		{
			std::cout << "[Camera] Backend " << (CV_BACKEND == cv::CAP_MSMF ? "MSMF" : "DSHOW")
				<< " opened, but returned no frames" << std::endl;
			cap.release();
			return false;
		}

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
	size_mismatch_reported = false;

	// Wymuszenie MJPG (musi być przed ustawieniem rozdzielczości)
	const std::string mode = get_cam_mode();
	if (mode.find("mjpg") != std::string::npos)
	{
		bool ok = cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
		std::cout << "[Camera] MJPG requested: " << (ok ? "accepted" : "REJECTED") << std::endl;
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

	int fourcc = (int)cap.get(cv::CAP_PROP_FOURCC);
	char fourcc_str[5] = {
		(char)(fourcc & 0xFF), (char)((fourcc >> 8) & 0xFF),
		(char)((fourcc >> 16) & 0xFF), (char)((fourcc >> 24) & 0xFF), 0 };
	for (int i = 0; i < 4; i++)
		if (fourcc_str[i] < 32 || fourcc_str[i] > 126) fourcc_str[i] = '?';

	std::cout << "[Camera] Mode: " << mode << "  format: " << fourcc_str << std::endl;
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

bool OCVCamera::get_frame(uint8_t* buffer)
{
    cv::Mat& frame = captureFrame;
	bool ok = false;
	try
	{
		ok = cap.read(frame);
	}
	catch (const cv::Exception& ex)
	{
		std::cout << "[Camera] read failed: " << ex.what() << std::endl;
		ok = false;
	}

	// Brak nowej klatki (chwilowy błąd sterownika, kamera odłączona) - nic nie zapisujemy.
	if (!ok || frame.empty() || frame.depth() != CV_8U)
		return false;

	// Ujednolicenie formatu do 3-kanałowego BGR.
	if (frame.channels() == 1)
		cv::cvtColor(frame, frame, cv::COLOR_GRAY2BGR);
	else if (frame.channels() == 4)
		cv::cvtColor(frame, frame, cv::COLOR_BGRA2BGR);
	else if (frame.channels() != 3)
		return false;

	// Sterownik może zignorować żądaną rozdzielczość. Bufor i solver są ustawione na
	// width x height, więc dopasowujemy klatkę do tego rozmiaru (punkty twarzy i macierz
	// kamery solvera liczone są wtedy na tym samym obrazie).
	if (frame.cols != this->width || frame.rows != this->height)
	{
		if (!size_mismatch_reported)
		{
			size_mismatch_reported = true;
			std::cout << "[Camera] camera delivers " << frame.cols << "x" << frame.rows
				<< " instead of " << this->width << "x" << this->height << ", resizing" << std::endl;
		}
		cv::resize(frame, frame, cv::Size(this->width, this->height));
	}

	// Odbicie lustrzane prosto do bufora docelowego (bez dodatkowej kopii).
	// Nagłówek z jawnym stride = width * 3, więc wiersze bufora są ciągłe.
	cv::Mat out(this->height, this->width, CV_8UC3, buffer, (size_t)this->width * 3);
	cv::flip(frame, out, 1);
	return true;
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
