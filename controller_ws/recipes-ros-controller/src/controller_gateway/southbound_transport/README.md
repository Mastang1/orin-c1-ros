# 南向通信与 IPCS 独立测试

## P3 · 在节点中选择传输实现

[节点](../northbound_transport/src/controller_gateway.cpp)持有抽象接口。[工厂](src/transport_factory.hpp)按构建选项选择实现。默认构建只链接[模拟端](src/simulated_transport.cpp)，独立运行默认静默。仅设置 `R680A_SIMULATE=1` 才启用 50 Hz 模拟底盘。自动测试用 `R680A_SIM_TX_FILE` 指向新文件，按顺序写出逐次提交的原始 11 字节。单元测试用默认构造的模拟端执行 `inject` 和 `take_sent`。

启用 `CONTROLLER_BUILD_IPCS=ON` 后节点直接使用 IPCS，忽略模拟变量。启动等待就绪最多 3 秒。普通接收超时继续等待，未就绪或 IO 错误按日志核对对端并重启节点。退出先停 Orin，再停控制端。原始报文校验失败时向标准错误输出方向、长度和全帧十六进制。托管回调要求驱动保证所报长度可读，超过通道最大池容量的错误描述符只报长度。

## P2 · C++11 传输库

[抽象接口](include/controller_gateway/southbound_transport.hpp)与 [IpcsTransport](ipcs/include/controller_gateway/ipcs_transport.hpp) 分开声明。[实现](ipcs/src/ipcs_transport.cpp)和[帧校验](include/controller_gateway/wire.hpp)独立于 ROS。六类下行、三类上行均使用宏 `INSTANCE`、`CHANNEL` 指定的同一托管通道，默认 `1/1`。当前 EB 配置中该实例对应 M7_1，TX/RX 中断为 11/10，通道 1 的池大小为 16、256、4096 字节。驱动初始化全部实例，只等待所选实例就绪。无此通道、非托管或无接收中断时，`open()` 在初始化前返回 `no_route`。

按每个托管缓冲区一帧完整原始数据处理。下行 11 字节，上行 24、19 或 8 字节，CM7 必须按实际帧长申请足够大的池。待实板核对固件、内存布局、中断及此帧边界。

- `open()` → `wait_ready(timeout)` 后由一个发送者逐次 `send`，一个消费者调用 `receive`。超时单位为毫秒，0 表示立即检查。发送成功表示本地提交。申请返回空指针时报告 `no_buffer`，具体原因需结合驱动日志。
- 接收回调按字节复制、归还远端缓冲区，再交付自有副本。非目标托管通道也归还。坏帧返回 `invalid_frame`。64 个事件槽满时丢弃新事件并报告 `queue_full`，随后允许队首出队。仅 `ok` 时读取 `out.bytes` 前 `out.length` 字节。检测到对端未就绪时清空旧队列，重新调用 `wait_ready`。
- 发送提交失败后停止新收发，避免重发及误归还本地缓冲区。调用 `stop(timeout)` 唤醒等待者，等在途发送和回调退出后释放驱动。超时可再等，析构会等待清理结束。
- 本版 UIO 全局管理所有实例，单进程只打开一次。初始化失败时部分映射可能已经解除，适配器禁止盲目释放和重试。正常释放后本版 UIO 仍保留文件打开标志。重启前须核对模块和设备状态，避免与独立通道测试同时占用实例。

### WSL 验证

在正式工作区的 Ubuntu 22.04 终端执行。测试使用本地 `src/ipcs_new_stub` 的声明和可控的 C 函数替身，经过 EB 注册的真实回调入口。模拟节点通过相同接口调用南向模拟端。

```bash
source /opt/ros/humble/setup.bash
cd controller_ws
colcon build --base-paths recipes-ros-controller/src --packages-select controller_gateway --cmake-args -DBUILD_TESTING=ON -DCONTROLLER_BUILD_IPCS=OFF -DINSTANCE=1 -DCHANNEL=1
colcon test --packages-select controller_gateway --return-code-on-test-failure --ctest-args -R test_ipcs_transport --output-on-failure
colcon test-result --verbose
```

查看 [12 项测试](ipcs/test/test_ipcs_transport.cpp)。可把上述两个宏改为 `0/1` 检查另一回调入口，测试结束后按上面的命令恢复 `1/1`。仅部署控制端源码时可以省略本地替身。

### BSP 与 Yocto

在内网构建机完整导入 `recipes-ros-controller/`，保留共用的 `ipcs-uio.inc`。在已有 Humble、Scarthgap、`ipc-shm` 配方的环境中设置 `local.conf`，替换为构建机的真实驱动源码路径。

```bitbake
PACKAGECONFIG:append:pn-controller-gateway = " ipcs"
IPCS_SRC:pn-controller-gateway = "/path/to/ipcs_new"
IPCS_INSTANCE:pn-controller-gateway = "1"
IPCS_CHANNEL:pn-controller-gateway = "1"
```

执行 `bitbake controller-gateway`。如 sysroot 无唯一的 `ipc-shm-uio.ko`，设置 `IPCS_DRIVER_DIR:pn-controller-gateway` 为板上模块所在绝对目录。配置阶段只在任务私有副本编译带 `-fPIC` 的 UIO 静态库。内核模块由 `ipc-shm` 提供。用 `oe-pkgdata-util list-pkg-files controller-gateway-ipcs` 核对独立包中的 `libcontroller_ipcs.so.1`，头文件在开发包。移除该选项并重建即可回到默认模拟构建。

有匹配 BSP 头文件与可链接的用户态库时，目标板也可在控制端工作区执行 `colcon build --cmake-args -DCONTROLLER_BUILD_IPCS=ON -DIPCS_INCLUDE_DIR=/path/to/include -DIPCS_UIO_LIBRARY=/path/to/libipc-shm.a -DINSTANCE=1 -DCHANNEL=1`。开启后节点内含 IPCS 适配器和静态 UIO 库。须另行提供匹配的内核模块，不要与下方独立程序同时运行。

## IPCS 独立通道测试

`ipcs/stub_test/` 提供 C++11 命令行程序。它直接编译 [EB 生成的 C 配置](ipcs/config/output/src/ipcs_Ip_Cfg.c)，并用[配套头文件](ipcs/config/output/include/ipcs_Ip_Cfg.h)声明的三个回调接收数据。独立测试程序不运行 ROS 2 节点。

### WSL 最小替身

在仓库根目录执行以下命令。只需 Python 3、GNU Make、GCC、G++ 和 ar。

```bash
python3 tools/test_ipcs_stub.py -v
cd controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/stub_test
make
./build/stub_test --instance 1 --channel 2 --wait-ms 100
IPCS_STUB_LOOPBACK=1 ./build/stub_test --instance 0 --channel 1 --hex "00 FF 80 0A" --wait-ms 0
```

默认从 `src/ipcs_new_stub/mpu/os_uio/` 编译静态库。出现 `[stub]` 表示本地调用。替身使用静态缓冲区，默认只打印调用。设置 `IPCS_STUB_LOOPBACK=1` 时，发送函数同步调用配置中的接收回调一次，因此可先看到 RX 再看到 TX。此结果只验证本地调用。运行 `make clean` 清理应用产物，替身库可在仓库根目录用 `make -C src/ipcs_new_stub/mpu/os_uio clean` 单独清理。

### 通道与数据

| 实例 | 通道 | 接收回调 | 最大字节数 |
|---|---|---|---|
| 0、1 | 0 | `sysTestUnmChanCb` | 固定 256 |
| 0 | 1 | `demoIpcDataCb` | 2048 |
| 0 | 2、3、4 | `sysTestMngChanCb` | 分别 4096、1024、4096 |
| 1 | 1、2、3 | `sysTestMngChanCb` | 分别 4096、1024、4096 |

- `--instance` 和 `--channel` 使用十进制编号。省略 `--hex` 时只监听。指定后发送一次，支持连续十六进制或用空格分隔的字节对。请按对端已约定的通道和报文内容发包。
- 托管通道按实际长度发送，接收后复制并归还远端缓冲区。0 号通道的通知没有长度参数，发送时将剩余空间补零，接收时显示完整 256 字节。
- 配置会初始化两个实例，程序仅显示所选通道，其他托管通道收到的缓冲区也会归还。每次只运行一个占用这些实例的程序。就绪等待上限为 3 秒，之后按 `--wait-ms` 监听，默认 1000 毫秒，范围 0 至 3600000。SIGINT 或 SIGTERM 会触发退出和释放。
- 退出码 0 表示调用完成，1 表示驱动或收发错误，2 表示参数错误。实板收发应同时核对对端日志、字节和长度。TX 只表示本地提交成功，监听超时允许零条 RX。

### C1 板端 Yocto / UIO

把 `recipes-ros-controller/` 整体放入内网 meta-test 层。在构建机 `local.conf` 中设置真实驱动根目录，包含 `ipcs_cores/mpu/` 和 `mpu/os_uio/`。示例路径请替换为实际值。

```bitbake
IPCS_SRC:pn-ipcs-stub-test = "/path/to/ipcs_new"
```

执行 `bitbake ipcs-stub-test`。[配方](../../../ipcs-stub-test/ipcs-stub-test_0.1.0.bb)通过 `DEPENDS` 和 `RDEPENDS:${PN}` 声明对 `ipc-shm` 的构建和运行依赖。`ipc-shm` 独立构建并提供内核模块。测试工程只复制 UIO 用户态库所需的源码、头文件和 `mpu/os_uio/Makefile` 到任务私有目录，指定 `libipc-shm.a` 目标，静态链接 C++11 demo。测试包只安装 `${bindir}/ipcs-stub-test`。

优先使用驱动自带的 `ipc-types.h`。对于仅有 `ipc-shm.h` 的 Linux 目录，[兼容头](ipcs/stub_test/compat/ipc-types.h)提供 C1 0.9.0 配置需要的类型和版本声明。

把测试包及其依赖装入匹配的 C1 镜像。UIO 库需要在编译时写入板端模块目录。配方默认在 `${RECIPE_SYSROOT}${nonarch_base_libdir}/modules/` 下查找唯一的 `ipc-shm-uio.ko`，去掉构建机的 sysroot 前缀。若 BSP 未将模块导出到 sysroot，或存在多个版本，在 `local.conf` 中设置 `IPCS_DRIVER_DIR:pn-ipcs-stub-test` 为板端存放该文件的绝对目录。确认板端有同版本、未压缩的 `ipc-shm-uio.ko`。

本版 UIO 库在初始化时自行加载模块并打开设备，退出时卸载。板端需具备模块和设备访问权限，并确保两侧的共享内存、通道、缓冲池和中断配置一致。

先启动对应的 CM7 固件，在隔离的板端运行 `ipcs-stub-test --instance 0 --channel 1 --wait-ms 5000`，由对端发送约定的数据核对 RX。反向验证时添加 `--hex` 和已约定的十六进制串，核对 CM7 接收记录。若初始化中途失败，先核对内核模块状态和 BSP 日志，再决定如何恢复。完成后停止程序即可，回退时卸载独立包 `ipcs-stub-test`。
