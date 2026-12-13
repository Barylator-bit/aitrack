#pragma once

#include "opencv2/opencv.hpp"

#include <onnxruntime_cxx_api.h>
#include "data.h"
#include "imageprocessor.h"
#include "PositionSolver.h"
#include "filters.h"
#include "oneeuro.h"

/**
* Struct for storing and passing around model config and other stuff
*/
struct TrackerMetadata {
	// Face width ratio with respect to the standard 3d face
	float head_width_scale = 1.0f;
};

class ITracker
{
public:
	std::unique_ptr<PositionSolver> solver = 0;

	virtual void predict(cv::Mat& image, FaceData& face_data, const std::unique_ptr<IFilter>& filter = {}) {};
	virtual void calibrate(FaceData& face_data) {};
	virtual TrackerMetadata get_metadata() = 0;
	// Resets temporal state (solver start pose, landmark filter) after Stop,
	// a longer face loss or a change of the image source.
	virtual void reset_state() {};

	virtual void set_interval(int) {}
    virtual void benchmark_landmarks(const cv::Mat&, FaceData&) {}
    virtual ~ITracker() {};
};


class StandardTracker : public ITracker
{

public:
	StandardTracker(std::unique_ptr<PositionSolver>&& solver, std::wstring& detection_model_path, std::wstring& landmark_model_path, int threads = 1);
	virtual ~StandardTracker();

	virtual void predict(cv::Mat& image, FaceData& face_data, const std::unique_ptr<IFilter>& filter = {});
	void calibrate(FaceData& face_data);
	TrackerMetadata get_metadata();
	void reset_state() override;
    void set_interval(int n) override { interval = (std::max)(1, (std::min)(8,n)); reset_state(); }
    void benchmark_landmarks(const cv::Mat& img, FaceData& d) override {
        detect_landmarks(img,0,0,1,1,d);
    }

protected:
	int sourceWidth = 1, sourceHeight = 1;
    int interval = 1, remaining = 0;
    cv::Rect region;
    cv::Point2f anchor;
    cv::Mat smallFace, netBytes, netFloat, netInput;
    bool estimate(cv::Mat& image, FaceData& face_data, const std::unique_ptr<IFilter>& filter);
    ImageProcessor improc;
	Ort::MemoryInfo memory_info = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

	std::string detection_model_path;
	std::shared_ptr<Ort::Env> enviro;
	std::unique_ptr<Ort::Session> session_lm;

	std::vector<const char*> detection_input_node_names;
	std::vector<const char*> detection_output_node_names;
	std::vector<const char*> landmarks_input_node_names;
	std::vector<const char*> landmarks_output_node_names;

	cv::Ptr<cv::FaceDetectorYN> face_detector;
	std::unique_ptr<OneEuroFilter> landmark_filter;

	size_t tensor_input_size;
	int64_t tensor_input_dims[4] = { 1, 3, 224, 224 };

	// Buffer for transposing the input of the landmark model
	float buffer_data[150528];

	virtual void detect_face(const cv::Mat& image, FaceData& face_data);
	virtual void detect_landmarks(const cv::Mat& image, int x0, int y0, float scale_x, float scale_y, FaceData& face_data);

	// gets the number of items (floats) to be allocated depending on image dimension
	virtual size_t get_lm_input_size();
	virtual const int64_t* get_landmark_input_dims();

private:
	virtual void proc_face_detect(float* face, float width = 1080, float height = 720);
	void proc_heatmaps(float* heatmaps, int x0, int y0, float scale_x, float scale_y, FaceData& face_data);

	float get_distance_squared(float x0, float y0, float x1, float y1);
	int get_center_weighted_faces_row(const cv::Mat& image, const cv::Mat& faces);
};


class EfficientTracker: public StandardTracker
{
public:
	EfficientTracker(std::unique_ptr<PositionSolver> solver, std::wstring& detection_model_path, std::wstring& landmark_model_path, int threads = 1);

protected:
	virtual void detect_landmarks(const cv::Mat& image, int x0, int y0, float scale_x, float scale_y, FaceData& face_data) override;
};
