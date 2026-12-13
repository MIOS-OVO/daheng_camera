# daheng_camera

在 Ubuntu 虚拟机里打开项目目录的终端，运行 `bash run.sh`。脚本会编译并启动程序。默认从编号为 `0` 的普通摄像头连续取帧，预览窗口按 **Q** 或 **Esc** 退出。

```bash
bash run.sh
```

如果 CMake 提示缺少开发依赖，在 Ubuntu 里安装后再运行。

```bash
sudo apt install build-essential cmake libopencv-dev libyaml-cpp-dev
```

## 普通摄像头

先在 VMware Fusion 里确认 Camera 已连接，在 Ubuntu 用 `ls -l /dev/video*` 查看设备。如果设备编号不同，修改 `config/camera.yaml` 的 `webcam.index`。没有相机时，可填 `webcam.video_file` 用视频文件测试。无桌面时，将 `capture.preview` 改为 `false`，可用 `capture.max_frames` 指定帧数，或按 **Ctrl+C** 结束。

修改 `webcam.width`、`webcam.height` 或 `webcam.fps` 后，重新运行 `bash run.sh`。终端会显示请求值、驱动回读值和实际首帧尺寸。宽和高应成对填写。将这些值设为 `null` 可沿用设备默认设置。

开放 V4L2 手动控制的普通摄像头也可以设置 `webcam.exposure_us` 和 `webcam.gain`。曝光用微秒，按 100 微秒的步长填写，增益用驱动单位。默认设为 `null`。虚拟摄像头支持哪些参数由 Fusion 提供的设备能力决定，驱动拒绝写入时终端会提示。

## 大恒相机

1. 接入大恒真机，确认 Ubuntu 能访问相机。
2. 将 `config/camera.yaml` 的 `backend` 改为 `daheng`，按相机支持范围设置 `daheng.exposure_us` 和 `daheng.gain`。
3. 运行 `bash run.sh`。终端会显示曝光和增益的回读值，以及首帧尺寸。

在当前 Ubuntu 环境中，CMake 会查找 `/usr/lib` 下安装的 `libgxiapi.so`，以及 home 目录下 Galaxy SDK 的 `inc`。如果放在别处，可在启动时指定 SDK 根目录。

```bash
GALAXY_SDK_ROOT=/path/to/Galaxy_camera bash run.sh
```

也可用 `bash run.sh /path/to/other.yaml` 加载另一份 YAML。提交时上传头文件、源文件、配置和构建脚本。`build/` 已加入 `.gitignore`。
