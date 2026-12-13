#include "camera.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

#include <opencv2/videoio.hpp>

#ifdef __linux__
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace {

void apply_format(cv::VideoCapture& capture, const OpenCvSettings& settings) {
    if (settings.width && settings.height) {
        const bool width_written = capture.set(cv::CAP_PROP_FRAME_WIDTH, *settings.width);
        const bool height_written = capture.set(cv::CAP_PROP_FRAME_HEIGHT, *settings.height);
        const auto width = capture.get(cv::CAP_PROP_FRAME_WIDTH);
        const auto height = capture.get(cv::CAP_PROP_FRAME_HEIGHT);
        std::cout << "分辨率请求 " << *settings.width << " x " << *settings.height
                  << "，回读 " << width << " x " << height << '\n';
        if (!width_written || !height_written || width != *settings.width || height != *settings.height) {
            std::cerr << "分辨率未完全按请求设置，将使用驱动接受的尺寸。\n";
        }
    }
    if (settings.fps) {
        const bool written = capture.set(cv::CAP_PROP_FPS, *settings.fps);
        const auto actual = capture.get(cv::CAP_PROP_FPS);
        std::cout << "帧率请求 " << *settings.fps << " FPS，回读 " << actual << " FPS\n";
        if (!written || !std::isfinite(actual) || std::abs(actual - *settings.fps) > 0.1) {
            std::cerr << "帧率未完全按请求设置，请以设备回读为准。\n";
        }
    }
}

#ifdef __linux__
bool can_write(int fd, unsigned int id, v4l2_queryctrl& query) {
    query.id = id;
    return ioctl(fd, VIDIOC_QUERYCTRL, &query) == 0 &&
           !(query.flags & (V4L2_CTRL_FLAG_DISABLED | V4L2_CTRL_FLAG_READ_ONLY));
}

void apply_control(int fd, unsigned int id, const char* label, int requested,
                   unsigned int auto_id, int manual_value, int scale = 1) {
    v4l2_queryctrl query{};
    if (!can_write(fd, id, query)) {
        std::cerr << label << "未写入，设备没有开放此项控制。\n";
        return;
    }
    if (requested < query.minimum || requested > query.maximum ||
        (query.step > 0 && (static_cast<long long>(requested) - query.minimum) % query.step != 0)) {
        std::cerr << label << "未写入，设备支持的范围为 " << static_cast<long long>(query.minimum) * scale
                  << "–" << static_cast<long long>(query.maximum) * scale
                  << "，步长 " << static_cast<long long>(query.step) * scale << "。\n";
        return;
    }

    v4l2_queryctrl auto_query{};
    v4l2_control previous_auto{auto_id, 0};
    const bool auto_available = can_write(fd, auto_id, auto_query);
    bool auto_changed = false;
    if (auto_available) {
        v4l2_control manual{auto_id, manual_value};
        if (ioctl(fd, VIDIOC_G_CTRL, &previous_auto) != 0 ||
            ioctl(fd, VIDIOC_S_CTRL, &manual) != 0) {
            std::cerr << label << "未写入，设备无法切换到手动模式。\n";
            return;
        }
        auto_changed = previous_auto.value != manual_value;
    }

    v4l2_control control{id, requested};
    if (ioctl(fd, VIDIOC_S_CTRL, &control) != 0) {
        std::cerr << label << "未写入，设备拒绝了该值。\n";
        if (auto_changed && ioctl(fd, VIDIOC_S_CTRL, &previous_auto) != 0) {
            std::cerr << label << "的自动模式也未能恢复。\n";
        }
        return;
    }
    if (ioctl(fd, VIDIOC_G_CTRL, &control) != 0) {
        std::cerr << label << "已提交写入，设备未返回回读值。\n";
        return;
    }
    std::cout << label << " 请求 " << static_cast<long long>(requested) * scale
              << "，回读 " << static_cast<long long>(control.value) * scale << '\n';
}
#endif

void apply_sensor_controls(const OpenCvSettings& settings) {
    if (!settings.exposure_us && !settings.gain) {
        return;
    }
#ifdef __linux__
    const auto path = "/dev/video" + std::to_string(settings.index);
    const int fd = open(path.c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        std::cerr << "曝光和增益未写入，无法访问 " << path << " 的设备控制。\n";
        return;
    }
    if (settings.exposure_us) {
        apply_control(fd, V4L2_CID_EXPOSURE_ABSOLUTE, "曝光（微秒）", *settings.exposure_us / 100,
                      V4L2_CID_EXPOSURE_AUTO, V4L2_EXPOSURE_MANUAL, 100);
    }
    if (settings.gain) {
        apply_control(fd, V4L2_CID_GAIN, "增益（驱动单位）", *settings.gain, V4L2_CID_AUTOGAIN, 0);
    }
    close(fd);
#else
    std::cerr << "普通摄像头的曝光和增益写入需要 Linux V4L2。\n";
#endif
}

class OpenCvCamera final : public Camera {
public:
    explicit OpenCvCamera(const OpenCvSettings& settings)
        : file_input_(!settings.video_file.empty()) {
        if (file_input_) {
            if (!capture_.open(settings.video_file.string())) {
                throw std::runtime_error("无法打开视频文件 " + settings.video_file.string());
            }
            return;
        }
#ifdef __linux__
        const bool opened = capture_.open(settings.index, cv::CAP_V4L2) || capture_.open(settings.index);
#else
        const bool opened = capture_.open(settings.index);
#endif
        if (!opened) {
            throw std::runtime_error("无法打开摄像头 " + std::to_string(settings.index) +
                                     "。请检查 Fusion 摄像头连接和 Ubuntu 的 /dev/video*。");
        }
        apply_format(capture_, settings);
        apply_sensor_controls(settings);
    }

    bool read(cv::Mat& frame) override {
        if (capture_.read(frame) && !frame.empty()) {
            return true;
        }
        if (file_input_) {
            return false;
        }
        throw std::runtime_error("摄像头已打开，但 OpenCV 读帧失败。");
    }

private:
    cv::VideoCapture capture_;
    bool file_input_;
};

}  // namespace

std::unique_ptr<Camera> open_opencv_camera(const OpenCvSettings& settings) {
    return std::make_unique<OpenCvCamera>(settings);
}
