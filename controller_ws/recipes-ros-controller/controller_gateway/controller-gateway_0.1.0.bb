SUMMARY = "ROS 2 bidirectional raw frame gateway"
LICENSE = "CLOSED"

inherit ros_distro_${ROS_DISTRO} ros_component ros_ament_cmake deploy

FILESEXTRAPATHS:prepend := "${THISDIR}/../src:"
SRC_URI = "file://${ROS_BPN} file://offline"
S = "${WORKDIR}/${ROS_BPN}"

DEPENDS += "ament-cmake-native rclcpp std-msgs"
RDEPENDS:${PN} += "rclcpp std-msgs"

require ${THISDIR}/../ipcs-uio.inc
IPCS_INSTANCE ?= "1"
IPCS_CHANNEL ?= "1"
PACKAGECONFIG[ipcs] = "-DCONTROLLER_BUILD_IPCS=ON -DINSTANCE=${IPCS_INSTANCE} -DCHANNEL=${IPCS_CHANNEL} \
                       -DIPCS_INCLUDE_DIR=${WORKDIR}/uio-src/ipcs_cores/mpu \
                       -DIPCS_UIO_LIBRARY=${WORKDIR}/uio-src/mpu/os_uio/libipc-shm.a,\
                       -DCONTROLLER_BUILD_IPCS=OFF,ipc-shm,ipc-shm"
PACKAGE_ARCH = "${@bb.utils.contains('PACKAGECONFIG', 'ipcs', d.getVar('MACHINE_ARCH'), d.getVar('TUNE_PKGARCH'), d)}"

PACKAGES =+ "${PN}-ipcs"
FILES:${PN}-ipcs = "${ros_prefix}/lib/libcontroller_ipcs.so.*"
FILES:${PN}-dev += "${ros_prefix}/lib/libcontroller_ipcs.so"
RDEPENDS:${PN}-ipcs += "ipc-shm"

IPCS_INPUTS = "${IPCS_SRC}/ipcs_cores/mpu:True ${IPCS_SRC}/mpu/os_uio:True \
               ${IPCS_SRC}/mpu/hw/ipc-hw.h:True ${IPCS_SRC}/mpu/os_kernel/ipc-uio.h:True"
do_configure[file-checksums] += "${@bb.utils.contains('PACKAGECONFIG', 'ipcs', d.getVar('IPCS_INPUTS'), '', d)}"
do_configure[cleandirs] += "${WORKDIR}/uio-src"
do_configure:prepend() {
    if ${@bb.utils.contains('PACKAGECONFIG', 'ipcs', 'true', 'false', d)}; then
        stage_ipcs_uio
        oe_runmake -C "${WORKDIR}/uio-src/mpu/os_uio" libipc-shm.a \
            CC="${CC}" AR="${AR}" CROSS_COMPILE="${TARGET_PREFIX}" \
            IPC_UIO_MODULE_DIR="$module_dir" EXTRA_CFLAGS="-fPIC -Wno-format-security"
    fi
}

do_deploy() {
    ${STRIP} --strip-unneeded -o controller_gateway_node.deploy \
        "${D}${ros_prefix}/lib/${ROS_BPN}/controller_gateway_node"
    ${PYTHON} "${WORKDIR}/offline/make_bundle.py" "${D}${ros_prefix}" \
        controller_gateway_node.deploy "${PV}" "${TARGET_ARCH}" "${DEPLOYDIR}"
}
addtask deploy after do_install before do_build
