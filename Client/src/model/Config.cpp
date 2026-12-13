#include "Config.h"

#include <QFileInfo>
#include <iostream>
#include <cctype>



ConfigData ConfigData::getGenericConfig()
{
	ConfigData conf = ConfigData();
	conf.ip = "";
	conf.port = 0;
	conf.camera_fov = 56.0;
	conf.prior_distance = .7;
	conf.show_video_feed = true;
	conf.selected_model = 0;
	conf.selected_camera = 0;
	conf.num_cameras_detected = 0;
	conf.video_width = -1;
	conf.video_height = -1;
	conf.video_fps = 30;
	conf.use_landmark_stab = true;
	conf.autocheck_updates = true;
	conf.tracking_shortcut_enabled = false;
	conf.x, conf.y, conf.z, conf.pitch, conf.yaw, conf.roll = 0;
	conf.cam_exposure = -1;
	conf.cam_gain = -1;
	conf.onnx_set_env_threads = true;
	conf.onnx_env_threads = 1;
	conf.onnx_set_num_threads = true;
	conf.onnx_num_threads = 1;
	conf.onnx_set_dynamic = true;
	conf.onnx_dynamic = 0;
	conf.head_scale_x = 1.0;
	conf.color_box = "#0A84FF";
	conf.color_points_ok = "#30D158";
	conf.color_points_rejected = "#FFA500";
	//conf.head_scale_y = 1.0;
	//conf.head_scale_z = 1.0;

	return conf;
}


ConfigMgr::ConfigMgr(std::string ini_path):
	conf(ini_path.data(), QSettings::IniFormat)
{
	//Check if there was no file
	if(!QFileInfo(ini_path.data()).exists())
	{
		//Thre is no previous configuration so we set a default one
		ConfigData cnf_default = ConfigData::getGenericConfig();
		updateConfig(cnf_default);
	}
}

void ConfigMgr::updateConfig(const ConfigData& data)
{
	conf.setValue("ip", data.ip.data());
	conf.setValue("port", data.port);
	conf.setValue("camera_fov", data.camera_fov);
	conf.setValue("prior_distance", data.prior_distance);
	conf.setValue("video_feed", data.show_video_feed);
	conf.setValue("model", data.selected_model);
	conf.setValue("video_width", data.video_width);
	conf.setValue("video_height", data.video_height);
	conf.setValue("stabilize_landmarks", data.use_landmark_stab);
	conf.setValue("fps", data.video_fps);
    conf.setValue("capture_backend", data.capture.backend);
    conf.setValue("light_correction", data.capture.light);
    conf.setValue("capture_format", data.capture.format);
    conf.setValue("capture_exposure_mode", data.capture.exposureMode);
    conf.setValue("capture_exposure_value", data.capture.exposureValue);
	conf.setValue("cam_exposure", data.cam_exposure);
	conf.setValue("cam_gain", data.cam_gain);
	conf.setValue("selected_camera", data.selected_camera);
	conf.setValue("autocheck_updates", data.autocheck_updates);

	conf.setValue("onnx_set_env_threads", data.onnx_set_env_threads);
	conf.setValue("onnx_env_threads", data.onnx_env_threads);
	conf.setValue("onnx_set_num_threads", data.onnx_set_num_threads);
	conf.setValue("onnx_num_threads", data.onnx_num_threads);
    conf.setValue("detection_interval", data.detection_interval);
    conf.setValue("preview_fps", data.preview_fps);
	conf.setValue("onnx_set_dynamic", data.onnx_set_dynamic);
	conf.setValue("onnx_dynamic", data.onnx_dynamic);

	conf.setValue("head_3d_scale_x", data.head_scale_x);
	//conf.setValue("head_3d_scale_y", data.head_scale_y);
	//conf.setValue("head_3d_scale_z", data.head_scale_z);
	conf.setValue("tracking_shortcut_enabled", data.tracking_shortcut_enabled);
	conf.setValue("preview_color_box", data.color_box.data());
	conf.setValue("preview_color_points_ok", data.color_points_ok.data());
	conf.setValue("preview_color_points_rejected", data.color_points_rejected.data());

}

ConfigData ConfigMgr::getConfig()
{
	ConfigData c = ConfigData();
	c.ip = conf.value("ip", "").toString().toStdString();
	c.port = conf.value("port", 0).toInt();
	c.camera_fov = conf.value("camera_fov", 56.0).toDouble();
	c.prior_distance = conf.value("prior_distance", 0.0).toDouble();
	c.show_video_feed = conf.value("video_feed", true).toBool();
	c.use_landmark_stab = conf.value("stabilize_landmarks", true).toBool();
	c.selected_model = conf.value("model", 0).toInt();
	c.selected_camera = conf.value("selected_camera", 0).toInt();
	c.video_width = conf.value("video_width", 640).toInt();
	c.video_height = conf.value("video_height", 480).toInt();
	c.video_fps = conf.value("fps", 30).toInt();
	c.cam_exposure= conf.value("cam_exposure", -1).toInt();
	c.cam_gain = conf.value("cam_gain", -1).toInt();
	c.autocheck_updates = conf.value("autocheck_updates", 1).toBool();
	// Klucze wątków ONNX: zapis zawsze był pod "onnx_*", a odczyt pod innymi nazwami
	// (set_env_threads itd.), więc zmiany w prefs.ini nie działały. Czytamy "onnx_*",
	// a stare nazwy zostają jako zapasowe.
	c.onnx_set_env_threads = conf.value("onnx_set_env_threads", conf.value("set_env_threads", true)).toBool();
	c.onnx_env_threads = conf.value("onnx_env_threads", conf.value("env_threads", 1)).toInt();
	c.onnx_set_num_threads = conf.value("onnx_set_num_threads", conf.value("set_num_threads", true)).toBool();
	c.onnx_num_threads = conf.value("onnx_num_threads", conf.value("num_threads", 1)).toInt();
	c.onnx_set_dynamic = conf.value("onnx_set_dynamic", conf.value("set_dynamic", true)).toBool();
	c.onnx_dynamic = conf.value("onnx_dynamic", conf.value("dynamic", 0)).toInt();
	c.head_scale_x = conf.value("head_3d_scale_x", 1.0).toDouble();
	//c.head_scale_y = conf.value("head_3d_scale_y", 1.0).toDouble();
	//c.head_scale_z = conf.value("head_3d_scale_z", 1.0).toDouble();
	c.tracking_shortcut_enabled= conf.value("tracking_shortcut_enabled", false).toBool();

	c.color_box = conf.value("preview_color_box", "#0A84FF").toString().toStdString();
	c.color_points_ok = conf.value("preview_color_points_ok", "#30D158").toString().toStdString();
	c.color_points_rejected = conf.value("preview_color_points_rejected", "#FFA500").toString().toStdString();

	c.detection_interval = conf.value("detection_interval",1).toInt();
    c.preview_fps = conf.value("preview_fps",15).toInt();
    if (c.detection_interval < 1 || c.detection_interval > 8) c.detection_interval = 1;
    if (c.preview_fps < 1 || c.preview_fps > 30) c.preview_fps = 15;
    c.capture.backend = conf.value("capture_backend",0).toInt();
    c.capture.light = conf.value("light_correction",1).toInt();
    if (c.capture.light<0 || c.capture.light>2) c.capture.light=1;
    c.capture.format = conf.value("capture_format",0).toInt();
    c.capture.exposureMode = conf.value("capture_exposure_mode",0).toInt();
    c.capture.exposureValue = conf.value("capture_exposure_value",-6).toInt();
    if (!c.capture.valid()) c.capture = CaptureOptions{};
    normalize(c);
	return c;
}

// Poprawia wartości spoza sensownego zakresu (stare lub ręcznie edytowane prefs.ini),
// zamiast przekazywać je dalej do kamery, solvera i nadajnika UDP.
void ConfigMgr::normalize(ConfigData& c)
{
	const ConfigData d = ConfigData::getGenericConfig();
	auto fix = [](const char* name) { std::cout << "[Config] Invalid " << name << " in prefs.ini, using default" << std::endl; };

	if (c.selected_camera < 0) { fix("selected_camera"); c.selected_camera = 0; }
	if (c.selected_model < 0 || c.selected_model > 3) { fix("model"); c.selected_model = d.selected_model; }
	if (c.video_fps < 1 || c.video_fps > 240) { fix("fps"); c.video_fps = d.video_fps; }
	// -1 = rozdzielczość natywna kamery
	if (c.video_width == 0 || c.video_width < -1 || c.video_width > 7680) { fix("video_width"); c.video_width = 640; }
	if (c.video_height == 0 || c.video_height < -1 || c.video_height > 4320) { fix("video_height"); c.video_height = 480; }
	if (!(c.camera_fov >= 10.0 && c.camera_fov <= 179.0)) { fix("camera_fov"); c.camera_fov = d.camera_fov; }
	// Odległość w metrach; 0 dawało solverowi punkt startowy w samej kamerze.
	if (!(c.prior_distance > 0.05 && c.prior_distance <= 5.0)) { fix("prior_distance"); c.prior_distance = d.prior_distance; }
	// Port 0 = domyślny 4242 (uzupełniany przy tworzeniu nadajnika UDP)
	if (c.port < 0 || c.port > 65535) { fix("port"); c.port = 0; }
	if (!(c.head_scale_x >= 0.5 && c.head_scale_x <= 2.0)) { fix("head_3d_scale_x"); c.head_scale_x = 1.0; }
	auto valid_color = [](const std::string& s)
	{
		if (s.size() != 7 || s[0] != '#') return false;
		for (size_t i = 1; i < 7; i++) if (!std::isxdigit((unsigned char)s[i])) return false;
		return true;
	};
	if (!valid_color(c.color_box)) { fix("preview_color_box"); c.color_box = d.color_box; }
	if (!valid_color(c.color_points_ok)) { fix("preview_color_points_ok"); c.color_points_ok = d.color_points_ok; }
	if (!valid_color(c.color_points_rejected)) { fix("preview_color_points_rejected"); c.color_points_rejected = d.color_points_rejected; }
	if (c.onnx_env_threads < 1 || c.onnx_env_threads > 64) c.onnx_env_threads = 1;
	if (c.onnx_num_threads < 1 || c.onnx_num_threads > 64) c.onnx_num_threads = 1;
	if (c.onnx_dynamic < 0 || c.onnx_dynamic > 1) c.onnx_dynamic = 0;
}

