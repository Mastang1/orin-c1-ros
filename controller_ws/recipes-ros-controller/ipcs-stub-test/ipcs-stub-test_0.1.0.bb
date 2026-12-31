SUMMARY = "Standalone C++11 IPCS UIO channel test for the C1 board"
LICENSE = "CLOSED"

FILESEXTRAPATHS:prepend := "${THISDIR}/../src/controller_gateway/southbound_transport/ipcs:"
SRC_URI = "file://stub_test/Makefile file://stub_test/main.cpp file://stub_test/compat/ipc-types.h \
           file://config/output/include/ipcs_Ip_Cfg.h file://config/output/src/ipcs_Ip_Cfg.c"
S = "${WORKDIR}/stub_test"

# Absolute path of the real driver sources in the BSP build environment.
IPCS_SRC ?= ""
IPCS_DRIVER_DIR ?= ""
IPCS_KERNEL_RELEASE_FILE = "${STAGING_KERNEL_BUILDDIR}/include/config/kernel.release"
do_compile[depends] += "virtual/kernel:do_shared_workdir"
do_compile[nostamp] = "1"
do_compile[cleandirs] = "${WORKDIR}/uio-src"
EXTRA_OEMAKE += "CC='${CC}' CXX='${CXX}' AR='${AR}' CROSS_COMPILE='${TARGET_PREFIX}'"
EXTRA_OEMAKE += "PLATFORM_FLAVOR='c1' TARGET='ipcs-stub-test' IPCS_EXTRA_CFLAGS='-Wno-format-security'"

do_compile() {
    test -n "${IPCS_SRC}" && test -f "${IPCS_SRC}/mpu/os_uio/ipc-os.c" || \
        bbfatal "Set IPCS_SRC to the C1 UIO source tree"
    driver_dir="${IPCS_DRIVER_DIR}"
    if [ -z "$driver_dir" ]; then
        test -r "${IPCS_KERNEL_RELEASE_FILE}" || bbfatal "Missing target kernel.release"
        release=$(cat "${IPCS_KERNEL_RELEASE_FILE}")
        test -n "$release" || bbfatal "Empty target kernel.release"
        driver_dir="${base_libdir}/modules/$release/updates"
    fi
    # UIO writes objects into its source directory. Keep parallel BSP builds isolated.
    cp -R --no-preserve=ownership "${IPCS_SRC}/ipcs_cores" "${IPCS_SRC}/mpu" "${WORKDIR}/uio-src/"
    oe_runmake clean
    oe_runmake IPCS_SRC="${WORKDIR}/uio-src" IPCS_DRIVER_DIR="$driver_dir"
}

do_install() {
    install -d ${D}${bindir}
    install -m 0755 build/ipcs-stub-test ${D}${bindir}/ipcs-stub-test
}
