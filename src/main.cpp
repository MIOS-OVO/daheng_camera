#include "camera.hpp"

#include <cmath>
#include <csignal>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <string>

#include <opencv2/highgui.hpp>
#include <yaml-cpp/yaml.h>

namespace {

volatile std::sig_atomic_t interrupted = 0;

void stop_capture(int) {
    interrupted = 1;
}

template <typename T>
T read_value(const YAML::Node& section, const char* key, T fallback) {
    if (section && section[key]) {
        return section[key].as<T>();
    }
    return fallback;
}

std::optional<int> read_webcam_setting(const YAML::Node& section, const char* key, int minimum) {
    if (!section || !section[key] || section[key].IsNull()) {
        return std::nullopt;
    }
    const auto value = section[key].as<int>();
    if (value < minimum) {
        throw std::runtime_error(std::string("webcam.") + key + " 必须大于等于 " +
                                 std::to_string(minimum) + "。");
    }
    return value;
}

std::unique_ptr<Camera> open_camera(const YAML::Node& config,
                                    const std::filesystem::path& config_path) {
    const auto backend = config["backend"].as<std::string>();
    if (backend == "opencv") {
        OpenCvSettings settings;
        const auto webcam = config["webcam"];
        settings.index = read_value(webcam, "index", settings.index);
        settings.video_file = read_value(webcam, "video_file", std::string{});
        if (!settings.video_file.empty() && settings.video_file.is_relative()) {
            settings.video_file = config_path.parent_path() / settings.video_file;
        }
        if (settings.index < 0) {
            throw std::runtime_error("webcam.index 必须为非负整数。");
        }
        if (settings.video_file.empty()) {
            settings.width = read_webcam_setting(webcam, "width", 1);
            settings.height = read_webcam_setting(webcam, "height", 1);
            settings.fps = read_webcam_setting(webcam, "fps", 1);
            settings.exposure_us = read_webcam_setting(webcam, "exposure_us", 100);
            settings.gain = read_webcam_setting(webcam, "gain", 0);
            if (settings.width.has_value() != settings.height.has_value()) {
                throw std::runtime_error("webcam.width 和 webcam.height 必须同时填写或同时设为 null。");
            }
            if (settings.exposure_us && *settings.exposure_us % 100 != 0) {
                throw std::runtime_error("webcam.exposure_us 必须为 100 微秒的整数倍。");
            }
        }
        return open_opencv_camera(settings);
    }
    if (backend == "daheng") {
        DahengSettings settings;
        const auto daheng = config["daheng"];
        settings.index = read_value(daheng, "index", settings.index);
        settings.exposure_us = read_value(daheng, "exposure_us", settings.exposure_us);
        settings.gain = read_value(daheng, "gain", settings.gain);
        settings.timeout_ms = read_value(daheng, "timeout_ms", settings.timeout_ms);
        if (settings.index <= 0 || settings.timeout_ms <= 0 ||
            !std::isfinite(settings.exposure_us) || settings.exposure_us <= 0.0 ||
            !std::isfinite(settings.gain)) {
            throw std::runtime_error("请检查 daheng 配置。index、timeout_ms 和 exposure_us 必须大于 0，gain 必须是有限数值。");
        }
        return open_daheng_camera(settings);
    }
    throw std::runtime_error("backend 必须为 opencv 或 daheng。");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "用法：" << argv[0] << " <相机配置.yaml>\n";
        return 2;
    }

    try {
        std::signal(SIGINT, stop_capture);
        const std::filesystem::path config_path = argv[1];
        const auto config = YAML::LoadFile(config_path.string());
        const auto capture = config["capture"];
        const auto preview = read_value(capture, "preview", true);
        const auto max_frames = read_value(capture, "max_frames", 0);
        if (max_frames < 0) {
            throw std::runtime_error("capture.max_frames 必须为非负整数。");
        }

        std::cout << "使用配置 " << config_path << std::endl;
        auto camera = open_camera(config, config_path);
        const char* const window = "daheng_camera";
        if (preview) {
            cv::namedWindow(window, cv::WINDOW_NORMAL);
            std::cout << "在预览窗口按 Q 或 Esc 停止。" << std::endl;
        }

        cv::Mat frame;
        std::size_t frame_count = 0;
        bool window_was_visible = false;
        while (!interrupted && camera->read(frame)) {
            ++frame_count;
            if (frame_count == 1) {
                std::cout << "已收到首帧 " << frame.cols << " x " << frame.rows << std::endl;
            }
            if (preview) {
                cv::imshow(window, frame);
                const int key = cv::waitKey(1) & 0xff;
                const bool window_visible = cv::getWindowProperty(window, cv::WND_PROP_VISIBLE) >= 1;
                // HighGUI may report the window as hidden before the desktop first displays it.
                if (key == 'q' || key == 'Q' || key == 27 ||
                    (window_was_visible && !window_visible)) {
                    break;
                }
                window_was_visible = window_was_visible || window_visible;
            }
            if (max_frames > 0 && frame_count >= static_cast<std::size_t>(max_frames)) {
                break;
            }
        }

        if (preview) {
            cv::destroyAllWindows();
        }
        if (frame_count == 0 && !interrupted) {
            throw std::runtime_error("未读到任何帧。");
        }
        std::cout << "采集结束，共 " << frame_count << " 帧。\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "错误：" << error.what() << '\n';
        return 1;
    }
}
