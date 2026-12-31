# R680A 详细设计 · 主控板 ROS 2 帧收发与模拟反馈

**命名约定**　控制板 Linux ROS 2 工程使用 `controller_ws`。包与节点名为 `controller_gateway`，主类为 `controller::ControllerGateway`。话题中的 `in` 和 `out` 以该控制器为参照。节点日志中的 RX 表示收到下行，TX 表示发出上行。

**交付状态**　2026-12-31 南北向目录调整后，主控板独立包和 6 个 GoogleTest 用例已在 WSL Humble 编译运行，使用已有 Orin 安装通过双进程模拟闭环。主控板目标硬件尚未实测。

**实现索引**　`northbound_transport/src/controller_gateway.cpp` 第 123 行接收，第 135 行周期反馈。`northbound_transport/src/frame_codec.cpp` 第 33 行识别指令，第 80 行编码底盘反馈。路径相对于 `controller_ws/recipes-ros-controller/src/controller_gateway/`。

**当前模拟实现**　按到达顺序接收并打印全部指令字节，提取合规速度作为模拟状态，按固定周期发出底盘反馈。机械臂等指令仅在本地记录收到。实际位置积分、原业务发布都留在 Orin。

执行顺序和用户审核状态见[南向通信计划](../plan.md)，技术约束见[第 6 节](#ipcs-plan)。C++11 南向接口与实现类声明见[第 7 节](#southbound-p1)。

## 1. 边界与对应位置

这是从零建立的工程。没有旧主控板串口文件需要修改，以下用实际文件和函数定位。表中行号全部指向可核对的 **Orin 厂家调用点**，基线 `a25ef67`，相对路径为 `src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp`。

| 原通信行为 | Orin 对应位置 | 主控板的实现位置与职责 |
|---|---|---|
| 串口打开、就绪 | 836–847 | `ControllerGateway::ControllerGateway` 创建两个 ROS 端点，状态清零后才启动定时器。无设备名、波特率或握手帧 |
| 接收 Orin 每次写入 | 83、130、179、216、426、446、474、492、880、907 | `on_command` 每次处理一条下行消息，先 `print_frame`，再 `classify_command`。禁止合包、重排、去重 |
| 原本向 IPC-SHM 分发 | 不涉及 Orin 调用修改 | `print_frame` 将方向、长度和每字节写到本地，`log_result` 记录识别结果。不拉取、不链接 IPC-SHM，不访问共享内存，不连接 CM7 |
| 向 Orin 提供可逐字节读取的反馈 | 513、515–543、602–652 | `on_feedback_timer` 生成一条 `encode_feedback` 返回的 24 字节帧，调用一次 `publish`。不在收到命令时额外回一帧 |
| 停车、收臂、关闭 | 880、907、914 | 继续收完两次实际写入。主控板在操作者确认后再停止，`stop` 取消定时器并释放端点。无额外确认协议 |

第 19–27 行给出 BCC 的异或算法，头文件 `include/turn_on_wheeltec_robot/wheeltec_robot.h` 第 63–87、147 行给出头尾、帧长、换算常量和发送数组。可对照 `references/vendor/R680A运动底盘与机械臂开发手册_20260806.pdf` 第 16–20 页反馈、第 20–21 页底盘指令和第 22 页机械臂协议。第 22 页的 10 字节是有效帧，传输须保留原调用额外写出的第 11 字节。

## 2. 工程和 ROS 2 接口

<a id="gateway-layout"></a>

### 2.1 南北向分层

包根为 `controller_ws/recipes-ros-controller/src/controller_gateway/`。南北向标识通信对端，两侧都能收发。上下行标识报文在整车中的传递方向。

| 通信侧 | 对端与职责 | 当前状态 |
|---|---|---|
| 北向 `northbound_transport/` | 面向 Orin NX，通过 ROS 2 订阅指令、发布反馈。维护消息布局、话题、QoS 和执行器生命周期 | 已实现，包含现有帧校验和模拟反馈 |
| 南向 `southbound_transport/` | 面向 CM7，按链路管理初始化、缓冲区、双向收发和释放。IPCS 适配放在 `ipcs/` 子目录 | C++11 传输库和独立通道测试已分开构建，ROS 节点尚未接入 |

当前模拟路径由两个回调共享 `velocity_`。北向收到有效速度帧后更新该值，定时器默认每 20 ms 读取一次并发布反馈。其他指令只记录日志，收帧不会额外触发回包。南向接入后，实板的上行数据改由 CM7 提供，详见[第 6 节](#ipcs-plan)。

```text
controller_gateway/
├── main.cpp
├── CMakeLists.txt
├── package.xml
├── northbound_transport/
│   ├── CMakeLists.txt
│   ├── include/controller_gateway/
│   │   ├── run.hpp
│   │   ├── controller_gateway.hpp
│   │   └── frame_codec.hpp
│   ├── src/
│   │   ├── run.cpp
│   │   ├── controller_gateway.cpp
│   │   └── frame_codec.cpp
│   └── test/
│       ├── test_controller_gateway.cpp
│       └── test_frame_codec.cpp
└── southbound_transport/
    ├── README.md
    ├── include/controller_gateway/southbound_transport.hpp
    └── ipcs/
        ├── CMakeLists.txt
        ├── include/controller_gateway/ipcs_transport.hpp
        ├── src/
        ├── test/
        ├── config/
        └── stub_test/
```

包根只保留一个 C++ 入口 `main.cpp`，调用 `controller::northbound::run(argc, argv)` 并返回退出码。`package.xml` 和 `CMakeLists.txt` 保留在包根供 colcon 与 BitBake 共用。整个目录只注册一个 ament 包，南北向模块不另建 ROS 包或节点。

| 文件（北向目录内） | 职责 |
|---|---|
| `include/controller_gateway/run.hpp`、`src/run.cpp` | 初始化 ROS 2、创建节点、单线程 `spin`、停止与释放。配置错误返回非零值 |
| `include/controller_gateway/controller_gateway.hpp`、`src/controller_gateway.cpp` | 订阅、发布、模拟定时器、日志和停止。回调分别是 `on_command` 与 `on_feedback_timer` |
| `include/controller_gateway/frame_codec.hpp`、`src/frame_codec.cpp` | 纯 C++ 原始帧分类、BCC、大端读写和模拟反馈编码 |
| `test/test_frame_codec.cpp`、`test/test_controller_gateway.cpp` | 帧向量、非法输入、速度更新、周期和停止测试 |

### 2.2 构建与话题

包根查找 `ament_cmake`、`rclcpp`、`rcl_interfaces` 和 `std_msgs`，使链接可执行程序时能解析依赖目标。`add_subdirectory(northbound_transport)` 构建 C++17 静态库 `frame_codec` 和 `northbound_transport`，测试仅在 `BUILD_TESTING` 开启时注册。包根构建脚本只安装节点 `lib/controller_gateway/controller_gateway_node` 及 ament 包元数据。默认构建可运行独立的南向替身测试。实板传输库由 `CONTROLLER_BUILD_IPCS` 单独启用，参见[南向构建说明](../controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md)。

安装包只需要本端工程及已声明依赖。不编译车辆驱动、`serial`、`stepper_arm` 或自定义消息包。开发时控制端限定 `--base-paths recipes-ros-controller/src`，Orin 限定 `--base-paths src`，交付时两块板各自只含本端源码，直接执行 `colcon build`。

下表是本项目的设计默认值，厂家串口协议没有规定 ROS 话题名、消息类型、QoS 和模拟频率。

| 话题 | 唯一发布端 → 订阅端 | 一条消息承载什么 |
|---|---|---|
| `/controller/in/command_frame` | Orin `/r680a_frame_port` → 主控板 `/controller_gateway` | 一次原 `write` 的全部字节，现有调用均为 11 字节 |
| `/controller/out/feedback_frame` | 主控板 `/controller_gateway` → Orin `/r680a_frame_port` | 正常模拟每条 1 帧。流式测试允许分段或连帧 |

- 两端均用 `std_msgs/msg/UInt8MultiArray`，只用 `data`，`layout.dim` 为空、`data_offset=0`。不加序号、长度、时间戳、确认位或第三个板间话题。Humble 本机的 `share/std_msgs/msg/UInt8MultiArray.msg` 标注此示例类型已弃用。本版为复用现有依赖和透明传字节选用它，两端须同时确认类型可用。
- 两端请求相同的 `rclcpp::QoS(rclcpp::KeepAll()).reliable().durability_volatile()`。每个方向只允许一个数据源。发现前的消息不回放，不在应用层重发。DDS 资源和阻塞时间受中间件限制，持续积压时必须记录故障，不能宣称绝对无丢包。
- 默认无需配置。若需换名，启动前在两端使用相同的环境变量 `R680A_FRAME_TX`、`R680A_FRAME_RX`，值须为两个不同的合法绝对话题名。测试先确认匹配，再给业务输入。模拟上行默认 50 Hz，下行没有发送定时器。

### 2.3 内网部署

`controller_ws/recipes-ros-controller/` 整个目录可解压到 `meta-test/`。[配方](../controller_ws/recipes-ros-controller/controller_gateway/controller-gateway_0.1.0.bb) 在 `controller_gateway/` 内用 `${THISDIR}/../src:` 查找 ROS 包。构建和板端安装共用同一份源码，无需改 CMake。保留标准 `ros_ament_cmake` 的包和镜像安装路径。

- `do_deploy` 在 `do_install` 后对可执行文件副本去除调试信息，不改变常规 ROS 软件包。打包器核对版本与 ELF 架构，选取程序、ament 包索引和 `package.xml`，加入安装工具、校验清单及说明，在 `${DEPLOYDIR}` 生成归档与校验文件。Yocto 的 `deploy` 类将它们发布到 `${DEPLOY_DIR_IMAGE}`。
- 板端用 Python 3.9+ 标准库校验和管理安装。每个版本位于 `/opt/controller/<版本号>-<摘要>/`。持有目录锁时先写入同文件系统临时目录，再切换 `current` 链接。`setup.sh` 把活动目录放在 `AMENT_PREFIX_PATH` 首位。已部署的 Humble 负责动态库和消息类型。
- 只安装一个手动启动的模拟节点。保留旧版本以供切换，卸载前核对文件集合与摘要，拒绝越界版本名、外来链接或额外文件。板端手册见 [README](../controller_ws/recipes-ros-controller/controller_gateway/files/offline/README.md)。

## 3. 下行接收与打印

### 3.1 消息到达

1. `on_command` 取得一条 `data`，先分配本地递增接收编号。即使为空、长度异常或校验失败，也打印方向、实际字节数和原始十六进制。若日志接口单行有限制，按本地编号和偏移分段输出，禁止截断。不得将这些元数据塞回传输帧。
2. 先检查长度再按下标取值。`layout` 异常、未知或损坏的帧只记录原因，不修改速度，不合成回复。接收与反馈定时器由一个执行器串行调度。打印不得限频或只显示变化项。
3. 对有效指令记录类型和状态。`RECEIVED` 仅表示本端收到，绝不表示电机已执行或机械臂到位。无额外 ACK 话题、响应帧、共享内存写入或设备调用。

预期的本地日志示例，编号只在本端有意义。

```text
RX id=17 len=11 hex=7B 00 00 00 FA 00 00 00 00 81 7D
RX id=17 kind=velocity status=RECEIVED vx_raw=250 vy_raw=0 wz_raw=0
RX id=18 len=11 hex=AA 01 F4 00 00 00 00 00 5F BB 7D
RX id=18 kind=arm status=RECEIVED extra=7D
```

### 3.2 识别顺序与有效性

以下下标从 0 开始，区间含两端，表内字节均为十六进制。先验证当前 10 个原写入点共同的实际长度 11。识别依据是接收到的字节，不能假设知道 Orin 调用了哪个函数。

- 机械臂以 `AA` 开头，`[8]=XOR[0..7]` 且 `[9]=BB`。`[1..6]` 是三组关节量，`[7]` 是夹爪，`[10]` 按收到的值保留。普通机械臂和退出收臂均只打印。
- `7B` 类验证 `[9]=XOR[0..8]`。除下表安全设置第一帧的原厂特例，`[10]` 必须为 `7D`。依次识别显式操作码，再考虑速度。未知字节不得被臆测为速度。

| 类型和来源 | 可识别的字节条件 | 模拟状态变化 |
|---|---|---|
| 回充设置，第 413–426 行 | `[1]=01`，`[2]=A1/A0`，`[3..8]` 全零 | 打印启动或取消，等待可能独立到达的下一条 |
| 安全设置，第 462–474 行 | `[1]=00`，`[2]=B1/B0`，`[3..8]` 全零。第 471 行未执行尾赋值，`[10]` 可沿用 `00` 或 `7D` | 记录原尾，禁止修帧，独立打印下一条 |
| 灯光，第 70–83 行 | `[1]=04`，`[2]` 使能，`[3..5]` 为 RGB，`[6..8]` 全零 | 只打印 |
| 升降，第 202–216 行 | `[1]=05`，`[2]=00`，`[3..4]` 高度，`[5..8]` 全零 | 只打印 |
| 常规速度，第 101–130 行 | `[1]` 回充标志、`[2]` 安全标志，模拟用例取 00 或 01。`[3..4]`、`[5..6]`、`[7..8]` 依次为 X、Y 线速度和 Z 角速度 | 同一回调一次更新三个有符号值，含重复值和零值 |

**不能从帧中区分的情形**　第 446 行回充取消后的第二条，以及第 492 行安全状态帧，可与普通零速帧完全相同。模拟端按合法零速度处理，日志注明字节等价。不得靠观察前一条、合并两条或增加标记来推断回调。`AutoRecharge` 由第 410 行直接接收 `Int8`，若输入超出 0/1，存在与其他操作码重叠的可能。按表优先匹配明确操作码，其余仅记录，不能修改 Orin 的输入逻辑来消除歧义。

## 4. 模拟上行

### 4.1 状态与节拍

- 初始 `vx_raw, vy_raw, wz_raw` 全为 0。收到任何命令前就发送静止反馈，避免 Orin 等待第一字节期间没有回调机会。只保存最近一次有效速度的三个有符号 16 位原始值，不在模拟板积分位置。
- 采用大端、高字节在前。用无符号运算组合为 0–65535 的值，大于等于 32768 时减 65536。显示时除以 1000，分别为 m/s、m/s、rad/s。回写用原始整数，避免浮点往返改变低位。编码负值先转无符号 16 位再拆高低字节。
- 仅模拟源使用 `feedback_hz` 双精度启动参数，默认 `50.0`，周期 20 ms。验证为有限正数且可转换为非零的有效纳秒周期。以 `create_wall_timer` 周期调用，首个周期不依赖下行。每次定时回调只发布一条反馈，出现延迟时记录实际间隔，不补造过去的样本。
- 无新命令时保持上一次速度，收到零速时归零。断链单独记录。此模型无电机、制动或硬件安全控制，只能用于隔离模拟。测试后显式发零速，正常退出仍要核对原停车和收臂两条帧。
- 所有上下行在本地打印完整字节。日志吞吐不足、计时抖动或 DDS 积压要单独报告。中间件匹配成功不等于应用已收帧，验收以两端记录为准。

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
ros2 run controller_gateway controller_gateway_node --ros-args -p feedback_hz:=50.0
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
| 重复、双写、机械臂和坏帧 | 重复速度逐条打印。两次连续写入不合并。收臂和普通机械臂记录完整 11 字节。损坏帧有完整日志且不改变速度 |
| 停流与恢复 | 测试夹具模拟上行停流超过 2 秒，Orin 不注入字节且主循环仍可处理命令。恢复后按剩余字节接续。不改变原协议来辅助测试 |
| 正常退出 | 保持主控板运行，先停止 Orin，确认停车与收臂各一条且顺序正确。再停主控板。分别记录发布、接收和异常 |

联调证据要标明提交、执行平台、ROS 版本、中间件、测试域、实际周期与抖动、完整收发日志及差异。WSL、主控板和 Orin 的构建与运行结果分开记录。部署与回退见 `docs/USER_GUIDE.md`。

<a id="ipcs-plan"></a>

## 6. IPCS 传输库与板级约束

对应[需求 IPCS-01](REQUIREMENTS.md#ipcs-01)。现有第 1 至 5 节描述模拟基线。改造范围限于主控板，保留 Orin 上层逻辑、ROS 帧格式和收发时机。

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

按[南向通信计划](../plan.md)逐阶段送审。P1 先定义与驱动无关的接口和完整函数签名，P2 按审核后的接口开发 IPCS。P3 仅设计南北向集成。下表列出目标行为，集成代码和实板结果须在真正实施后单独验证。

| 适用阶段 | 设计或实现入口 | 检查要点 |
|---|---|---|
| P2 适配与隔离 | 在 `southbound_transport/ipcs/` 封装 IPCS 生命周期，调整本包 CMake、依赖和 Yocto 配方。`tools/check.py` 仅对指定适配源文件及测试放行驱动头文件 | 实板初始化后检查对端就绪，失败可诊断，无静默模拟回退。WSL 无驱动也能构建测试，Orin 不增加 IPCS 依赖 |
| P3 下行分发设计 | `northbound_transport/src/controller_gateway.cpp` 的 `on_command` 和 `northbound_transport/src/frame_codec.cpp` 的 `classify_command` | 保留原始数据与校验，按确认的路由发送。异常布局、长度、帧尾或 BCC 失败时拒绝分发。资源耗尽或发送失败能区分记录，不阻塞等待对端回显 |
| P3 真实上行设计 | 从 IPCS 接收回调接管 `feedback_->publish` 的数据来源，隔离构造函数中的 `create_wall_timer` 和 `on_feedback_timer` | 按长度与报文边界校验后发布。实板不调用 `encode_feedback(velocity_)`，不产生固定 50 Hz 假反馈。轮询如有需要只驱动接收 |
| P2 驱动及 P3 集成设计 | `ControllerGateway::stop`、接收线程与在途回调 | 先停止新工作，等待回调退出并按所有权回收资源，再释放实例和 ROS 端点。覆盖未就绪、队列满、断流、恢复和正常退出 |
| P3 验收方案 | 包内 `northbound_transport/test/`、后续南向测试、`tools/verify_loop.py`、内网 Scarthgap 及双端日志 | WSL 假接口录制分发、回放真实格式上行。再在隔离板端对照 ROS、IPCS 和 CM7 记录，核对数量、长度、字节、顺序、断流零输出与恢复。单独记录实板证据 |

### 6.3 接口核对依据

以下行号相对本机 `src/ipcs_new/`，仅用于定位。实际通道类型由第 6.1 节确定。

- `ipcs_cores/mpu/ipc-shm.h:249–256,335–347` 声明 `ipcsShmInit`、`ipcsShmFree`、`ipcsShmIsRemoteReady` 和 `ipcsShmPollChannels`。就绪检查成功返回 0。
- managed 通道见同一头文件第 135–136、269–296 行。发送侧申请 `ipcsShmAcquireBuf`，按实际长度写入并调用 `ipcsShmTx`。接收回调先复制到自有存储，再对收到的缓冲区调用一次 `ipcsShmReleaseBuf`，异常报文也应归还。不要把该接收释放接口直接用于本地发送失败的缓冲区，见 `ipc-shm.c:847–928`。
- unmanaged 通道见同一头文件第 148–149、309–323 行。初始化后一次获取本地内存，用 `ipcsShmUnmanagedTx` 通知对端。回调没有长度参数，必须事先明确有效长度与读写同步方式。
- `mpu/test/sample_user/sample.c:89–96,173–199,281–305,393` 可对照初始化、接收归还、发送及退出。驱动 README 说明单生产者、单消费者约束，禁止让多个回调并发操作同一发送队列。

<a id="southbound-p1"></a>

## 7. P1 南向通信抽象接口（C++11）

上层通过 `ISouthboundTransport&` 调用五个操作。创建对象的一方负责选择并持有 `IpcsTransport` 或 `SimulatedTransport`。P2 交付 `IpcsTransport`，测试通过 C 驱动替身注入收发事件。独立模拟类为可替换性设计。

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
