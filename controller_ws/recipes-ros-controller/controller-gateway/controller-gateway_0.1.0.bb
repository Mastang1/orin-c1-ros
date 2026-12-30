SUMMARY = "ROS 2 raw frame gateway and simulated controller feedback"
# The project's package.xml declares UNLICENSED.
LICENSE = "CLOSED"

inherit ros_distro_${ROS_DISTRO}
inherit ros_component

ROS_BPN = "controller_gateway"
ROS_BUILD_TYPE = "ament_cmake"
inherit ros_${ROS_BUILD_TYPE}

# Copy only the ROS package from controller_ws/src into the recipe workdir.
FILESEXTRAPATHS:prepend := "${THISDIR}/../../src:"
SRC_URI = "file://${ROS_BPN}"
S = "${WORKDIR}/${ROS_BPN}"

ROS_BUILD_DEPENDS = "rclcpp rcl-interfaces std-msgs"
DEPENDS += "ament-cmake-native ${ROS_BUILD_DEPENDS}"
RDEPENDS:${PN} += "${ROS_BUILD_DEPENDS}"

# ros2 run needs both the ament package marker and the executable.
do_install:append() {
    test -f "${D}${ros_datadir}/ament_index/resource_index/packages/${ROS_BPN}" || \
        bbfatal "Missing ament package marker for ${ROS_BPN}"
    test -x "${D}${ros_prefix}/lib/${ROS_BPN}/controller_gateway_node" || \
        bbfatal "Missing controller_gateway_node under ${ros_prefix}"
}
