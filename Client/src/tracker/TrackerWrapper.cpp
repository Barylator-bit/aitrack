#include "TrackerWrapper.h"


TrackerWrapper::TrackerWrapper(std::unique_ptr<ITracker>&& model, TRACKER_TYPE type)
{
    this->model = std::move(model);
    this->type = type;
}

TrackerWrapper::~TrackerWrapper()
{
    this->model.reset(nullptr);
}

void TrackerWrapper::predict(cv::Mat& image, FaceData& face_data, const std::unique_ptr<IFilter>& filter)
{
    if (!model)
    {
        face_data.face_detected = false;
        face_data.pose_valid = false;
        return;
    }
    model->predict(image, face_data, filter);
}

void TrackerWrapper::update_distance_param(float new_distance)
{
    if (model && model->solver)
        this->model->solver->set_prior_distance(new_distance);
}

TRACKER_TYPE TrackerWrapper::get_type()
{
    return type;
}

void TrackerWrapper::calibrate(FaceData& face_data)
{
    if (model)
        model->calibrate(face_data);
}

void TrackerWrapper::reset_state()
{
    if (model)
        model->reset_state();
}

double TrackerWrapper::get_last_reprojection_error()
{
    if (model && model->solver)
        return model->solver->last_reprojection_error;
    return -1.0;
}

TrackerMetadata TrackerWrapper::get_model_config()
{
    if (!model)
        return TrackerMetadata();
    return model->get_metadata();
}
