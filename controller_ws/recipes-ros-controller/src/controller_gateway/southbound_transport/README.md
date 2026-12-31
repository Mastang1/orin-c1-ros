# IPCS 独立通道测试

`ipcs/stub_test/` 提供 C++11 命令行程序。它直接编译 [EB 生成的 C 配置](ipcs/config/output/src/ipcs_Ip_Cfg.c)，并用[配套头文件](ipcs/config/output/include/ipcs_Ip_Cfg.h)声明的三个回调接收数据。ROS 2 节点继续使用原有模拟反馈。

## WSL 最小替身

在仓库根目录执行以下命令。只需 Python 3、GNU Make、GCC、G++ 和 ar。

```bash
python3 tools/test_ipcs_stub.py -v
cd controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/stub_test
make
./build/stub_test --instance 1 --channel 2 --wait-ms 100
IPCS_STUB_LOOPBACK=1 ./build/stub_test --instance 0 --channel 1 --hex "00 FF 80 0A" --wait-ms 0
```

默认从 `src/ipcs_new_stub/mpu/os_uio/` 编译静态库。出现 `[stub]` 表示本地调用。替身使用静态缓冲区，默认只打印调用。设置 `IPCS_STUB_LOOPBACK=1` 时，发送函数同步调用配置中的接收回调一次，因此可先看到 RX 再看到 TX。此结果只验证本地调用。运行 `make clean` 清理应用产物，替身库可在仓库根目录用 `make -C src/ipcs_new_stub/mpu/os_uio clean` 单独清理。

## 通道与数据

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

## C1 板端 Yocto / UIO

把 `recipes-ros-controller/` 整体放入内网 meta-test 层。在构建机 `local.conf` 中设置真实驱动根目录，包含 `ipcs_cores/mpu/` 和 `mpu/os_uio/`。示例路径请替换为实际值。

```bitbake
IPCS_SRC:pn-ipcs-stub-test = "/path/to/ipcs_new"
```

执行 `bitbake ipcs-stub-test`，将生成的独立包安装到匹配的 C1 镜像。应用 Makefile 用同一变量 `IPCS_SRC` 选择头文件和 UIO 源码，调用所选目录下的 Makefile 构建 `libipc-shm.a`。配方在任务私有的源码副本中编译静态库，工具链由 Yocto 传入。优先使用驱动自带的 `ipc-types.h`。对于仅有 `ipc-shm.h` 的 Linux 目录，[兼容头](ipcs/stub_test/compat/ipc-types.h)提供 C1 0.9.0 配置需要的类型和版本声明。

[配方](../../../ipcs-stub-test/ipcs-stub-test_0.1.0.bb)从目标 `kernel.release` 推导 `${base_libdir}/modules/<kernel.release>/updates`，也可设置 `IPCS_DRIVER_DIR:pn-ipcs-stub-test` 指定板端目录。BSP 需在该目录提供匹配的 `ipc-shm-uio.ko`。本版 UIO 库在初始化时自行加载模块并打开设备，退出时卸载。板端需具备模块和设备访问权限，并确保两侧的共享内存、通道、缓冲池和中断配置一致。

先启动对应的 CM7 固件，在隔离的板端运行 `ipcs-stub-test --instance 0 --channel 1 --wait-ms 5000`，由对端发送约定的数据核对 RX。反向验证时添加 `--hex` 和已约定的十六进制串，核对 CM7 接收记录。若初始化中途失败，先核对内核模块状态和 BSP 日志，再决定如何恢复。完成后停止程序即可，回退时卸载独立包 `ipcs-stub-test`。
