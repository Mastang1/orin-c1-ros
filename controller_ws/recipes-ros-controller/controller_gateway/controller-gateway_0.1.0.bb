SUMMARY = "ROS 2 bidirectional raw frame gateway"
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

ROS_BUILD_DEPENDS = "rclcpp std-msgs"
DEPENDS += "ament-cmake-native ${ROS_BUILD_DEPENDS}"
RDEPENDS:${PN} += "${ROS_BUILD_DEPENDS}"

# The board executable embeds the adapter and the static UIO library.
# The standalone adapter .so is still available for independent consumers.
require ${THISDIR}/../ipcs-uio.inc
IPCS_INSTANCE ?= "1"
IPCS_CHANNEL ?= "1"
PACKAGECONFIG[ipcs] = "-DCONTROLLER_BUILD_IPCS=ON -DINSTANCE=${IPCS_INSTANCE} -DCHANNEL=${IPCS_CHANNEL} -DIPCS_INCLUDE_DIR=${WORKDIR}/uio-src/ipcs_cores/mpu -DIPCS_UIO_LIBRARY=${WORKDIR}/uio-src/mpu/os_uio/libipc-shm.a,-DCONTROLLER_BUILD_IPCS=OFF,ipc-shm"
PACKAGE_ARCH = "${@bb.utils.contains('PACKAGECONFIG', 'ipcs', d.getVar('MACHINE_ARCH'), d.getVar('TUNE_PKGARCH'), d)}"
PACKAGES =+ "${PN}-ipcs"
FILES:${PN}-ipcs = "${ros_prefix}/lib/libcontroller_ipcs.so.*"
FILES:${PN}-dev += "${ros_prefix}/lib/libcontroller_ipcs.so ${ros_prefix}/include/southbound_transport.hpp ${ros_prefix}/include/ipcs_transport.hpp"
RDEPENDS:${PN}-ipcs += "ipc-shm"
RDEPENDS:${PN} += "${@bb.utils.contains('PACKAGECONFIG', 'ipcs', 'ipc-shm', '', d)}"

# Account for changes to the external BSP inputs, including headers.
def ipcs_inputs(d):
    if 'ipcs' not in (d.getVar('PACKAGECONFIG') or '').split():
        return ''
    root = d.getVar('IPCS_SRC')
    if not root:
        bb.fatal("Set IPCS_SRC:pn-controller-gateway to the C1 UIO source tree")
    return ' '.join(root + '/' + name + ':True' for name in (
        'ipcs_cores/mpu', 'mpu/os_uio', 'mpu/hw/ipc-hw.h', 'mpu/os_kernel/ipc-uio.h'))

do_configure[file-checksums] += "${@ipcs_inputs(d)}"
do_configure[cleandirs] += "${WORKDIR}/uio-src"
do_configure:prepend() {
    if [ "${@bb.utils.contains('PACKAGECONFIG', 'ipcs', '1', '0', d)}" = 1 ]; then
        stage_ipcs_uio
        oe_runmake -C "${WORKDIR}/uio-src/mpu/os_uio" libipc-shm.a \
            CC="${CC}" AR="${AR}" CROSS_COMPILE="${TARGET_PREFIX}" \
            PLATFORM_FLAVOR=c1 IPCF_OS=uio IPC_UIO_MODULE_DIR="$module_dir" \
            EXTRA_CFLAGS="-fPIC -Wno-format-security"
    fi
}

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
