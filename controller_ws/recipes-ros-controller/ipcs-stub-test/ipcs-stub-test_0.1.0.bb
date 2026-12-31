SUMMARY = "Standalone C++11 IPCS UIO channel test for the C1 board"
LICENSE = "CLOSED"

DEPENDS += "ipc-shm"
RDEPENDS:${PN} += "ipc-shm"
PACKAGE_ARCH = "${MACHINE_ARCH}"

FILESEXTRAPATHS:prepend := "${THISDIR}/../src/controller_gateway/southbound_transport/ipcs:"
SRC_URI = "file://stub_test/Makefile file://stub_test/main.cpp file://stub_test/compat/ipc-types.h \
           file://config/output/include/ipcs_Ip_Cfg.h file://config/output/src/ipcs_Ip_Cfg.c"
S = "${WORKDIR}/stub_test"

# The UIO library embeds the target module directory for use at runtime.
IPCS_SRC ?= ""
IPCS_DRIVER_DIR ?= ""
do_compile[nostamp] = "1"
do_compile[cleandirs] = "${WORKDIR}/uio-src"
EXTRA_OEMAKE += "CC='${CC}' CXX='${CXX}' AR='${AR}' CROSS_COMPILE='${TARGET_PREFIX}'"
EXTRA_OEMAKE += "PLATFORM_FLAVOR='c1' TARGET='ipcs-stub-test' IPCS_EXTRA_CFLAGS='-Wno-format-security'"

do_compile() {
    test -n "${IPCS_SRC}" && test -f "${IPCS_SRC}/mpu/os_uio/ipc-os.c" || \
        bbfatal "Set IPCS_SRC to the C1 UIO source tree"
    module_dir="${IPCS_DRIVER_DIR}"
    if [ -z "$module_dir" ]; then
        sysroot="${RECIPE_SYSROOT}"
        set -- $(find "$sysroot${nonarch_base_libdir}/modules" -name ipc-shm-uio.ko -printf '%h\n')
        test "$#" -eq 1 || bbfatal "Expected one ipc-shm-uio.ko from ipc-shm, or set IPCS_DRIVER_DIR"
        module_dir="${1#$sysroot}"
    fi

    # The library writes objects beside its sources. Stage only its inputs.
    (
        cd "${IPCS_SRC}"
        cp --parents ipcs_cores/mpu/*.h ipcs_cores/mpu/ipc-shm.c ipcs_cores/mpu/ipc-queue.c \
            mpu/os_uio/Makefile mpu/os_uio/ipc-os.c mpu/os_uio/*.h \
            mpu/hw/ipc-hw.h mpu/os_kernel/ipc-uio.h "${WORKDIR}/uio-src/"
    )
    oe_runmake clean
    oe_runmake IPCS_SRC="${WORKDIR}/uio-src" IPCS_DRIVER_DIR="$module_dir"
}

do_install() {
    install -d ${D}${bindir}
    install -m 0755 build/ipcs-stub-test ${D}${bindir}/ipcs-stub-test
}
