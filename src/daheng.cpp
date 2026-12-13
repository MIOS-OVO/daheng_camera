#include "camera.hpp"

#include <stdexcept>
#include <string>

#ifdef HAVE_GALAXY_SDK
#include <array>
#include <iostream>

#include <GxIAPI.h>
#include <DxImageProc.h>

namespace {

void check_gx(GX_STATUS status, const char* action) {
    if (status == GX_STATUS_SUCCESS) {
        return;
    }
    std::array<char, 512> detail{};
    std::size_t size = detail.size();
    GX_STATUS last_error = status;
    const auto result = GXGetLastError(&last_error, detail.data(), &size);
    std::string message = std::string(action) + "失败，Galaxy 状态码 " + std::to_string(status);
    if (result == GX_STATUS_SUCCESS && detail.front() != '\0') {
        detail.back() = '\0';
        message += "。" + std::string(detail.data());
    }
    throw std::runtime_error(message);
}

void check_dx(int status, const char* action) {
    if (status != DX_OK) {
        throw std::runtime_error(std::string(action) + "失败，图像转换状态码 " + std::to_string(status));
    }
}

class GalaxySession {
public:
    GalaxySession() {
        check_gx(GXInitLib(), "初始化 Galaxy SDK");
    }

    ~GalaxySession() {
        if (streaming) {
            GXStreamOff(device);
        }
        if (converter) {
            DxImageFormatConvertDestroy(converter);
        }
        if (device) {
            GXCloseDevice(device);
        }
        GXCloseLib();
    }

    GalaxySession(const GalaxySession&) = delete;
    GalaxySession& operator=(const GalaxySession&) = delete;

    GX_DEV_HANDLE device = nullptr;
    DX_IMAGE_FORMAT_CONVERT_HANDLE converter = nullptr;
    bool streaming = false;
};

void set_manual_value(GX_DEV_HANDLE device, const char* automatic, const char* feature, double value) {
    const auto auto_status = GXSetEnumValueByString(device, automatic, "Off");
    if (auto_status != GX_STATUS_NOT_IMPLEMENTED) {
        check_gx(auto_status, automatic);
    }
    check_gx(GXSetFloatValue(device, feature, value), feature);
    GX_FLOAT_VALUE actual{};
    check_gx(GXGetFloatValue(device, feature, &actual), feature);
    std::cout << feature << " 请求值 " << value << "，相机回读 " << actual.dCurValue << std::endl;
}

class DahengCamera final : public Camera {
public:
    explicit DahengCamera(const DahengSettings& settings) : timeout_ms_(settings.timeout_ms) {
        uint32_t device_count = 0;
        check_gx(GXUpdateAllDeviceList(&device_count, 1000), "枚举大恒相机");
        if (static_cast<uint32_t>(settings.index) > device_count) {
            throw std::runtime_error("大恒 SDK 找到 " + std::to_string(device_count) +
                                     " 台相机，无法打开索引 " + std::to_string(settings.index) + "。");
        }
        check_gx(GXOpenDeviceByIndex(settings.index, &session_.device), "打开大恒相机");
        check_gx(GXSetEnumValueByString(session_.device, "AcquisitionMode", "Continuous"),
                 "设为连续采集");
        check_gx(GXSetEnumValueByString(session_.device, "TriggerMode", "Off"), "关闭硬件触发");
        set_manual_value(session_.device, "ExposureAuto", "ExposureTime", settings.exposure_us);
        set_manual_value(session_.device, "GainAuto", "Gain", settings.gain);
        check_dx(DxImageFormatConvertCreate(&session_.converter), "创建图像转换器");
        check_dx(DxImageFormatConvertSetOutputPixelFormat(session_.converter, GX_PIXEL_FORMAT_BGR8),
                 "设置 BGR8 输出");
        check_gx(GXStreamOn(session_.device), "启动采集");
        session_.streaming = true;
    }

    bool read(cv::Mat& frame) override {
        PGX_FRAME_BUFFER buffer = nullptr;
        check_gx(GXDQBuf(session_.device, &buffer, timeout_ms_), "获取大恒相机帧");
        const auto requeue = [this](GX_FRAME_BUFFER* data) { GXQBuf(session_.device, data); };
        std::unique_ptr<GX_FRAME_BUFFER, decltype(requeue)> queued_frame(buffer, requeue);
        if (!buffer || buffer->nStatus != GX_FRAME_STATUS_SUCCESS || !buffer->pImgBuf ||
            buffer->nWidth <= 0 || buffer->nHeight <= 0 || buffer->nImgSize <= 0) {
            throw std::runtime_error("大恒 SDK 返回了不完整的图像帧。");
        }

        frame.create(buffer->nHeight, buffer->nWidth, CV_8UC3);
        const auto output_size = frame.total() * frame.elemSize();
        if (output_size > static_cast<std::size_t>(INT32_MAX)) {
            throw std::runtime_error("图像尺寸超出 Galaxy 格式转换器支持的范围。");
        }
        check_dx(DxImageFormatConvert(session_.converter, buffer->pImgBuf, buffer->nImgSize,
                                     frame.data, static_cast<int>(output_size),
                                     static_cast<GX_PIXEL_FORMAT_ENTRY>(buffer->nPixelFormat),
                                     buffer->nWidth, buffer->nHeight, false),
                 "转换大恒图像为 BGR8");
        check_gx(GXQBuf(session_.device, queued_frame.release()), "归还帧缓冲区");
        return true;
    }

private:
    GalaxySession session_;
    uint32_t timeout_ms_;
};

}  // namespace

std::unique_ptr<Camera> open_daheng_camera(const DahengSettings& settings) {
    return std::make_unique<DahengCamera>(settings);
}

#else
std::unique_ptr<Camera> open_daheng_camera(const DahengSettings&) {
    throw std::runtime_error("构建时未找到 Galaxy SDK。请在 Linux 安装 SDK 后重新运行，或设置 GALAXY_SDK_ROOT。");
}
#endif
