# The UIO library embeds the target module directory for use at runtime.
IPCS_SRC ?= ""
IPCS_DRIVER_DIR ?= ""

stage_ipcs_uio() {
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
}
