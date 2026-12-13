#include <chrono>
#include <memory>
#include <string.h>
#include <algorithm>
#include <iterator>
#include <cstdlib>
#include <cstdio>
#include <QColor>

#include "presenter.h"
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
	g.width = all_cameras[state.selected_camera]->width;
	g.height = all_cameras[state.selected_camera]->height;
	g.fov = state.camera_fov;
	g.scale_x = state.head_scale_x;

	// Przebudowa przy zmianie modelu ORAZ przy zmianie geometrii (kamera, rozdzielczość,
	// FOV, skala głowy). W oryginale przy tym samym modelu zmieniała się tylko odległość,
	// a solver dalej liczył z macierzą kamery dla starej rozdzielczości i FOV.
	const bool geometry_changed =
		g.camera != built_geometry.camera || g.width != built_geometry.width ||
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
			1//state.head_scale_z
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
	FaceData d = FaceData();

	auto cam = all_cameras[state.selected_camera];

	int video_frame_buff_size = cam->width * cam->height * 3;
	auto video_tex_pixels = std::make_unique<uint8_t[]>(video_frame_buff_size);


	// Kolory podglądu z Configuration (prefs.ini)
	const cv::Scalar color_box = color_to_bgr(state.color_box, "#0A84FF");
	const cv::Scalar color_points_ok = color_to_bgr(state.color_points_ok, "#30D158");
	const cv::Scalar color_points_rejected = color_to_bgr(state.color_points_rejected, "#FFA500");

	double buffer_data[6];

	// Etap 2: podgląd odświeżany najwyżej ~15 razy na sekundę. Śledzenie i wysyłka do OpenTracka
	// dalej idą z każdą klatką kamery - ograniczenie dotyczy tylko obrazka w oknie.
	// Próg 55 ms (nie 66): przy kamerze ~15 kl/s klatki przychodzą co ~66 ms z wahaniami,
	// a próg równy odstępowi gubił co drugą klatkę podglądu (pomiar czasy_2: 7.5 zamiast 15).
	// Przy 30 kl/s wychodzi co druga klatka (15/s), przy 15 kl/s i mniej - każda.
	const std::chrono::milliseconds preview_interval(55);
	auto last_preview_time = std::chrono::steady_clock::now() - preview_interval;

	// Etap 2: diagnostyka raz na sekundę (średnie z ostatniej sekundy) zamiast linii przy każdej klatce.
	// Linia na klatkę jak dawniej: zmienna środowiskowa AITRACK_DEBUG_FRAMES=1.
	const bool per_frame_log = std::getenv("AITRACK_DEBUG_FRAMES") != nullptr;
	struct Stats
	{
		int frames = 0, faces = 0, poses_ok = 0, poses_rejected = 0, previews = 0, missed = 0;
		long long camera_ms = 0, tracking_ms = 0, other_ms = 0;
		double reproj_sum = 0.0, reproj_max = 0.0;
		int reproj_n = 0;
	};
	Stats stats;
	auto stats_start = std::chrono::steady_clock::now();
	auto flush_stats = [&](std::chrono::steady_clock::time_point now, bool force)
	{
		const double secs = std::chrono::duration<double>(now - stats_start).count();
		if (!force && secs < 1.0)
			return;
		if (stats.frames > 0 || stats.missed > 0)
		{
			const int n = (std::max)(1, stats.frames);
			char line[400];
			std::snprintf(line, sizeof(line),
				"[Stats] %.1f s: %.1f fps | camera %lld ms, tracking %lld ms, other %lld ms (avg) | face %d/%d, pose ok %d, rejected %d | reproj avg %.4f max %.4f | preview %.1f fps | missed %d",
				secs, stats.frames / secs,
				stats.camera_ms / n, stats.tracking_ms / n, stats.other_ms / n,
				stats.faces, stats.frames, stats.poses_ok, stats.poses_rejected,
				stats.reproj_n ? stats.reproj_sum / stats.reproj_n : -1.0, stats.reproj_n ? stats.reproj_max : -1.0,
				stats.previews / secs, stats.missed);
			std::cout << line << std::endl;
		}
		stats = Stats();
		stats_start = now;
	};

	// Bez nowej klatki przez tyle czasu uznajemy kamerę za niedziałającą i kończymy sesję.
	const std::chrono::milliseconds camera_timeout(3000);
	// Bez wiarygodnej pozycji przez tyle czasu zerujemy stan solvera i filtra.
	const std::chrono::milliseconds face_lost_reset(1000);

	bool camera_failed = false;
	std::string fail_reason;

	this->logger->info("Starting camera {} capture", state.selected_camera);

	try 
	{
		cam->start_camera();
		this->logger->info("Camera {} started capturing", state.selected_camera);

		// Nowa sesja zaczyna od czystego stanu solvera i filtra.
		t->reset_state();

		std::chrono::milliseconds frame_duration(1000 / (std::max)(1, state.video_fps));
		auto last_good_frame = std::chrono::steady_clock::now();
		auto last_valid_pose = last_good_frame;
		bool state_needs_reset = false;
		int missed_frames = 0;

		while(run)
		{
			auto loop_start_time = std::chrono::steady_clock::now();
			const bool got_frame = cam->get_frame(video_tex_pixels.get());
			auto camera_done_time = std::chrono::steady_clock::now();

			if (!got_frame)
			{
				// Brak nowej klatki: nie liczymy niczego na starym obrazie i nic nie wysyłamy.
				missed_frames++;
				stats.missed++;
				flush_stats(camera_done_time, false);
				if (camera_done_time - last_good_frame > camera_timeout)
				{
					camera_failed = true;
					fail_reason = "The camera stopped delivering images.";
					break;
				}
				QApplication::processEvents();
				QThread::msleep(10);
				continue;
			}
			last_good_frame = camera_done_time;

			cv::Mat mat(cam->height, cam->width, CV_8UC3, video_tex_pixels.get());

			t->predict(mat, d, this->filter);
			auto tracking_done_time = std::chrono::steady_clock::now();

			// Do OpenTracka idzie wyłącznie wiarygodna pozycja.
			const bool pose_ok = d.face_detected && d.pose_valid;
			if (pose_ok)
			{
				last_valid_pose = tracking_done_time;
				state_needs_reset = true;
				update_tracking_data(d);
				send_data(buffer_data);
			}
			else if (state_needs_reset && tracking_done_time - last_valid_pose > face_lost_reset)
			{
				// Dłuższa utrata twarzy: następna pozycja nie startuje od nieaktualnej.
				t->reset_state();
				state_needs_reset = false;
			}

			if (paint && view->wants_preview() && tracking_done_time - last_preview_time >= preview_interval)
			{
				last_preview_time = tracking_done_time;
				stats.previews++;
				// Inference has finished. The next capture overwrites this whole buffer.
				cv::Mat preview = mat;
				if (d.face_detected)
					paint_predictions(preview, d, color_box, pose_ok ? color_points_ok : color_points_rejected);
				cv::cvtColor(preview, preview, cv::COLOR_BGR2RGB);
				this->view->paint_video_frame(preview);
			}

			QApplication::processEvents();

			auto loop_end_time = std::chrono::steady_clock::now();
			std::chrono::milliseconds loop_duration = std::chrono::duration_cast<std::chrono::milliseconds>(loop_end_time - loop_start_time);
			if (loop_duration < frame_duration)
				QThread::msleep((frame_duration - loop_duration).count());
//#ifdef _DEBUG
			// camera   = czekanie na klatkę z kamery
			// tracking = wykrycie twarzy + punkty twarzy + solver
			// other    = rysowanie podglądu, wysyłka UDP, obsługa okna
			auto camera_ms = std::chrono::duration_cast<std::chrono::milliseconds>(camera_done_time - loop_start_time).count();
			auto tracking_ms = std::chrono::duration_cast<std::chrono::milliseconds>(tracking_done_time - camera_done_time).count();
			auto other_ms = std::chrono::duration_cast<std::chrono::milliseconds>(loop_end_time - tracking_done_time).count();
			stats.frames++;
			stats.camera_ms += camera_ms;
			stats.tracking_ms += tracking_ms;
			stats.other_ms += other_ms;
			if (d.face_detected) stats.faces++;
			if (pose_ok) stats.poses_ok++;
			else if (d.face_detected) stats.poses_rejected++;
			if (d.face_detected)
			{
				const double rp = t->get_last_reprojection_error();
				if (rp >= 0.0)
				{
					stats.reproj_sum += rp;
					stats.reproj_n++;
					stats.reproj_max = (std::max)(stats.reproj_max, rp);
				}
			}

			if (per_frame_log)
				std::cout << "Iteration took: " << (int)(loop_duration.count()) << " ms"
					<< "  (camera: " << (int)camera_ms
					<< " ms, tracking: " << (int)tracking_ms
					<< " ms, other: " << (int)other_ms
					<< " ms, face: " << (d.face_detected ? "yes" : "no")
					<< ", pose: " << (pose_ok ? "ok" : (d.face_detected ? "rejected" : "-"))
					<< ", reproj: " << t->get_last_reprojection_error()
					<< ", missed frames: " << missed_frames << ")" << '\n';

			flush_stats(loop_end_time, false);
//#endif
		}
	}
	catch (std::exception& ex) {
		this->logger->error(ex.what());
		camera_failed = true;
		fail_reason = std::string("Camera error: ") + ex.what();
	}
	flush_stats(std::chrono::steady_clock::now(), true);
	std::cout.flush();

	try
	{
		cam->stop_camera();
	}
	catch (std::exception& ex) {
		this->logger->error(ex.what());
	}
	t->reset_state();
	this->logger->info("Stop camera {} capture", state.selected_camera);

	if (camera_failed)
	{
		// Sesja kończy się sama: kamera jest zwolniona, a Start można nacisnąć ponownie.
		this->logger->error("Tracking stopped: {}", fail_reason);
		run = false;
		view->set_tracking_mode(false);
		std::string msg = "Tracking stopped. " + fail_reason +
			"\nCheck that the camera is connected and not used by another program, then press Start tracking again.";
		view->show_message(msg.c_str(), MSG_SEVERITY::CRITICAL);
	}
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
	if (!run && !tracker_ready())
		return;
	run = !run;
	view->set_tracking_mode(run);
	if (run)
		run_loop();
}

void Presenter::save_prefs(const ConfigData& data)
{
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
		t->reset_state();

		std::chrono::milliseconds frame_duration(1000 / (std::max)(1, state.video_fps));
		auto calibration_start = std::chrono::steady_clock::now();

		// 10 klatek z kamery, najwyżej 5 sekund.
		int frames = 0;
		while (frames < 10 && std::chrono::steady_clock::now() - calibration_start < std::chrono::seconds(5))
		{
			auto loop_start_time = std::chrono::steady_clock::now();
			if (!cam->get_frame(video_tex_pixels.get()))
			{
				QApplication::processEvents();
				QThread::msleep(10);
				continue;
			}
			frames++;
			cv::Mat mat(cam->height, cam->width, CV_8UC3, video_tex_pixels.get());

			t->predict(mat, d, this->filter);

			if (d.face_detected && d.pose_valid)
			{
				valid_frames++;
				for (int i = 0; i < 66 * 2; i++) lm_sum[i] += d.landmark_coords[i];
				for (int i = 0; i < 4; i++) last_valid.face_coords[i] = d.face_coords[i];
				last_valid.face_detected = true;
				last_valid.pose_valid = true;
			}

			cv::Mat preview = mat.clone();
			if (d.face_detected)
				paint_predictions(preview, d, color_box, color_points_ok);

			cv::cvtColor(preview, preview, cv::COLOR_BGR2RGB);
			calibration_view.paint_video_frame(preview);

			QApplication::processEvents();

			auto loop_end_time = std::chrono::steady_clock::now();
			std::chrono::milliseconds loop_duration = std::chrono::duration_cast<std::chrono::milliseconds>(loop_end_time - loop_start_time);
			if (loop_duration < frame_duration)
				QThread::msleep((frame_duration - loop_duration).count());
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
	this->logger->info("Restoring factory settings");

	ConfigData d = ConfigData::getGenericConfig();
	// Dane o środowisku, nie ustawienia - zostają.
	d.model_names = state.model_names;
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

void Presenter::close_program()
{
	//Assure we stop tracking loop.
	run = false;
	// Assure all cameras are released (some cameras have a "recording LED" which can be annoying to have on)
	for(std::shared_ptr<Camera> cam : all_cameras)
		cam->stop_camera();
}

void Presenter::on_update_check_completed(bool update_exists)
{
	if (update_exists)
	{
		this->view->show_message("New update available. Check https://github.com/Barylator-bit/aitrack/releases", MSG_SEVERITY::NORMAL);
		this->logger->info("New release has been found.");
	}

}
