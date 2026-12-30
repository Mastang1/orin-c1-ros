# Source this file after the board's ROS 2 Humble environment.
_controller_prefix="${CONTROLLER_ROOT:-/opt/controller}/current"
if [ ! -x "$_controller_prefix/lib/controller_gateway/controller_gateway_node" ]; then
    echo "Missing controller-gateway in $_controller_prefix" >&2
    unset _controller_prefix
    return 1
fi
case "${AMENT_PREFIX_PATH:-}:" in
    "$_controller_prefix:"*) ;;
    *) export AMENT_PREFIX_PATH="$_controller_prefix${AMENT_PREFIX_PATH:+:$AMENT_PREFIX_PATH}" ;;
esac
unset _controller_prefix
