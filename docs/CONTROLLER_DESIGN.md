# R680A 详细设计 · 主控板 ROS 2 与南向双向转发

主控板 Linux 工程位于 `controller_ws`，包与节点名为 `controller_gateway`。话题的 `in` 和 `out` 以主控板为参照。下行将 Orin NX 的有效指令交给南向传输，上行将南向收到的有效反馈发布给 Orin NX。位置积分和业务发布由 Orin 负责。

[第 8 节](#gateway-p3)给出 P3 时序、路由和验收条件。[阶段审核](../plan.md)及[验证记录](../progress.md)分别维护。板端 UIO、CM7 及双板实测待验证。下文源码路径相对于 `controller_ws/recipes-ros-controller/src/controller_gateway/`。

## 1. 边界与对应位置

这是从零建立的工程。没有旧主控板串口文件需要修改，以下用实际文件和函数定位。表中行号全部指向可核对的 **Orin 厂家调用点**，基线 `a25ef67`，相对路径为 `src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp`。

| 原通信行为 | Orin 对应位置 | 主控板的实现位置与职责 |
|---|---|---|
| 串口打开、就绪 | 836–847 | `ControllerGateway` 先打开南向传输，等对端就绪后再建立 ROS 端点和接收线程 |
| 接收 Orin 每次写入 | 83、130、179、216、426、446、474、492、880、907 | `on_command` 按次校验、分类和分发，保留重复及双写 |
| 向 Orin 提供可逐字节读取的反馈 | 513、515–543、602–652 | `receive_feedback` 按南向接收顺序发布，一帧一条消息 |
| 停车、收臂、关闭 | 880、907、914 | 先停止 Orin，确认主控板收到并提交两次写入后再停止网关 |

第 19–27 行给出 BCC 的异或算法，头文件 `include/turn_on_wheeltec_robot/wheeltec_robot.h` 第 63–87、147 行给出头尾、帧长、换算常量和发送数组。可对照 `references/vendor/R680A运动底盘与机械臂开发手册_20260806.pdf` 第 16–20 页反馈、第 20–21 页底盘指令和第 22 页机械臂协议。第 22 页的 10 字节是有效帧，传输须保留原调用额外写出的第 11 字节。

## 2. 工程和 ROS 2 接口

<a id="gateway-layout"></a>

### 2.1 南北向分层

包根为 `controller_ws/recipes-ros-controller/src/controller_gateway/`。南北向标识通信对端，两侧都能收发。上下行标识报文在整车中的传递方向。

| 通信侧 | 对端与职责 | 当前状态 |
|---|---|---|
| 北向 `northbound_transport/` | 面向 Orin NX，负责 ROS 2 订阅、发布和生命周期 | 一条执行器线程处理指令，独立线程接收反馈 |
| 南向 `southbound_transport/` | 面向 CM7，管理就绪、缓冲区、收发和停止 | 编译时选择 IPCS 或模拟实现，两者共用[五个操作](#southbound-p1) |

下行分类和上行校验共用 `wire.hpp`。北向节点没有速度缓存或反馈定时器。仅隔离测试中的模拟对端可主动产生底盘反馈。

```text
controller_gateway/
├── main.cpp
├── CMakeLists.txt
├── package.xml
├── northbound_transport/
│   ├── CMakeLists.txt
│   ├── include/controller_gateway/
│   │   ├── run.hpp
│   │   └── controller_gateway.hpp
│   ├── src/
│   │   ├── run.cpp
│   │   └── controller_gateway.cpp
│   └── test/
│       ├── test_controller_gateway.cpp
│       └── test_frame_codec.cpp
└── southbound_transport/
    ├── README.md
    ├── CMakeLists.txt
    ├── include/controller_gateway/
    │   ├── southbound_transport.hpp
    │   ├── simulated_transport.hpp
    │   ├── wire.hpp
    │   └── frame_error.hpp
    ├── src/
    │   ├── transport_factory.hpp
    │   └── simulated_transport.cpp
    └── ipcs/
        ├── CMakeLists.txt
        ├── include/controller_gateway/ipcs_transport.hpp
        ├── src/
        ├── test/
        ├── config/
        └── stub_test/
```

包根只保留一个 C++ 入口 `main.cpp`，调用 `controller::northbound::run(argc, argv)` 并返回退出码。`package.xml` 和 `CMakeLists.txt` 保留在包根供 colcon 与 BitBake 共用。整个目录只注册一个 ament 包，南北向模块不另建 ROS 包或节点。

[第 8.1 节](#p3-files)列出修改位置与各模块职责。

### 2.2 构建与话题

包根查找 `ament_cmake`、`rclcpp`、`std_msgs` 和线程库。北向静态库使用 C++17，南向接口使用 C++11。节点安装到 `lib/controller_gateway/controller_gateway_node`。默认链接 `simulated_transport`。目标板在匹配的 BSP 环境中启用 `CONTROLLER_BUILD_IPCS` 时，节点直接链接 IPCS 对象和 UIO 库，另安装共享库和头文件。见[南向构建说明](../controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md)。

安装包只需要本端工程及已声明依赖。不编译车辆驱动、`serial`、`stepper_arm` 或自定义消息包。开发时控制端限定 `--base-paths recipes-ros-controller/src`，Orin 限定 `--base-paths src`，交付时两块板各自只含本端源码，直接执行 `colcon build`。

下表是本项目的设计默认值，厂家串口协议没有规定 ROS 话题名、消息类型、QoS 和模拟频率。

| 话题 | 唯一发布端 → 订阅端 | 一条消息承载什么 |
|---|---|---|
| `/controller/in/command_frame` | Orin `/r680a_frame_port` → 主控板 `/controller_gateway` | 一次原 `write` 的全部字节，现有调用均为 11 字节 |
| `/controller/out/feedback_frame` | 主控板 `/controller_gateway` → Orin `/r680a_frame_port` | 一条消息含一个 24、19 或 8 字节有效帧。分段及连帧仅用于独立测试 Orin 字节流解析 |

- 两端均用 `std_msgs/msg/UInt8MultiArray`，只用 `data`，`layout.dim` 为空、`data_offset=0`。不加序号、长度、时间戳、确认位或第三个板间话题。Humble 本机的 `share/std_msgs/msg/UInt8MultiArray.msg` 标注此示例类型已弃用。本版为复用现有依赖和透明传字节选用它，两端须同时确认类型可用。
- 两端请求相同的 `rclcpp::QoS(rclcpp::KeepAll()).reliable().durability_volatile()`。每个方向只允许一个数据源。发现前的消息不回放，不在应用层重发。DDS 资源和阻塞时间受中间件限制，持续积压时必须记录故障，不能宣称绝对无丢包。
- 话题可由两端同时设置 `R680A_FRAME_TX`、`R680A_FRAME_RX` 覆盖。必须为绝对话题名，重映射后也须互异。测试先确认匹配，再给业务输入。

### 2.3 内网部署

`controller_ws/recipes-ros-controller/` 整个目录可解压到 `meta-test/`。[配方](../controller_ws/recipes-ros-controller/controller_gateway/controller-gateway_0.1.0.bb) 在 `controller_gateway/` 内用 `${THISDIR}/../src:` 查找 ROS 包。构建和板端安装共用同一份源码，无需改 CMake。保留标准 `ros_ament_cmake` 的包和镜像安装路径。

- `do_deploy` 在 `do_install` 后对可执行文件副本去除调试信息，不改变常规 ROS 软件包。打包器核对版本与 ELF 架构，选取程序、ament 包索引和 `package.xml`，加入安装工具、校验清单及说明，在 `${DEPLOYDIR}` 生成归档与校验文件。Yocto 的 `deploy` 类将它们发布到 `${DEPLOY_DIR_IMAGE}`。
- 板端用 Python 3.9+ 标准库校验和管理安装。每个版本位于 `/opt/controller/<版本号>-<摘要>/`。持有目录锁时先写入同文件系统临时目录，再切换 `current` 链接。`setup.sh` 把活动目录放在 `AMENT_PREFIX_PATH` 首位。已部署的 Humble 负责动态库和消息类型。
- 节点手动启动。保留旧版本以供切换，卸载前核对文件集合与摘要，拒绝越界版本名、外来链接或额外文件。板端手册见 [README](../controller_ws/recipes-ros-controller/controller_gateway/files/offline/README.md)。

## 3. 下行接收与分发

### 3.1 消息到达

1. `on_command` 先检查 `layout` 和 `data.size()==11`，再完整复制到定长数组。校验失败时，`report_invalid` 在标准错误输出方向、实际长度和全部可读字节，包含中间和尾部的零值。例如 `Invalid command frame len=2 hex=7B 00`。
2. `wire::classify_command` 对原始字节分类。只有通过校验的帧才进入 `filter`。保留的 `local` 分支处理后直接返回，当前所有有效帧走 `forward`。
3. 同一次回调调用一次 `send(kind, frame)`。失败记录类别和状态。正常收发不逐帧打印，逐字节验收使用[第 8.4 节](#p3-checks)的采集记录。

### 3.2 识别顺序与有效性

以下下标从 0 开始，区间含两端，表内字节均为十六进制。先验证当前 10 个原写入点共同的实际长度 11。识别依据是接收到的字节，不能假设知道 Orin 调用了哪个函数。

- 机械臂以 `AA` 开头，`[8]=XOR[0..7]` 且 `[9]=BB`。`[1..6]` 是三组关节量，`[7]` 是夹爪，`[10]` 原样保留。
- `7B` 类先验证 `[9]=XOR[0..8]`。安全设置有特殊帧尾，其余帧尾均为 `7D`。按下表自上而下匹配，全部不符则拒绝。

| 来源 | 可识别的字节条件 | 分类 |
|---|---|---|
| 安全设置，第 462–474 行 | `[1]=00`，`[2]=B1/B0`，`[3..8]` 全零。第 471 行未执行尾赋值，`[10]` 可为 `00` 或 `7D` | `security` |
| 速度，第 101–130 行 | `[1]` 和 `[2]` 各为 00 或 01。`[3..4]`、`[5..6]`、`[7..8]` 依次为 X、Y 线速度和 Z 角速度 | `velocity` |
| 灯光，第 70–83 行 | `[1]=04`，`[2]=00/01`，`[3..5]` 为 RGB，`[6..8]` 全零 | `rgb` |
| 升降，第 202–216 行 | `[1]=05`，`[2]=00`，`[3..4]` 高度，`[5..8]` 全零 | `lift` |
| 回充设置，第 413–426 行 | `[1]=01`，`[2]=A1/A0`，`[3..8]` 全零 | `recharge` |

第 446 行回充取消后的第二条及第 492 行安全状态帧可与普通零速帧完全相同。逐条按字节识别，不能根据前一条推断来源。`AutoRecharge` 第 410 行直接接收 `Int8`，超出 0/1 时可能与其他操作码重叠，按实际字节匹配。

## 4. WSL 模拟上行

### 4.1 状态与节拍

默认构建使用 `SimulatedTransport`。节点默认使用 `passive` 模式，不自动产生反馈。单元测试用 `manual` 模式的 `inject` 注入上行，`take_sent` 取出下行。手工注入与捕获队列各最多 64 条。无注入时上行静默。

只有 `R680A_SIMULATE=1` 启用模拟底盘源。就绪后首帧可立即取得，随后 `receive` 依据单调时钟每 20 ms 产生一帧，落后时跳过已错过的周期。初始速度全零，`send` 将有效速度帧的 `[3..8]` 原样复制到模拟底盘的 `[2..7]`。其余命令不改变速度。两字节量为大端有符号整数，除以 1000 后为 m/s 或 rad/s。此模式可通过测试专用 `R680A_SIM_TX_FILE` 独占新建下行记录文件。

### 4.2 底盘反馈编码

第 602–652 行原解析器接收下表的 24 字节。示例采用固定的静态 IMU 和电压，只测试解析与发布。转向速度来自底盘字段，静态陀螺仪不能用于验证转向姿态精度。

| 偏移 | 字节数 | 内容与默认值 | Orin 读取位置 |
|---|---|---|---|
| 0、1 | 2 | `7B`、停止标志 `00` | 519、615 |
| 2–7 | 6 | `vx_raw`、`vy_raw`、`wz_raw` 各 2 字节，单位同下行 | 616–620、44–52 |
| 8–13 | 6 | 加速度 X、Y、Z 原始值为 0、0、16384，Z 为 `40 00` | 624–626、632–634，除以 1671.84 |
| 14–19 | 6 | 三轴角速度原始值均为 0 | 627–629、639–641，乘以 0.00026644 |
| 20–21 | 2 | `5D C0`，24000 mV | 645–648，得到 24.0 V |
| 22、23 | 2 | `XOR[0..21]`、`7D` | 520、605–611 |

正常周期只发这一类。兼容性回放还需覆盖第 572–599 行的 19 字节测距帧（`FA`，下标 17为 `XOR[0..16]`，尾 `FC`）与第 546–569 行的 8 字节回充帧（`7C`，下标 6 为 `XOR[0..5]`，尾 `7F`）。测试回放时停止常规定时源，使用同一上行通道和唯一发布者。避免把 Orin 的前一字节同步条件改成按消息边界判帧。

### 4.3 离线测试向量

下列均为按代码推算的期望值。每一行独立表示一次下行写入或一次周期上行。比较静止和直行两条反馈，变化应限于速度和 BCC。

```text
初始静止反馈     7B 00 00 00 00 00 00 00 00 00 00 00 40 00 00 00 00 00 00 00 5D C0 A6 7D
X = 0.25 下行    7B 00 00 00 FA 00 00 00 00 81 7D
X = 0.25 反馈    7B 00 00 FA 00 00 00 00 00 00 00 00 40 00 00 00 00 00 00 00 5D C0 5C 7D
Z = -0.50 下行   7B 00 00 00 00 00 00 FE 0C 89 7D
Z = -0.50 反馈   7B 00 00 00 00 00 FE 0C 00 00 00 00 40 00 00 00 00 00 00 00 5D C0 54 7D
第一条安全开启   7B 00 B1 00 00 00 00 00 00 CA 00
随后安全状态     7B 00 01 00 00 00 00 00 00 7A 7D
退出停车         7B 00 00 00 00 00 00 00 00 7B 7D
退出收臂         AA 00 00 06 22 01 87 00 08 BB 7D
```

速度示例均假设回充与安全标志为 0。安全示例假设新建实例首次写入。转向例中 `FE 0C` 解码为 -500。机械臂输入 `[0.5,0,0,0]` 在全新实例中预期 `AA 01 F4 00 00 00 00 00 5F BB 00`，若前一帧为普通速度，仅最后的 `00` 变成 `7D`。在任一场景原值重复且未触发写入时，日志也不得多出下行。

## 5. 构建与联调

**仅用于隔离模拟。** 在 WSL 直接进入共享仓库的 `controller_ws/`，使用 `recipes-ros-controller/src/`。实际目标板只带本端源码，禁止从 Orin 或 WSL 复制编译产物。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development/controller_ws
source /opt/ros/humble/setup.bash
colcon list --base-paths recipes-ros-controller/src --names-only
colcon build
source install/setup.bash
ros2 pkg prefix controller_gateway
ros2 pkg executables controller_gateway
# 自动化测试也只在本机隔离域中运行
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
colcon test --packages-select controller_gateway
colcon test-result --verbose
```

应只列出本端包，安装前缀在本端 `install/`，可执行文件位于 `install/controller_gateway/lib/controller_gateway/controller_gateway_node`。测试也应使用与实车隔离的环境。WSL 先在主控板终端启动，再按 `docs/ORIN_DESIGN.md` 第 6 节启动改造版 Orin。

```bash
# 仅用于同一 WSL 实例内的独占模拟域
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
unset R680A_FRAME_TX R680A_FRAME_RX
R680A_SIMULATE=1 ros2 run controller_gateway controller_gateway_node
```

新开观察终端加载 Humble，设置相同的模拟域。只在无真车、无其他发布者的环境观察。两块独立板联调时，改用隔离网络，并在两端关闭仅本机通信的限制。

```bash
source /opt/ros/humble/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
ros2 node info /controller_gateway
ros2 topic info -v /controller/in/command_frame
ros2 topic info -v /controller/out/feedback_frame
ros2 topic hz /controller/out/feedback_frame
```

| 用例 | 通过条件 |
|---|---|
| 静默启动与发现 | 两通道方向、类型、QoS 均匹配。上行静止，下行 0 条。先等连续有效帧同步，再查 `odom`、`imu/data_raw` 和每 12 个已接受底盘帧一次的 `PowerVoltage` |
| 直行、倒车、转向、停车 | 每次有效速度在后续定时反馈中对应到正确字节。Orin 产生相应速度和积分方向，零速后停止增长。不得要求静态 IMU 与转向动态一致 |
| 重复、双写、机械臂和坏帧 | 比对南向记录，重复及双写各自保留。收臂和普通机械臂保留完整 11 字节。损坏帧有完整错误记录且不发送 |
| 停流与恢复 | 测试夹具模拟上行停流超过 2 秒，Orin 不注入字节且主循环仍可处理命令。恢复后按剩余字节接续。不改变原协议来辅助测试 |
| 正常退出 | 保持主控板运行，先停止 Orin，确认停车与收臂各一条且顺序正确。再停主控板。分别记录发布、接收和异常 |

联调证据要标明提交、执行平台、ROS 版本、中间件、测试域、实际周期与抖动、完整收发日志及差异。WSL、主控板和 Orin 的构建与运行结果分开记录。部署与回退见 `docs/USER_GUIDE.md`。

<a id="ipcs-plan"></a>

## 6. IPCS 传输库与板级约束

对应[需求 IPCS-01](REQUIREMENTS.md#ipcs-01)。改造范围限于主控板，保留 Orin 上层逻辑、ROS 帧格式和收发时机。

```text
下行  Orin → 北向 ROS 2 收帧 → 校验与路由 → 南向 IPCS 发送 → CM7
上行  Orin ← 北向 ROS 2 发布 ← 帧边界与校验 ← 南向 IPCS 接收 ← CM7
```

### 6.1 板级接口核对

用户已确认所有帧共用 `INSTANCE`、`CHANNEL` 指定的通道，默认均为 1。[P2 实现](../controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/src/ipcs_transport.cpp)使用 EB 托管通道和中断回调。交付实板前仍须对照 BSP、CM7 实际配置。

- 确认 SoC、UIO 或 CDEV、内核模块、用户态库和头文件来源，以及内网 Yocto 如何提供构建依赖。WSL 路径不能写入配方。
- 按六类下行指令和三类上行反馈记录实例、通道、方向、managed 或 unmanaged、缓冲区容量、帧边界和通知方式。核对共享内存布局、中断 ID 与对端核。若有传输封装，明确其与原始帧的边界。
- 确认同一实例的线程归属、对端重启行为、发送失败后的缓冲区所有权和回收方法。示例的逐包等待回显不作为业务握手。

### 6.2 分阶段技术检查项

[P1](#southbound-p1) 定义五个操作。P2 在 `southbound_transport/ipcs/` 封装驱动生命周期，WSL 使用独立的替身测试。P3 的北向接入、模拟验证与实板验收条件见[第 8 节](#gateway-p3)。

### 6.3 接口核对依据

以下行号相对本机 `src/ipcs_new/`，仅用于定位。实际通道类型由第 6.1 节确定。

- `ipcs_cores/mpu/ipc-shm.h:249–256,335–347` 声明 `ipcsShmInit`、`ipcsShmFree`、`ipcsShmIsRemoteReady` 和 `ipcsShmPollChannels`。就绪检查成功返回 0。
- managed 通道见同一头文件第 135–136、269–296 行。发送侧申请 `ipcsShmAcquireBuf`，按实际长度写入并调用 `ipcsShmTx`。接收回调先复制到自有存储，再对收到的缓冲区调用一次 `ipcsShmReleaseBuf`，异常报文也应归还。不要把该接收释放接口直接用于本地发送失败的缓冲区，见 `ipc-shm.c:847–928`。
- unmanaged 通道见同一头文件第 148–149、309–323 行。初始化后一次获取本地内存，用 `ipcsShmUnmanagedTx` 通知对端。回调没有长度参数，必须事先明确有效长度与读写同步方式。
- `mpu/test/sample_user/sample.c:89–96,173–199,281–305,393` 可对照初始化、接收归还、发送及退出。驱动 README 说明单生产者、单消费者约束，禁止让多个回调并发操作同一发送队列。

<a id="southbound-p1"></a>

## 7. P1 南向通信抽象接口（C++11）

上层持有 `std::shared_ptr<ISouthboundTransport>` 并调用五个操作。工厂按构建选项创建 `IpcsTransport` 或 `SimulatedTransport`。单元测试可以直接注入实现，IPCS 适配层另用 C 驱动替身测试。

### 7.1 公共接口

```cpp
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace controller {
namespace southbound {

using Timeout = std::chrono::milliseconds;
enum class CommandKind { velocity, arm, rgb, lift, recharge, security };
using CommandFrame = std::array<std::uint8_t, 11>;

struct FeedbackFrame {
    std::array<std::uint8_t, 24> bytes{};
    std::size_t length = 0;
};

enum class Status {
    ok, invalid_argument, invalid_state, not_ready, timeout, invalid_frame,
    no_route, queue_full, no_buffer, submission_unknown, stopped, io_error
};

class ISouthboundTransport {
public:
    virtual ~ISouthboundTransport() noexcept = default;

    virtual Status open() noexcept = 0;
    virtual Status wait_ready(Timeout timeout) noexcept = 0;
    virtual Status send(CommandKind kind, const CommandFrame& frame) noexcept = 0;
    virtual Status receive(FeedbackFrame& out, Timeout timeout) noexcept = 0;
    virtual Status stop(Timeout timeout) noexcept = 0;
};

}  // namespace southbound
}  // namespace controller
```

### 7.2 实现类声明

以 IPCS 为例，具体类单独声明，驱动资源封装在私有的 `State` 中。模拟类按同样的签名实现五个操作。

```cpp
#include <memory>

namespace controller {
namespace southbound {

class IpcsTransport final : public ISouthboundTransport {
public:
    IpcsTransport();
    ~IpcsTransport() noexcept override;

    Status open() noexcept override;
    Status wait_ready(Timeout timeout) noexcept override;
    Status send(CommandKind kind, const CommandFrame& frame) noexcept override;
    Status receive(FeedbackFrame& out, Timeout timeout) noexcept override;
    Status stop(Timeout timeout) noexcept override;

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace southbound
}  // namespace controller
```

### 7.3 调用约定

| 操作 | 参数与结果 |
|---|---|
| `open()` → `wait_ready(timeout)` | 初始化资源并等待对端就绪。等待单位为毫秒，0 表示立即检查，负值返回 `invalid_argument`。未就绪时收发返回 `not_ready` |
| `send(kind, frame)` | 单一发送者按调用顺序提交。类型给出逻辑路由，原始 11 字节只借用到返回。立即尝试一次，成功表示本地提交。失败或结果未知均不自动重发 |
| `receive(out, timeout)` | 一个消费者按接纳顺序取帧，可与发送并行。仅 `ok` 时更新 `out`。帧头与有效长度依次为底盘 `7B` / 24、测距 `FA` / 19、回充 `7C` / 8。只消费前 `length` 字节。无新帧返回 `timeout`，断流不重放。队满拒绝新帧并报告 `queue_full` |
| `stop(timeout)` | 停止接纳，唤醒等待者并使其返回 `stopped`。在途操作和回调退出后释放资源，成功后重复调用返回 `ok`。超时返回 `timeout` 并保留仍在使用的资源，可再次调用 |

所有者在外部调用线程退出后销毁对象。若尚未调用 `stop` 或停止超时，实现类的析构函数负责等待内部回调退出并释放剩余资源。每项资源只释放一次。

**帧边界**　按[第 3.2 节](#32-识别顺序与有效性)及[协议参考](../refs/up-down-frames.md)检查实际长度、头尾和 BCC。类型冲突或坏帧拒绝交付。保留机械臂第 11 字节、安全帧特殊尾、重复写入和停车后收臂的次序。现有分类器将 `7B 01 00 …` 归入速度，`02/03/FF` 的业务映射待确认。

**替换检查**　相同调用方分别注入两种实现，核对下表。底层回调只向实现内部移交数据，公共接口不暴露 ROS 消息或驱动资源。

| 核对项 | `IpcsTransport` | `SimulatedTransport` |
|---|---|---|
| 发送 | 把六种逻辑类型映射到已确认的路由，逐次提交原帧 | 逐次记录类型和全部字节，比对顺序与次数 |
| 接收与停止 | 复制后按所有权归还缓冲区，等在途回调结束再释放 | 注入 24、19、8 字节反馈和断流，核对顺序、超时、停止唤醒 |

<a id="gateway-p3"></a>

## 8. P3 南北向集成

<a id="p3-files"></a>

### 8.1 入口、线程和修改位置

| 位置 | 职责 |
|---|---|
| `main.cpp`、`northbound_transport/src/run.cpp` | 入口调用 `run`，工厂创建传输对象并注入节点。单线程 `spin` 返回后停止节点 |
| 根目录与南北向 `CMakeLists.txt`、`southbound_transport/src/transport_factory.hpp` | 构建时二选一。实板节点只用 IPCS，不读模拟开关。启动失败返回非零 |
| `northbound_transport/src/controller_gateway.cpp` | `open()` 成功后等就绪最多 3000 ms，再创建发布者、订阅者和接收线程。下行由 `on_command` 和 `filter` 负责，上行由 `receive_feedback` 负责 |
| `southbound_transport/include/controller_gateway/{wire,frame_error}.hpp` | 共用指令分类、反馈校验、BCC 和坏帧输出，替代北向独立编解码器 |
| `southbound_transport/ipcs/src/ipcs_transport.cpp` | 单一托管通道提交、接收回调、缓冲区归还和事件队列 |
| `southbound_transport/src/simulated_transport.cpp` | WSL 注入、捕获以及可选的 50 Hz 底盘源 |

### 8.2 下行时序与路由

```mermaid
sequenceDiagram
    participant O as Orin NX
    participant N as 北向 on_command
    participant S as 南向 send
    participant C as CM7
    O->>N: 一条 ROS 2 指令
    N->>N: 检查布局、长度和 classify_command
    alt 无效
        N->>N: stderr 记录坏帧并返回
    else 有效
        N->>N: filter 按 frame[0] 分流
        N->>S: send(kind, 原始 11 字节)
        alt 本地提交成功
            S-)C: 同一托管通道发送
            S-->>N: ok
        else 未提交或结果未知
            S-->>N: 返回状态，记录后结束本次调用
        end
    end
```

`filter` 的 `switch (frame[0])` 当前仅有 `default`，统一返回 `forward`。将来有需本地处理的帧头时，新增分支处理后返回 `local`，避免二次转发。每种类型的完整判定见[第 3.2 节](#32-识别顺序与有效性)。

| 指令 | 帧头 | 逻辑类型 | 物理路由及保留内容 |
|---|---|---|---|
| 速度 | `7B` | `velocity` | 共用通道，重复值和停车逐条提交 |
| 机械臂 | `AA` | `arm` | 共用通道，含收臂及历史尾字节 |
| 灯光 | `7B` | `rgb` | 共用通道，保留使能位和 RGB |
| 升降 | `7B` | `lift` | 共用通道，保留高度与填充 |
| 回充 | `7B` | `recharge` | 共用通道，后续速度帧独立提交 |
| 安全设置 | `7B` | `security` | 共用通道，保留原帧尾及后续独立写入 |

实板共用 `INSTANCE/CHANNEL`，默认 `1/1`。同一发送者按回调顺序提交，成功只表示本地提交完成。申请缓冲区失败返回 `no_buffer`。获取缓冲区后提交失败会使会话进入故障状态，返回 `queue_full`、`io_error` 或 `submission_unknown`。任何失败均不重试该帧。

### 8.3 上行时序与生命周期

```mermaid
sequenceDiagram
    participant C as CM7
    participant S as IPCS 托管回调
    participant Q as 南向事件队列
    participant N as 独立接收线程
    participant O as Orin NX
    C-)S: 一个托管缓冲区一帧
    S->>S: 核对来源和长度，复制、校验并归还
    S->>Q: 本次会话的有效帧或错误事件
    N->>Q: receive(frame, 100 ms)
    alt 有效帧
        Q-->>N: ok 和自有副本
        N->>N: valid_feedback 复核
        N->>O: feedback_->publish 有效长度的原始字节
    else 超时或坏帧
        Q-->>N: timeout 或 invalid_frame
        N->>N: 跳过本次发布，继续接收
    end
```

- 回调以驱动提供的可读长度为边界。坏帧在归还前向标准错误打印全部可读字节。描述符长度超过通道最大池容量时只报长度，避免越界读取。其他托管通道的缓冲区也须归还。归还失败使会话进入故障状态。
- 接收队列容量为 64 个事件。队满拒绝新事件，报告 `queue_full` 后继续消费已接纳的事件。发布只取 `length` 字节。无新帧时静默，恢复输入后只发布新帧。若对端失去就绪状态，`not_ready` 会使接收线程报错退出，恢复需重启网关。
- 停止时取消订阅，调用 `stop(3000 ms)` 清空待取事件并唤醒接收者。等待在途发送和回调退出后释放 IPCS。节点等待接收线程退出后再释放发布者。停止超时会记录错误，析构负责等待剩余清理完成。

<a id="p3-checks"></a>

### 8.4 验收条件

| 场景 | 输入及核对方式 |
|---|---|
| 下行顺序和字节 | 用 `northbound_transport/test/` 注入六类指令、重复帧、双写、机械臂不同尾字节和坏帧。逐次比对 `take_sent` 的类型与 11 字节。坏帧只见错误输出 |
| 上行与停流 | 关闭周期源，用 `inject` 按序注入 24、19、8 字节样本及错误 BCC。只收到三个合法原帧。停流跨多个接收超时应零输出，再注入一帧仅新增一条 |
| 退出尾帧 | 在 WSL 隔离域运行 `bash init.sh loop`。`tools/verify_loop.py` 的闭环模式将 ROS 下行与 `south.bin` 逐字节比对。最后两条依次为停车、收臂，网关随后退出 |
| 实板待验 | 在匹配 BSP 与 CM7 上确认一个托管缓冲区一帧。逐帧比对 Orin、主控板和 CM7 收发记录，检查数量、顺序、尾字节和静默区间。无 CM7 输入时实板上行应为零 |
