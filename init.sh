#!/usr/bin/env bash
set -eo pipefail
cd "$(dirname "$0")"

case "${1:-check}" in
    check) args=() ;;
    baseline) args=(--baseline) ;;
    archives) args=(--baseline --archives) ;;
    build|loop) args=() ;;
    *) echo 'Usage: bash init.sh [check|baseline|archives|build|loop]' >&2; exit 2 ;;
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

if [[ "${1:-check}" != build && "${1:-check}" != loop ]]; then
    exit 0
fi
if [[ ! -r /opt/ros/humble/setup.bash ]]; then
    echo '需要 Ubuntu 中的 /opt/ros/humble/setup.bash' >&2
    exit 1
fi
source /opt/ros/humble/setup.bash
if [[ "$1" == loop ]]; then
    # Separate colcon installations, with one source of truth in the repository.
    root="${R680A_DEPLOY_ROOT:-$HOME/r680a_deploy}"
    mkdir -p "$root"
    root=$(cd "$root" && pwd -P)
    export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-68}" ROS_LOCALHOST_ONLY=1
    export MAKEFLAGS="${MAKEFLAGS:--j2}"
    for side in board orin; do
        ws="$root/${side}_ws"
        src="$PWD/src"
        if [[ "$side" == board ]]; then src="$PWD/board_ws/src"; fi
        mkdir -p "$ws"
        if [[ ! -e "$ws/src" && ! -L "$ws/src" ]]; then ln -s "$src" "$ws/src"; fi
        if [[ ! "$ws/src" -ef "$src" ]]; then
            echo "$ws/src 已指向其他源码。请用 R680A_DEPLOY_ROOT 选择独立目录。" >&2
            exit 1
        fi
        (
            cd "$ws"
            if [[ "$side" == orin && -d "$root/deps/opt/ros/humble" ]]; then
                export CMAKE_PREFIX_PATH="$root/deps/opt/ros/humble${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
            fi
            colcon build --base-paths src --parallel-workers 2
            if [[ "$side" == board ]]; then
                colcon test --return-code-on-test-failure
                colcon test-result --verbose
            fi
        )
    done
    source "$root/orin_ws/install/setup.bash"
    source "$root/board_ws/install/setup.bash"
    exec "$py" tools/verify_loop.py
fi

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
