#include "OCVCamera.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <sstream>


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


OCVCamera::OCVCamera(int width, int height, int fps, int index, bool probe) :
	Camera(width, height, fps),
	size(0, 0),
	cap(),
	cam_index(index)
{
	const std::string mode = get_cam_mode();
	const bool prefer_msmf = (mode.rfind("msmf", 0) == 0);

	CV_BACKEND = prefer_msmf ? cv::CAP_MSMF : cv::CAP_DSHOW;
	if (!probe) {
        defaultBackend = CV_BACKEND;
        cam_native_width=width; cam_native_height=height; cam_native_fps=fps;
        return;
    }
    if (!is_camera_available())
	{
		// Spróbuj drugiego backendu
		CV_BACKEND = prefer_msmf ? cv::CAP_DSHOW : cv::CAP_MSMF;
		if (!is_camera_available())
			throw std::runtime_error("No compatible camera found.");
	}
	defaultBackend = CV_BACKEND;
    is_valid = true;


	if (width < 0 || height < 0)
	{
		this->width = cam_native_width;
		this->height = cam_native_height;
	}

    if (fps <= 0) this->fps = cam_native_fps;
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
		cam_native_fps = cvRound(cap.get(cv::CAP_PROP_FPS));
        if (cam_native_fps <= 0) cam_native_fps = 30; // fallback only for unknown rate
		cap.release();
	}
	return available;
}

void OCVCamera::start_camera()
{
    if (!options.valid()) throw std::runtime_error("Invalid capture settings");
    size_mismatch_reported = false;
    CV_BACKEND = options.backend==1 ? cv::CAP_DSHOW :
                 options.backend==2 ? cv::CAP_MSMF : defaultBackend;
    if (CV_BACKEND==cv::CAP_MSMF && (options.format==1 || options.format==2)) {
        native.reset(new NativeVideo(cam_index));
        info = native->start(width,height,fps,options);
        return;
    }
    cap.open(cam_index,CV_BACKEND);
    if (!cap.isOpened()) throw std::runtime_error("Cannot open selected camera backend");
    CaptureOptions req=options;
    if (!req.format && !req.backend && get_cam_mode().find("mjpg")!=std::string::npos) req.format=3;
    const char* f=req.name();
    const int code=req.format ? cv::VideoWriter::fourcc(f[0],f[1],f[2],f[3]) : 0;
    if (code) cap.set(cv::CAP_PROP_FOURCC,code);
    cap.set(cv::CAP_PROP_FRAME_WIDTH,width);
    cap.set(cv::CAP_PROP_FRAME_HEIGHT,height);
    cap.set(cv::CAP_PROP_FPS,fps);
    std::ostringstream s;
    const int actual=int(cap.get(cv::CAP_PROP_FOURCC));
    std::string format(4,'?');
    for (int i=0;i<4;i++) {
        const int c=(actual>>(8*i))&255;
        if (c>=32 && c<127) format[i]=char(c);
    }
    double w=cap.get(cv::CAP_PROP_FRAME_WIDTH), h=cap.get(cv::CAP_PROP_FRAME_HEIGHT);
    double rate=cap.get(cv::CAP_PROP_FPS);
    s << cap.getBackendName() << " requested " << f << " " << width << "x" << height << "@" << fps
      << " reported " << format << " " << w << "x" << h << "@" << rate;
    if (w!=width || h!=height || std::abs(rate-fps)>.51 || (code && actual!=code))
        s << " MISMATCH/UNKNOWN";
    if (options.exposureMode) {
        bool ok=cap.set(cv::CAP_PROP_AUTO_EXPOSURE,options.exposureMode==1 ? 1.0 : 0.0);
        if (options.exposureMode==2)
            ok=cap.set(cv::CAP_PROP_EXPOSURE,options.exposureValue);
        s << (ok ? " exposure request accepted" : " exposure REJECTED");
    }
    s << " exposure readback=" << cap.get(cv::CAP_PROP_EXPOSURE);
    info=s.str();
}

void OCVCamera::stop_camera()
{
    native.reset();
    cap.release();
}

bool OCVCamera::get_frame(uint8_t* buffer)
{
    if (native) return native->read(buffer);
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
            info += " delivered " + std::to_string(frame.cols) + "x" + std::to_string(frame.rows) + " RESIZED";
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
	this->fps = settings.fps > 0 ? settings.fps : this->cam_native_fps;

    options=settings.capture;
}

CameraSettings OCVCamera::get_settings()
{
	return CameraSettings();
}
