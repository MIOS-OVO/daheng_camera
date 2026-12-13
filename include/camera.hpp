#pragma once

#include <filesystem>
#include <memory>
#include <optional>

#include <opencv2/core/mat.hpp>

struct OpenCvSettings {
    int index = 0;
    std::filesystem::path video_file;
    std::optional<int> width;
    std::optional<int> height;
    std::optional<int> fps;
    std::optional<int> exposure_us;
    std::optional<int> gain;
};

struct DahengSettings {
    int index = 1;
    double exposure_us = 5000.0;
    double gain = 0.0;
    int timeout_ms = 3000;
};

class Camera {
public:
    virtual ~Camera() = default;
    // Returns false at video file EOF. Device errors are reported as exceptions.
    virtual bool read(cv::Mat& frame) = 0;
};

std::unique_ptr<Camera> open_opencv_camera(const OpenCvSettings& settings);
std::unique_ptr<Camera> open_daheng_camera(const DahengSettings& settings);
