#!/usr/bin/env bash
set -eo pipefail
cd "$(dirname "$0")"

case "${1:-check}" in
    check) args=() ;;
    baseline) args=(--baseline) ;;
    archives) args=(--baseline --archives) ;;
    build) args=() ;;
    *) echo 'Usage: bash init.sh [check|baseline|archives|build]' >&2; exit 2 ;;
esac

for py in python3 python; do
    if "$py" -c 'import sys; sys.exit(sys.version_info < (3, 10))' >/dev/null 2>&1; then
        break
    fi
    py=""
done
if [[ -z "$py" ]]; then
    echo "需要 Python 3.10 或更新版本" >&2
    exit 1
fi
"$py" tools/check.py "${args[@]}"

if [[ "${1:-check}" != build ]]; then
    exit 0
fi
if [[ ! -r /opt/ros/humble/setup.bash ]]; then
    echo '需要 Ubuntu 中的 /opt/ros/humble/setup.bash' >&2
    exit 1
fi
source /opt/ros/humble/setup.bash
for tool in rosdep colcon; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "缺少 $tool，详见 docs/verification.md" >&2
        exit 1
    fi
done
rosdep check --from-paths src --ignore-src
dest="${R680A_BUILD_ROOT:-$HOME/.cache/r680a_wsl_development}"
mkdir -p "$dest"
colcon --log-base "$dest/log" build \
    --base-paths src --build-base "$dest/build" --install-base "$dest/install" \
    --symlink-install --packages-up-to turn_on_wheeltec_robot stepper_arm
echo "新终端加载 $dest/install/setup.bash"
