#pragma once
#include "../camera/CaptureOptions.h"

#include <string>
#include <QSettings>


/**
* Struct which holds both the program state and the serializable part of this
* state (aka. preferences).
*/
struct ConfigData
{
	std::string ip;
	// Kolory podglądu "#RRGGBB": ramka twarzy, punkty (pozycja wysłana), punkty (pozycja odrzucona)
	std::string color_box, color_points_ok, color_points_rejected;
	int port;
	int video_height;
	int video_width;
	int video_fps;
	double prior_distance, camera_fov;
	bool show_video_feed;
	bool use_landmark_stab;
	bool autocheck_updates;
	bool tracking_shortcut_enabled;

	float x, y, z, yaw, pitch, roll;

	double head_scale_x, head_scale_y, head_scale_z;

	int selected_camera;
	int num_cameras_detected;
	int cam_exposure;
	int cam_gain;
    CaptureOptions capture;
    std::vector<int> camera_indices;

	bool onnx_set_env_threads;
	int onnx_env_threads;
	bool onnx_set_num_threads;
	int onnx_num_threads;
    int detection_interval = 1;
    int preview_fps = 15;
	bool onnx_set_dynamic;
	int onnx_dynamic;

	std::vector<std::string> model_names;
	int selected_model;

	static ConfigData getGenericConfig();
};


/**
* Incharged of building/retrieving/saving a config object.
*/
class ConfigMgr
{
public:
	ConfigMgr(std::string ini_path);
	void updateConfig(const ConfigData& data);
	ConfigData getConfig();
	static void normalize(ConfigData& c);

private:
	QSettings conf;
};