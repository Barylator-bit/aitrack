#include <chrono>
#include <condition_variable>
#include <omp.h>
#include <memory>
#include <string.h>
#include <algorithm>
#include <iterator>
#include <cstdlib>
#include <cstdio>
#include <QColor>

#include "presenter.h"
#include "../camera/LightCorrection.h"
#include "opencv2/opencv.hpp"

#include "../camera/CameraFactory.h"

#include "../version.h"

#include <QThread>
#include <qapplication.h>

Presenter::Presenter(IView& view, std::unique_ptr<TrackerFactory>&& t_factory, std::unique_ptr<ConfigMgr>&& conf_mgr)
{

	logger = spdlog::get("aitrack");

	this->tracker_factory = std::move(t_factory);
	this->conf_mgr = std::move(conf_mgr);
	state = this->conf_mgr->getConfig();

	this->view = &view;
    QObject::connect(&uiTick, &QTimer::timeout, &uiTick, [this]{ refresh_tracking(); });

	this->view->connect_presenter(this);

	this->paint = state.show_video_feed;
	this->filter = nullptr;

	// Init available model names to show in the GUI
	this->tracker_factory->get_model_names(state.model_names);

	CameraFactory camfactory;
	CameraSettings camera_settings = build_camera_params();
	logger->info("Searching for cameras...");
	try
	{
		all_cameras = camfactory.getCameras(camera_settings);
	}
	catch (const std::exception& ex)
	{
		logger->error("Error querying for cameras");
		logger->error(ex.what());
		throw std::runtime_error("Error querying cameras");
	}
	logger->info("Number of recognized cameras: {}", all_cameras.size());
    for (auto& camera : all_cameras) state.camera_indices.push_back(camera->device_index());

	if (all_cameras.size() == 0)
	{
		std::cout << "[ERROR] NO CAMERAS AVAILABLE" << std::endl;
		this->view->set_enabled(false);
		this->view->show_message("No cameras detected. Plug one and restart the program.", MSG_SEVERITY::CRITICAL);
		logger->info("No cameras were detected");
	}
	else
	{
		//Change the number of available cameras
		state.num_cameras_detected = (int)all_cameras.size();

		//Reset selected camera if saved camera is out of detected cameras' bounds
		if (state.selected_camera >= state.num_cameras_detected) {
			logger->info("Previously selected camera {} is no longer available, resetting.", state.selected_camera);
			state.selected_camera = 0;
			save_prefs(state);
			this->view->show_message("Previously selected camera is no longer available.\nPlease choose another camera in Configuration menu.", MSG_SEVERITY::NORMAL);
		}

		// Request sockets (UDP Sender) only if needed.
		std::string ip_str = state.ip;
		int port = state.port;
		init_sender(ip_str, port);

		// Build tracker
		init_tracker(state.selected_model);

		// Setup a filter to stabilize the recognized facial landmarks if needed.
		update_stabilizer(state);

		// Sync camera prefs between active camera and state.
		update_camera_params();

	}

	// Check if there was a problem initing tracker
	if (this->t == nullptr)
	{
		this->view->set_enabled(false);
		this->view->show_message("There was a problem initializing the tracker. Check the models folder and restart the program.", MSG_SEVERITY::CRITICAL);
	}
	else if (!this->t->is_valid())
	{
		// Start pozostaje zablokowany przez tracker_ready(); okno konfiguracji działa,
		// więc można wybrać inny model.
		this->view->show_message((this->t->error + "\nCheck the models folder or choose another model in Configuration.").c_str(), MSG_SEVERITY::CRITICAL);
	}

	// Sprawdzanie aktualizacji wyłączone w v1.0-alpha (kod UpdateChecker zostaje w projekcie,
	// żeby łatwo go przywrócić).
	state.autocheck_updates = false;

	sync_ui_inputs();
}

void Presenter::init_sender(std::string &ip, int port)
{
	state.ip = ip;
	state.port = port;

	// Adres i port, których faktycznie użyjemy (puste IP = ten komputer, zły port = 4242).
	std::string ip_str = ip;
	int port_dest = port;
	if (QString(ip_str.data()).simplified().replace(" ", "").size() < 2)
		ip_str = "127.0.0.1";

	if (port_dest <= 0 || port_dest > 65535)
		port_dest = 4242;

	// Ten sam adres i port, a gniazdo działa - zostawiamy istniejący nadajnik.
	// (W oryginale warunek był odwrócony: nadajnik NIE był odnawiany po zmianie adresu i portu.)
	if (this->udp_sender && this->udp_sender->valid &&
		this->udp_sender->ip == ip_str && this->udp_sender->port == port_dest)
		return;

	this->udp_sender = std::make_unique<UDPSender>(ip_str.data(), port_dest);

	if (this->udp_sender->valid)
		this->logger->info("UDP sender reinitialized. IP: {}  PORT: {}", ip_str, port_dest);
	else
		this->logger->error("UDP sender could not be created. IP: {}  PORT: {}", ip_str, port_dest);
}

void Presenter::init_tracker(int type)
{
	TRACKER_TYPE newtype = tracker_factory->get_type(type);

	TrackerGeometry g;
	g.camera = state.selected_camera;
    g.threads = state.onnx_set_num_threads ? state.onnx_num_threads : 1;
	g.width = all_cameras[state.selected_camera]->width;
	g.height = all_cameras[state.selected_camera]->height;
	g.fov = state.camera_fov;
	g.scale_x = state.head_scale_x;

	// Przebudowa przy zmianie modelu ORAZ przy zmianie geometrii (kamera, rozdzielczość,
	// FOV, skala głowy). W oryginale przy tym samym modelu zmieniała się tylko odległość,
	// a solver dalej liczył z macierzą kamery dla starej rozdzielczości i FOV.
	const bool geometry_changed =
		g.threads != built_geometry.threads || g.camera != built_geometry.camera || g.width != built_geometry.width ||
		g.height != built_geometry.height || g.fov != built_geometry.fov ||
		g.scale_x != built_geometry.scale_x;

	if (t == nullptr || newtype != t->get_type() || geometry_changed || !t->is_valid())
	{
		if (t != nullptr)
		{
			this->logger->info("Rebuilding tracker (model or camera geometry changed)");
			this->t.reset(nullptr);
		}
		else
			this->logger->info("Building Tracker with selected camera: {}", state.selected_camera);

		this->t = tracker_factory->buildTracker(g.width, g.height,
			(float)state.prior_distance,
			(float)g.fov,
			newtype,
			(float)g.scale_x,
			1,//state.head_scale_y,
			1, g.threads
		);
		built_geometry = g;

		if (!t->is_valid())
			this->logger->error("Tracker could not be built: {}", t->error);
		else
			this->logger->info("Tracker initialized. {}x{}, FOV {}, scale {}", g.width, g.height, g.fov, g.scale_x);
	}
	else
	{
		this->t->update_distance_param((float)(this->state.prior_distance));
	}
	state.selected_model = type;
}

bool Presenter::tracker_ready()
{
	if (t != nullptr && t->is_valid())
		return true;
	std::string msg = (t != nullptr && !t->error.empty()) ? t->error : std::string("The tracker is not initialized.");
	msg += "\nCheck the models folder or choose another model in Configuration.";
	this->view->show_message(msg.c_str(), MSG_SEVERITY::CRITICAL);
	return false;
}

void Presenter::run_loop()
{
    using Clock = std::chrono::steady_clock;
    const auto cam = all_cameras[state.selected_camera];
    const auto box = color_to_bgr(state.color_box, "#0A84FF");
    const auto good = color_to_bgr(state.color_points_ok, "#30D158");
    const auto bad = color_to_bgr(state.color_points_rejected, "#FFA500");
    const auto previewPeriod = std::chrono::microseconds(1000000 / state.preview_fps);
    // Producer, mailbox and consumer each own a different allocation.
    cv::Mat writing(cam->height, cam->width, CV_8UC3);
    cv::Mat latest(writing.size(), writing.type()), image(writing.size(), writing.type());
    cv::Mat rgb;
    std::mutex lock;
    std::condition_variable changed;
    bool pending = false;
    Clock::time_point captured;
    std::atomic<int> replaced{0}, missed{0};
    int incoming=0;
    Clock::time_point captureWindow{};
    double longestGap=0;
    logger->info("[Capture] camera={} target={}x{}@{} backend={} format={} exposureMode={} exposureValue={} model={} threads={} ROI={} preview={}",
        cam->device_index(),cam->width,cam->height,cam->fps,state.capture.backend,state.capture.name(),
        state.capture.exposureMode,state.capture.exposureValue,state.selected_model,
        state.onnx_set_num_threads ? state.onnx_num_threads : 1,state.detection_interval,state.preview_fps);
    logger->info("[Timing] camera-paced, light correction={}",state.capture.light);
    std::string cameraError;
    t->set_interval(state.detection_interval);
    std::thread capture([&] {
        // A camera that worked and then stalled is reopened for up to a minute.
        // One that never delivered a frame fails at once (wrong mode, in use).
        const auto giveUp = std::chrono::seconds(60);
        bool worked=false, recovering=false;
        auto lastGood = Clock::now();
        while (run) {
            std::string problem;
            try {
                cam->start_camera();
                auto last = Clock::now();
                bool first=true;
                while (run) {
                    if (!cam->get_frame(writing.data)) {
                        ++missed;
                        if (Clock::now() - last > std::chrono::seconds(3))
                            throw std::runtime_error("No camera frames for 3 seconds");
                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                        continue;
                    }
                    const auto now=Clock::now();
                    const double gap=worked ? std::chrono::duration<double,std::milli>(now-lastGood).count() : 0;
                    last=lastGood=now;
                    worked=true;
                    if (first) { logger->info("[Camera] {}",cam->capture_info()); first=false; }
                    if (recovering) { logger->info("[Camera] recovered after {:.1f} s",gap/1000); recovering=false; }
                    {
                        std::lock_guard<std::mutex> guard(lock);
                        if (captureWindow==Clock::time_point{}) captureWindow=now;
                        else ++incoming;
                        longestGap=(std::max)(longestGap,gap);
                        if (pending) ++replaced;
                        std::swap(writing, latest);
                        captured = last;
                        pending = true;
                    }
                    changed.notify_one();
                }
            } catch (const std::exception& e) { problem = e.what(); }
            catch (...) { problem = "Camera error"; }
            try { cam->stop_camera(); }
            catch (...) { logger->warn("[Camera] shutdown failed"); }
            if (!run) break;
            if (!worked || Clock::now()-lastGood > giveUp) { cameraError = problem; break; }
            logger->warn("[Camera] {}. Reopening the camera.",problem);
            recovering=true;
            { std::lock_guard<std::mutex> guard(displayLock); statusLine = "Camera stalled, reconnecting..."; }
            for (int i=0; i<20 && run; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        run = false;
        changed.notify_one();
    });
    try {
        FaceData d{};
        double packet[6]{};
        auto start = Clock::now(), previewDue = start, valid = start;
        Clock::time_point previousStamp{};
        bool resetNeeded = false, firstMeasurement=true, firstWindow=true;
        int frames = 0, faces = 0, accepted = 0, previews = 0, reprojCount = 0;
        double inference = 0, reproj = 0, worstReproj = 0;
        LightCorrection light;
        double brightness=0, gammaSum=0, correctionMs=0;
        std::vector<double> queueTimes;
        queueTimes.reserve(256);
        std::vector<double> latency;
        latency.reserve(256);
        const bool debug = std::getenv("AITRACK_DEBUG_FRAMES") != nullptr;
        while (run) {
            Clock::time_point stamp;
            {
                std::unique_lock<std::mutex> guard(lock);
                changed.wait_for(guard, std::chrono::milliseconds(50), [&]{ return pending || !run; });
                if (!run) break;
                if (!pending) continue;
                std::swap(image, latest);
                pending = false;
                stamp = captured;
            }
            const auto before = Clock::now();
            // After a camera stall the old face region and filter history are stale.
            if (previousStamp!=Clock::time_point{} && stamp-previousStamp > std::chrono::seconds(1)) {
                t->reset_state();
                resetNeeded = false;
            }
            previousStamp = stamp;
            if (firstMeasurement) {
                start=previewDue=stamp;
                firstMeasurement=false;
                // The first observation establishes the interval origin.
                
            }
            queueTimes.push_back(std::chrono::duration<double,std::milli>(before-stamp).count());
            light.apply(image,state.capture.light);
            brightness+=light.brightness;
            gammaSum+=light.gamma;
            const auto aiStart=Clock::now();
            correctionMs+=std::chrono::duration<double,std::milli>(aiStart-before).count();
            t->predict(image, d, filter);
            const auto after = Clock::now();
            if (!run) break;
            const bool ok = d.face_detected && d.pose_valid;
            if (ok) {
                valid = after;
                resetNeeded = true;
                update_tracking_data(d);
                send_data(packet);
                latency.push_back(std::chrono::duration<double, std::milli>(Clock::now()-stamp).count());
                ++accepted;
            } else if (resetNeeded && after-valid > std::chrono::seconds(1)) {
                t->reset_state();
                resetNeeded = false;
            }
            if (d.face_detected) {
                ++faces;
                const double err = t->get_last_reprojection_error();
                if (err >= 0) { reproj += err; ++reprojCount; worstReproj = (std::max)(worstReproj, err); }
            }
            const double ms = std::chrono::duration<double, std::milli>(after-aiStart).count();
            inference += ms;
            ++frames;
            if (debug) std::cout << "[Frame] tracking_ms=" << ms << " pose=" << ok << '\n';
            if (previewEnabled && stamp + previewPeriod/3 >= previewDue) {
                previewDue = (std::max)(previewDue+previewPeriod, stamp+previewPeriod*2/3);
                if (d.face_detected) paint_predictions(image, d, box, ok ? good : bad);
                cv::cvtColor(image, rgb, cv::COLOR_BGR2RGB);
                std::lock_guard<std::mutex> guard(displayLock);
                std::swap(rgb, displayFrame);
                displayReady = true;
                ++previews;
            }
            const double elapsed = std::chrono::duration<double>(after-start).count();
            if (elapsed >= 1.0) {
                std::sort(latency.begin(), latency.end());
                std::sort(queueTimes.begin(),queueTimes.end());
                double wait95=queueTimes[(95*queueTimes.size()-1)/100];
                double poseRate=accepted*(frames-(firstWindow?1.:0.))/frames/elapsed;
                const double p95 = latency.empty() ? -1 : latency[(95*latency.size()-1)/100];
                double cameraRate, maxGap;
                {
                    std::lock_guard<std::mutex> guard(lock);
                    const double window=std::chrono::duration<double>(captured-captureWindow).count();
                    cameraRate=window>0 ? incoming/window : 0;
                    captureWindow=captured; incoming=0; maxGap=longestGap; longestGap=0;
                }
                char stats[512], title[144];
                std::snprintf(title, sizeof(title), "Cam %.1f | Track %.1f FPS | Pose %.1f/s | AI %.2f ms | UDP p95 %.2f ms | rejected %d",
                              cameraRate, (frames-(firstWindow ? 1 : 0))/elapsed, poseRate, inference/frames, p95, faces-accepted);
                std::snprintf(stats, sizeof(stats), "[Stats] %s | face %d/%d, pose ok %d | reproj avg %.4f max %.4f | preview %.1f fps | missed %d | replaced %d | max gap %.1f ms | queue p95 %.2f ms | luma %.1f gamma %.2f correction %.2f ms",
                    title, faces, frames, accepted, reproj/(std::max)(1,reprojCount), worstReproj,
                    previews/elapsed, missed.exchange(0), replaced.exchange(0), maxGap, wait95, brightness/frames, gammaSum/frames, correctionMs/frames);
                std::cout << stats << std::endl;
                logger->info("{}", stats);
                { std::lock_guard<std::mutex> guard(displayLock); statusLine = title; }
                frames = faces = accepted = previews = reprojCount = 0;
                inference = reproj = worstReproj = 0;
                latency.clear();
                queueTimes.clear();
                brightness=gammaSum=correctionMs=0;
                firstWindow=false;
                start = after;
            }
            // The mailbox wait is the only pacer. A second software clock
            // can drift against the camera and periodically delay fresh poses.
        }
    } catch (const std::exception& e) { failure = e.what(); }
    catch (...) { failure = "Tracking failed"; }
    run = false;
    capture.join();
    if (failure.empty()) failure = cameraError;
    t->reset_state();
}

void Presenter::refresh_tracking()
{
    if (finished) {
        uiTick.stop();
        worker.join();
        displayFrame.release();
        displayReady = false;
        statusLine.clear();
        view->performance_status("");
        view->set_tracking_mode(false);
        if (!failure.empty()) {
            logger->error("Tracking stopped: {}", failure);
            view->show_message(failure.c_str(), MSG_SEVERITY::CRITICAL);
        }
        return;
    }
    previewEnabled = paint && view->wants_preview();
    cv::Mat frame;
    std::string status;
    {
        std::lock_guard<std::mutex> guard(displayLock);
        if (displayReady && previewEnabled) { std::swap(uiFrame, displayFrame); frame = uiFrame; }
        displayReady = false;
        status.swap(statusLine);
    }
    if (!status.empty()) view->performance_status(status);
    if (!frame.empty()) view->paint_video_frame(frame);
}

void Presenter::paint_predictions(cv::Mat& image, const FaceData& face_data, const cv::Scalar& color_bbox, const cv::Scalar& color_landmarks)
{
	// Paint landmarks
	for (int i = 0; i < 66; i++)
	{
		cv::Point p(face_data.landmark_coords[2 * i + 1], face_data.landmark_coords[2 * i]);
		cv::circle(image, p, 2, color_landmarks, 3);
	}
	cv::Point p1(face_data.face_coords[0], face_data.face_coords[1]);
	cv::Point p2(face_data.face_coords[2], face_data.face_coords[3]);
	cv::rectangle(image, p1, p2, color_bbox, 2);
}

void Presenter::update_tracking_data(FaceData& facedata)
{
	this->state.x = facedata.translation[1];
	this->state.y = facedata.translation[0];
	this->state.z = facedata.translation[2];
	this->state.yaw = facedata.rotation[1];   // Yaw
	this->state.pitch = facedata.rotation[0];   //Pitch
	this->state.roll = facedata.rotation[2];   //Roll
}

void Presenter::update_stabilizer(const ConfigData& data)
{
	// Right now, only enabling/disabling it is supported
	this->state.use_landmark_stab = data.use_landmark_stab;
	if (!state.use_landmark_stab)
	{
		this->filter.reset();
	}
	else
	{
		this->filter = std::make_unique<EAFilter>(66 * 2);
	}
	this->logger->info("Updated stabilizer.");
}

CameraSettings Presenter::build_camera_params()
{
	CameraSettings camera_settings;
	camera_settings.exposure = state.cam_exposure;
	camera_settings.gain = state.cam_gain;
	camera_settings.fps = state.video_fps;
    camera_settings.capture = state.capture;
	camera_settings.width = state.video_width;
	camera_settings.height = state.video_height;
	return camera_settings;
}

void Presenter::update_camera_params()
{
	this->logger->info("Updating camera parameters...");
	all_cameras[state.selected_camera]->set_settings(build_camera_params());

	// The camera can be using its default resolution so we must sync our state
	// to it. If we are using our custom resolution that wont be necessary.
	state.video_height = all_cameras[state.selected_camera]->height;
	state.video_width = all_cameras[state.selected_camera]->width;
	state.video_fps = all_cameras[state.selected_camera]->fps;
	this->logger->info("Updated camera parameters. {}x{}@{}", state.video_width, state.video_height, state.video_fps);
}

void Presenter::send_data(double* buffer_data)
{
	//Send data
	buffer_data[0] = state.x;
	buffer_data[1] = state.y;
	buffer_data[2] = state.z;
	buffer_data[3] = state.yaw;   // Yaw
	buffer_data[4] = state.pitch;   //Pitch
	buffer_data[5] = state.roll;   //Roll

	if (!udp_sender)
		return;

	static int failed_sends = 0;
	if (!udp_sender->send_data(buffer_data))
	{
		// Logujemy pierwszy błąd i potem co 300 kolejnych, żeby nie zapchać logu.
		if (failed_sends % 300 == 0)
			this->logger->error("UDP send failed (Winsock error {}), {} failures so far", udp_sender->last_error, failed_sends + 1);
		failed_sends++;
	}
}

void Presenter::toggle_tracking()
{
    if (calibrating) return;
    if (worker.joinable()) { run = false; return; }
    if (!tracker_ready()) return;
    failure.clear();
    previewEnabled = paint && view->wants_preview();
    run = true;
    finished = false;
    try {
        worker = std::thread([this] {
            try {
                if (state.onnx_set_num_threads) omp_set_num_threads(state.onnx_num_threads);
                run_loop();
            }
            catch (const std::exception& e) { failure = e.what(); }
            catch (...) { failure = "Cannot start tracking"; }
            run = false;
            finished = true;
        });
    } catch (const std::exception& e) {
        run = false;
        view->show_message(e.what(), MSG_SEVERITY::CRITICAL);
        return;
    }
    view->set_tracking_mode(true);
    uiTick.start(16);
}

void Presenter::save_prefs(const ConfigData& data)
{
	if (worker.joinable()) {
        // Only the preview checkbox remains editable during capture.
        paint = state.show_video_feed = data.show_video_feed;
        previewEnabled = paint && view->wants_preview();
        ConfigData saved = conf_mgr->getConfig();
        saved.model_names = state.model_names;
        saved.camera_indices = state.camera_indices;
        saved.num_cameras_detected = state.num_cameras_detected;
        saved.show_video_feed = paint;
        conf_mgr->updateConfig(saved);
        view->update_view_state(saved);
        return;
    }
    this->logger->info("Saving prefs");

	// Disable painting parts from the run loop if needed
	this->paint = data.show_video_feed;
	state.show_video_feed = data.show_video_feed;

	this->state.prior_distance = data.prior_distance;


	// Change stabilizer configuration. This will update the internal
	// program state.
	update_stabilizer(data);

	// Reset UDPSender this will also update the state member.
	std::string ip_str = data.ip;
	int port = data.port;
	init_sender(ip_str, port);

	state.onnx_num_threads = data.onnx_num_threads;
    state.onnx_set_num_threads = data.onnx_set_num_threads;
    state.detection_interval = data.detection_interval;
    state.preview_fps = data.preview_fps;
    if (data.selected_camera < 0 || data.selected_camera >= int(all_cameras.size())) return;
    state.capture = data.capture;
    state.selected_camera = data.selected_camera;
	state.cam_exposure = data.cam_exposure;
	state.cam_gain = data.cam_gain;
	state.camera_fov = data.camera_fov;
	state.video_fps = data.video_fps;
	state.video_height = data.video_height;
	state.video_width = data.video_width;
	state.autocheck_updates = data.autocheck_updates;
	state.tracking_shortcut_enabled = data.tracking_shortcut_enabled;
	state.color_box = data.color_box;
	state.color_points_ok = data.color_points_ok;
	state.color_points_rejected = data.color_points_rejected;

	update_camera_params();

	// Notify UI to enable/disable shortcut signals
	view->set_shortcuts(state.tracking_shortcut_enabled);

	// Rebuild tracker if needed. This also will take care of updating the
	// state/distance parameter
	init_tracker(data.selected_model);

	conf_mgr->updateConfig(state);
	sync_ui_inputs();
	this->logger->info("Prefs saved");
}

void Presenter::calibrate_face(IView& calibration_view)
{
	if (worker.joinable() || calibrating) return;
    calibrating = true;
    struct ResetFlag { bool& flag; ~ResetFlag() { flag = false; } } resetFlag{calibrating};
    std::cout << "Calibration" << std::endl;
	if (!tracker_ready())
	{
		calibration_view.set_visible(false);
		return;
	}
	FaceData d = FaceData();
	// Suma punktów twarzy z poprawnych klatek - kalibracja liczy z ich średniej,
	// a nie z jednej klatki.
	std::vector<double> lm_sum(66 * 2, 0.0);
	FaceData last_valid = FaceData();
	int valid_frames = 0;
	bool camera_error = false;

	auto cam = all_cameras[state.selected_camera];

	int video_frame_buff_size = cam->width * cam->height * 3;
	auto video_tex_pixels = std::make_unique<uint8_t[]>(video_frame_buff_size);

	const cv::Scalar color_box = color_to_bgr(state.color_box, "#0A84FF");
	const cv::Scalar color_points_ok = color_to_bgr(state.color_points_ok, "#30D158");

	this->logger->info("Starting calibration with camera {}", state.selected_camera);

	try
	{
		cam->start_camera();
		this->logger->info("Camera {} started capturing", state.selected_camera);
		t->set_interval(1);
        LightCorrection calibrationLight;
		auto calibration_start = std::chrono::steady_clock::now();

		// 10 klatek z kamery, najwyżej 5 sekund.
		int frames = 0;
		while (frames < 10 && std::chrono::steady_clock::now() - calibration_start < std::chrono::seconds(5))
		{
			if (!cam->get_frame(video_tex_pixels.get()))
			{
				QApplication::processEvents();
				QThread::msleep(10);
				continue;
			}
			frames++;
			cv::Mat mat(cam->height, cam->width, CV_8UC3, video_tex_pixels.get());

			calibrationLight.apply(mat,state.capture.light);
            t->predict(mat, d, this->filter);

			if (d.face_detected && d.pose_valid)
			{
				valid_frames++;
				for (int i = 0; i < 66 * 2; i++) lm_sum[i] += d.landmark_coords[i];
				for (int i = 0; i < 4; i++) last_valid.face_coords[i] = d.face_coords[i];
				last_valid.face_detected = true;
				last_valid.pose_valid = true;
			}

			cv::Mat preview = mat;
			if (d.face_detected)
				paint_predictions(preview, d, color_box, color_points_ok);

			cv::cvtColor(preview, preview, cv::COLOR_BGR2RGB);
			calibration_view.paint_video_frame(preview);

			QApplication::processEvents();
		}
		if (frames == 0)
			camera_error = true;
	}
	catch (std::exception& ex) {
		this->logger->error(ex.what());
		camera_error = true;
	}

	try
	{
		cam->stop_camera();
	}
	catch (std::exception& ex) {
		this->logger->error(ex.what());
	}
	this->logger->info("Stop camera {} capture", state.selected_camera);

	calibration_view.set_visible(false);

	if (camera_error)
	{
		this->logger->error("Calibration failed: no images from the camera.");
		view->show_message("Calibration failed: the camera did not deliver images.\nThe previous calibration is kept.", MSG_SEVERITY::CRITICAL);
		return;
	}
	const int min_valid_frames = 3;
	if (valid_frames < min_valid_frames)
	{
		this->logger->error("Calibration failed: no frame with a valid face pose.");
		view->show_message("Calibration failed: no face was found.\nSit straight, look at the camera and try again. The previous calibration is kept.", MSG_SEVERITY::CRITICAL);
		return;
	}

	for (int i = 0; i < 66 * 2; i++)
		last_valid.landmark_coords[i] = (float)(lm_sum[i] / valid_frames);

	t->calibrate(last_valid);
	t->reset_state();
	TrackerMetadata tmetadata = t->get_model_config();
	state.head_scale_x = tmetadata.head_width_scale;
	// Solver ma już nową skalę - nie przebudowujemy go z tego powodu w save_prefs.
	built_geometry.scale_x = state.head_scale_x;
	save_prefs(state);
	this->logger->info("Ended calibration ({} valid frames).", valid_frames);
	view->show_message("Calibration ended! Face scale saved!", MSG_SEVERITY::NORMAL);
}

// "#RRGGBB" -> kolor OpenCV (kolejność B, G, R). Niepoprawny zapis -> kolor zapasowy.
cv::Scalar Presenter::color_to_bgr(const std::string& hex, const char* fallback)
{
	QColor c(QString::fromStdString(hex));
	if (!c.isValid())
		c = QColor(fallback);
	return cv::Scalar(c.blue(), c.green(), c.red());
}

void Presenter::restore_defaults()
{
	if (worker.joinable() || calibrating) return;
    this->logger->info("Restoring factory settings");

	ConfigData d = ConfigData::getGenericConfig();
	// Dane o środowisku, nie ustawienia - zostają.
	d.model_names = state.model_names;
    d.camera_indices = state.camera_indices;
	d.num_cameras_detected = state.num_cameras_detected;
	// Sprawdzanie aktualizacji jest wyłączone w tej wersji.
	d.autocheck_updates = false;
	// Jawne wartości zamiast "auto" (-1 / puste), żeby pola w oknie pokazywały to, co działa.
	d.ip = "127.0.0.1";
	d.port = 4242;
	d.video_width = 640;
	d.video_height = 480;
	d.video_fps = 30;

	// Kalibracja twarzy wraca do modelu standardowego.
	// (save_prefs nie przepisuje skali, więc ustawiamy ją w stanie bezpośrednio;
	// zmiana skali wymusza przebudowę solvera w init_tracker.)
	state.head_scale_x = 1.0;

	save_prefs(d);
}

void Presenter::sync_ui_inputs()
{
	this->view->update_view_state(state);
}

Presenter::~Presenter() { close_program(); }

void Presenter::close_program()
{
    uiTick.stop();
    run = false;
    if (!worker.joinable()) return;
    // A driver call that never returns must not keep the window frozen and the
    // process alive. Preferences are already on disk at this point.
    for (int i=0; i<200 && !finished; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (!finished) {
        logger->error("Tracking did not stop within 4 seconds. Forcing exit.");
        logger->flush();
        TerminateProcess(GetCurrentProcess(), 1);
    }
    worker.join();
}

void Presenter::on_update_check_completed(bool update_exists)
{
	if (update_exists)
	{
		this->view->show_message("New update available. Check https://github.com/Barylator-bit/aitrack/releases", MSG_SEVERITY::NORMAL);
		this->logger->info("New release has been found.");
	}

}
