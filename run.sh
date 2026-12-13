#!/usr/bin/env bash
set -euo pipefail

root_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
config_file="${1:-$root_dir/config/camera.yaml}"

if [[ $# -gt 1 ]]; then
    printf '用法：%s [相机配置.yaml]\n' "$0" >&2
    exit 2
fi
if [[ ! -f "$config_file" ]]; then
    printf '找不到配置文件 %s\n' "$config_file" >&2
    exit 1
fi
if ! command -v cmake >/dev/null; then
    printf '请先安装 CMake 及开发依赖，参见 README.md。\n' >&2
    exit 1
fi

cmake -S "$root_dir" -B "$root_dir/build" -DCMAKE_BUILD_TYPE=Release \
    -DGALAXY_SDK_ROOT="${GALAXY_SDK_ROOT:-}"
cmake --build "$root_dir/build" --parallel
exec "$root_dir/build/daheng_camera" "$config_file"
