SUMMARY = "Standalone C++11 IPCS UIO channel test for the C1 board"
LICENSE = "CLOSED"

DEPENDS += "ipc-shm"
RDEPENDS:${PN} += "ipc-shm"
PACKAGE_ARCH = "${MACHINE_ARCH}"

FILESEXTRAPATHS:prepend := "${THISDIR}/../src/controller_gateway/southbound_transport/ipcs:"
SRC_URI = "file://stub_test/Makefile file://stub_test/main.cpp file://stub_test/compat/ipc-types.h \
           file://config/output/include/ipcs_Ip_Cfg.h file://config/output/src/ipcs_Ip_Cfg.c"
S = "${WORKDIR}/stub_test"

require ${THISDIR}/../ipcs-uio.inc
do_compile[nostamp] = "1"
do_compile[cleandirs] = "${WORKDIR}/uio-src"
EXTRA_OEMAKE += "CC='${CC}' CXX='${CXX}' AR='${AR}' CROSS_COMPILE='${TARGET_PREFIX}'"
EXTRA_OEMAKE += "PLATFORM_FLAVOR='c1' TARGET='ipcs-stub-test' IPCS_EXTRA_CFLAGS='-Wno-format-security'"

do_compile() {
    stage_ipcs_uio
    oe_runmake clean
    oe_runmake IPCS_SRC="${WORKDIR}/uio-src" IPCS_DRIVER_DIR="$module_dir"
}

do_install() {
    install -d ${D}${bindir}
    install -m 0755 build/ipcs-stub-test ${D}${bindir}/ipcs-stub-test
}
