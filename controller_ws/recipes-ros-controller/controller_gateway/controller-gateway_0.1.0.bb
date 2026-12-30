SUMMARY = "ROS 2 raw frame gateway and simulated controller feedback"
# The project's package.xml declares UNLICENSED.
LICENSE = "CLOSED"

inherit ros_distro_${ROS_DISTRO}
inherit ros_component
inherit deploy

ROS_BPN = "controller_gateway"
ROS_BUILD_TYPE = "ament_cmake"
inherit ros_${ROS_BUILD_TYPE}

# The layer has sibling controller_gateway/ and src/ directories.
FILESEXTRAPATHS:prepend := "${THISDIR}/../src:"
SRC_URI = "file://${ROS_BPN} file://offline"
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

# Keep the normal ROS package intact. Only strip a separate deployment copy.
do_deploy() {
    ${STRIP} --strip-unneeded -o "${B}/controller_gateway_node.deploy" \
        "${D}${ros_prefix}/lib/${ROS_BPN}/controller_gateway_node"
    ${PYTHON} "${WORKDIR}/offline/make_bundle.py" \
        "${D}${ros_prefix}" "${B}/controller_gateway_node.deploy" \
        "${PV}" "${TARGET_ARCH}" "${DEPLOYDIR}"
}
addtask deploy after do_install before do_build
