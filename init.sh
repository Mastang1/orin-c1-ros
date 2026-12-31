#!/usr/bin/env bash
set -eo pipefail
cd "$(dirname "$0")"
root="$(pwd -P)"

case "${1:-check}" in
    check|build|loop) args=() ;;
    baseline) args=(--baseline) ;;
    archives) args=(--baseline --archives) ;;
    *) echo 'Usage: bash init.sh [check|baseline|archives|build|loop]' >&2; exit 2 ;;
esac

for py in python3 python; do
    if "$py" -c 'import sys; sys.exit(sys.version_info < (3, 10))' >/dev/null 2>&1; then
        break
    fi
    py=""
done
if [[ -z "$py" ]]; then
    echo '需要 Python 3.10 或更新版本' >&2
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
export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-68}" ROS_LOCALHOST_ONLY=1
export MAKEFLAGS="${MAKEFLAGS:--j2}"
export ROS_LOG_DIR="$root/log/ros"
mkdir -p "$ROS_LOG_DIR"

# Both workspaces are real subdirectories of this checkout. Never create source links.
for side in controller orin; do
    (
        cd "$root/${side}_ws"
        if [[ "$side" == orin && -d "$root/.wsl/deps/opt/ros/humble" ]]; then
            dep="$root/.wsl/deps/opt/ros/humble"
            export CMAKE_PREFIX_PATH="$dep${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
        fi
        sources=src
        build_args=()
        if [[ "$side" == controller ]]; then
            sources=recipes-ros-controller/src
            # WSL never selects a board backend, including with a reused CMake cache.
            build_args=(--cmake-args -DCONTROLLER_BUILD_IPCS=OFF -DBUILD_TESTING=ON)
        fi
        colcon build --base-paths "$sources" --parallel-workers 2 "${build_args[@]}"
        if [[ "$side" == controller && "$1" == loop ]]; then
            colcon test --return-code-on-test-failure
            colcon test-result --verbose
        fi
    )
done

if [[ "$1" == loop ]]; then
    source "$root/orin_ws/install/setup.bash"
    source "$root/controller_ws/install/setup.bash"
    exec "$py" tools/verify_loop.py
fi
