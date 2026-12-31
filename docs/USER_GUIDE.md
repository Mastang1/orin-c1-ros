# R680A 使用与部署手册

2026-12-31 · ROS 2 Humble · WSL Ubuntu 22.04 · Orin NX 与模拟主控板

**从旧版升级**　控制板开发目录已由 `board_ws/` 迁至 `controller_ws/`。先停止旧节点，另开未加载旧安装的终端。两端都要重新构建并加载自己的 `install/setup.bash`。若旧终端设置过测试话题，执行 `unset R680A_FRAME_TX R680A_FRAME_RX` 后再启动。不要同时运行新旧控制端。

**在本机重新构建并跑一次闭环**　打开 Ubuntu 终端，执行以下两行即可。两个工作区已经创建。脚本会依次构建安装，运行主控板测试，拉起模拟进程，校验收发并自动停止。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
bash init.sh loop
```

看到 `loop: 19 writes` 和 `replay: 4 writes` 且退出码为 0 即通过。`Logs` 后是本次日志目录。想让两个进程持续运行，请按第 4 步操作。

## 功能与边界

Orin 保留原车业务、写入时机和逐字节读取流程。控制端通过南向接口双向转发。两个话题都使用 `std_msgs/msg/UInt8MultiArray`，QoS 为 Reliable、Volatile、KeepAll。

| 话题 | 方向 | 处理 |
|---|---|---|
| `/controller/in/command_frame` | Orin → 主控板 → CM7 | 校验后调用 `filter`。当前默认透传，逐次发送 11 字节，包括重复写入和机械臂历史尾字节 |
| `/controller/out/feedback_frame` | CM7 → 主控板 → Orin | 每次成功接收有效的 24、19 或 8 字节反馈后按实际长度发布一次。无数据时静默 |

`R680A_FRAME_TX` 覆盖下行，`R680A_FRAME_RX` 覆盖上行。北向不再打印正常帧，也没有 `feedback_hz` 参数。校验失败时在标准错误输出方向、长度和完整十六进制报文，并丢弃该帧。接收容量不足时，北向扩容重取完整消息。驱动报告的长度若超过通道最大池容量，节点只能记录传输错误，不能读取该描述符的内容。实板需保证回调长度不超过实际池槽容量。

**选择运行方式**　实板与模拟使用同一北向代码。WSL 自动闭环只启动模拟构建。

| 构建及启动 | 启动标识 | 数据来源 |
|---|---|---|
| 默认构建，未设 `R680A_SIMULATE` | `simulation (passive)` | 收下行但不操作硬件，无自动反馈 |
| 默认构建，`R680A_SIMULATE=1` | `simulation (50 Hz)` | 南向测试底盘按最近一次速度生成 24 字节帧。测试后发零速 |
| `CONTROLLER_BUILD_IPCS=ON` | `Southbound: IPCS` | 只走 IPCS，模拟变量无效。先确认板端模块、设备权限和 CM7。WSL 替身结果不能证明实板可用 |

**启动和停止**　网关依次执行 `open`、`wait_ready`，就绪等待上限 3 秒。初始化失败时退出，先核对板端日志。接收超时继续等帧。对端失去就绪状态、发生致命接收错误或发布异常时，接收线程会退出。排除故障后重启节点。先退出 Orin，再停控制端。参见[集成设计](CONTROLLER_DESIGN.md#gateway-p3)及[阶段审核](../plan.md)。

**本机构建范围**　`src/ipcs_new/` 是主控板嵌入式驱动工程，在当前 Windows / WSL Ubuntu 环境无法编译通过。无需进入该目录执行 `make` 或 `colcon build`。按上面的 `bash init.sh loop` 验证两个 ROS 2 工程即可。驱动需在匹配目标板 BSP 的环境中另行构建。

## 目录与文档

| 内容 | 位置 |
|---|---|
| Windows 正式仓库 | `C:\tangyapeng\wsl_workspace\_car_wsl_development` |
| WSL 仓库 | `/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development` |
| Orin 开发工作区 | [orin_ws/](../orin_ws/) 下的 `src/` 含 5 个包。安装位置为 `orin_ws/install/` |
| 主控板开发工作区 | [controller_ws/](../controller_ws/) 下的 `recipes-ros-controller/src/` 只有 `controller_gateway`。安装位置为 `controller_ws/install/` |
| 主控板 Yocto 交付 | [Scarthgap 配方](../controller_ws/recipes-ros-controller/controller_gateway/controller-gateway_0.1.0.bb) 随 `recipes-ros-controller/` 直接解压到 `meta-test/`。详见[交叉构建步骤](#主控板用-yocto-scarthgap-交叉构建) |
| Orin 适配器 | `orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp`。原业务在同目录 `wheeltec_robot.cpp` |
| Orin 改动核对 | [开发更新对比](ORIN_DEVELOPMENT_DIFF.md)提供彩色目录树、逐行差异和收发样例。核对实际驱动时，先查包前缀，再看启动日志中的 `(no UART)` |
| IPCS 驱动参考（本地可选） | `src/ipcs_new/`，入口见[文件地图](../AGENTS.md#文件地图)。现有源码包和离线安装包不含此目录 |
| 主控板入口 | [main.cpp](../controller_ws/recipes-ros-controller/src/controller_gateway/main.cpp) 调用北向 [run.cpp](../controller_ws/recipes-ros-controller/src/controller_gateway/northbound_transport/src/run.cpp)，初始化 ROS 2 并运行节点 |
| 北向通信 | [northbound_transport/src/](../controller_ws/recipes-ros-controller/src/controller_gateway/northbound_transport/src/) 下的 `controller_gateway.cpp` 负责 ROS 2 收发、下行分流和接收线程。`include/` 下的 `wire.hpp` 校验双向报文，`frame_error.hpp` 打印坏帧。模拟实现在 `test/support/` |
| 南向通信 | [southbound_transport/](../controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md) 提供 C++11 通用字节接口、IPCS 实现及独立通道测试。见[南北向分层](CONTROLLER_DESIGN.md#gateway-layout) |
| 开发约束 | `docs/REQUIREMENTS.md`、`AGENTS.md`、`docs/ORIN_DESIGN.md` 第 2、3 节 |
| 设计与样例 | `docs/CONTROLLER_DESIGN.md` 第 3、4 节，`docs/verification.md` 中的对照方法 |
| 使用与状态 | `docs/USER_GUIDE.md`、`docs/INDEX.md`、`docs/references.md`、`progress.md`、`features.json` |

Windows 和 WSL 直接读写同一份源码。后续所有本机操作从上述共享仓库开始。只构建时在仓库根执行 `bash init.sh build`，完整闭环执行 `bash init.sh loop`。手工使用 `colcon` 时进入对应的工作区根目录，不能在仓库根或 `src/` 内构建。

```text
_car_wsl_development/
├── orin_ws/        src/    build/    install/    log/
├── controller_ws/  recipes-ros-controller/src/    build/    install/    log/
├── src/ipcs_new/   可选的本地 IPCS 驱动参考
├── src/ipcs_new_stub/  独立通道测试使用的 WSL 替身
├── log/            双端闭环记录
├── .wsl/           本机依赖与迁移前的构建记录
├── docs/           使用、设计与验收说明
├── tools/          校验与闭环脚本
└── init.sh         本机统一入口
```

如果旧终端仍停在迁移前的路径，先执行 `cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development`。如果终端已经加载了旧版安装，另开干净的 Ubuntu 终端再运行。本机旧控制端构建产物保留在 `.wsl/previous-board/`，更早的记录在 `.wsl/previous-src/`。两处仅供排查，请勿加载里面的安装脚本。

## 构建与安装

### 选择南向实现

六类指令和三类反馈共用托管通道 `INSTANCE=1`、`CHANNEL=1`。`bash init.sh loop` 固定使用模拟构建，自动启用模拟底盘。本次调整需要重新构建控制端，Orin 源码未变。南向共享库升级为 `libcontroller_ipcs.so.2`，独立调用方需改用 `send(data, length)`、`receive(data, capacity, length, timeout)` 并重新编译链接。不要将旧库改名替代新库。

实板在匹配 BSP 中按[南向构建说明](../controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md)启用 `CONTROLLER_BUILD_IPCS=ON`，传入用户态头文件目录与静态库路径。Yocto 需要保留 `ipcs-uio.inc`，在 `local.conf` 中加入 `PACKAGECONFIG:append:pn-controller-gateway = " ipcs"` 并设置 `IPCS_SRC:pn-controller-gateway`。节点直接包含 IPCS 适配器和静态 UIO 库，离线包仍须板上单独提供匹配的 `ipc-shm` 内核模块。不要同时运行独立通道测试。撤销选项并重建可恢复模拟包。

### 单独验证 IPCS 通道

在仓库根目录使用 WSL 的 GCC、G++、Make 和 Python 3 运行 `python3 tools/test_ipcs_stub.py -v`。脚本从源码编译最小 Stub、C 配置和 C++11 测试程序，覆盖两组实例的 9 个通道。看到 `[stub]` 表示使用本地替身。

```bash
cd controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/stub_test
make
IPCS_STUB_LOOPBACK=1 ./build/stub_test --instance 0 --channel 1 --hex "00 FF 80 0A" --wait-ms 0
```

核对 RX 和 TX 的字节以及退出日志 `ipcsShmFree`。

板端由 Yocto 的 `ipc-shm` 包独立提供 UIO 内核模块。确认 BSP 层提供该包，在 `local.conf` 设置 `IPCS_SRC:pn-ipcs-stub-test` 指向真实 IPCS 源码根目录，运行 `bitbake ipcs-stub-test`。测试配方依赖 `ipc-shm`，只编译 UIO 静态库和 demo。若构建时找不到唯一的 `ipc-shm-uio.ko`，用 `IPCS_DRIVER_DIR:pn-ipcs-stub-test` 指定板端模块目录。安装测试包及其依赖后在板上运行 `ipcs-stub-test --instance 0 --channel 1 --wait-ms 3000` 监听。详见[通道参数、模块路径和退出说明](../controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md)。现有 ROS 2 模拟部署步骤保持一致。

### 1. 进入 WSL 并检查源码

从 Windows PowerShell 进入 `wsl.exe -d Ubuntu-22.04`。以下代码块均在 Ubuntu Bash 运行。使用未加载其他整车工作区的新终端。

```bash
repo=/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
cd "$repo"
source /opt/ros/humble/setup.bash
echo "$ROS_DISTRO"
command -v colcon
bash init.sh
realpath -e orin_ws/src
realpath -e controller_ws/recipes-ros-controller/src
```

应显示 `humble`、`Orin worktree: ros-port` 和共享仓库内的两个真实源码目录。若输出指向其他位置，先核对工作区。

每次改动后执行 `python3 tools/check_orin.py`。看到 `vendor` 表示还是原厂串口版，请勿启动。看到 `FAIL` 时回到 Windows PowerShell，用 `git diff a25ef67:src HEAD:orin_ws/src` 对照提交，再用 `git diff HEAD -- orin_ws/src/` 和 `git status --short -- orin_ws/src/` 查差异，不要覆盖源码或修改清单。提交前在 Windows 运行 `python tools/test_orin.py -v`，同时暂存手册与相关修改，再运行 `python tools/check.py --staged`。钩子配置见 `docs/verification.md`。

### 2. 确认本机依赖

本机已有 Humble、colcon 和测试依赖。Orin 原厂 CMake 还会查找 `nav2_msgs`。本次使用经 APT 摘要核对的本地包，解到仓库内的 `.wsl/deps/opt/ros/humble`，只在 Orin 构建时加入 `CMAKE_PREFIX_PATH`。没有全局安装，`ros2 pkg prefix nav2_msgs` 仍可能找不到它。主控板不需要这个包。

在新机器上准备 Humble、编译工具、colcon、rosdep 及各端声明的依赖。Orin 需要 `nav2_msgs`、OpenCV、`cv_bridge`、`image_transport` 等。主控板需要 `ament_cmake`、`rclcpp`、`std_msgs` 及测试用的 `ament_cmake_gtest`。自动闭环还需要 Humble 的 `rclpy`、`geometry_msgs`、`nav_msgs` 和 `sensor_msgs`。可在相应工作区按第 6 步检查依赖。

### 3. 分别手工构建

已经执行 `bash init.sh loop` 的读者可跳到第 4 步。仅修改一端时也可以只重建该端。每端使用独立的新终端。

**主控板**

只需在 `controller_ws/` 构建一次，`colcon list --names-only` 应只列出 `controller_gateway`。保留整个包目录，包括根目录的 `main.cpp`、`CMakeLists.txt`、`package.xml` 和两个传输子目录。北向代码由包根 CMake 自动编译。此轮调整无需重编 Orin。

从旧版布局升级时，若 `build/controller_gateway/CMakeCache.txt` 还指向旧路径，先将本端旧构建目录移到仓库的 `.wsl/` 下单独归档。本机已归档到 `.wsl/controller-build-a61c543/`。使用新路径构建，勿再创建平行的旧源码目录。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development/controller_ws
source /opt/ros/humble/setup.bash
colcon list --names-only
colcon build --cmake-args -DCONTROLLER_BUILD_IPCS=OFF -DBUILD_TESTING=ON
source install/setup.bash
ros2 pkg prefix controller_gateway
ros2 pkg executables controller_gateway
# 预期输出 controller_gateway controller_gateway_node
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
colcon test --return-code-on-test-failure
colcon test-result --verbose
```

**Orin NX**

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development/orin_ws
source /opt/ros/humble/setup.bash
dep="/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development/.wsl/deps/opt/ros/humble"
if [ -d "$dep" ]; then
  export CMAKE_PREFIX_PATH="$dep${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
fi
export MAKEFLAGS=-j2
colcon list --names-only
colcon build
source install/setup.bash
ros2 pkg prefix turn_on_wheeltec_robot
ros2 pkg executables turn_on_wheeltec_robot
ros2 pkg executables stepper_arm
```

主控板应有 1 个包完成，Orin 应有 5 个。`colcon build` 同时完成安装。`MAKEFLAGS=-j2` 用于限制本机并行编译内存。`source install/setup.bash` 只对当前终端生效。检查 `ros2 pkg prefix` 输出必须指向本次工作区。找不到包或有旧路径时先换干净终端，再按顺序加载。编译报错先看 `log/latest_build/包名/stderr.log`。

## 运行与验证

### 4. 在 WSL 手工启动双端

只在与真车隔离的 WSL 测试环境使用以下命令。68 为示例独占域。若有其他机器人或测试实例占用，请更换域号并保持三个终端一致。先开主控板，再开 Orin。不要同时运行整车启动文件或原厂串口驱动。

**终端 A，主控板**

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development/controller_ws
source /opt/ros/humble/setup.bash
source install/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
unset R680A_FRAME_TX R680A_FRAME_RX
R680A_SIMULATE=1 ros2 run controller_gateway controller_gateway_node
```

确认终端 A 显示 `simulation (50 Hz)`。如果看到 `IPCS`，停止操作并核对是否加载了错误的安装前缀。

**终端 B，Orin**

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development/orin_ws
source /opt/ros/humble/setup.bash
source install/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
unset R680A_FRAME_TX R680A_FRAME_RX
ros2 run turn_on_wheeltec_robot wheeltec_robot_node
```

应看到 `ROS 2 frame port TX=/controller/in/command_frame RX=/controller/out/feedback_frame (no UART)`。原驱动还会打印 `serial port opened`，这是保留的原业务文案。若没有前面的 `no UART` 标志，停止并核对安装前缀。通信节点在驱动进程内，不需额外转发程序。

**终端 C，观察和验收**

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
source /opt/ros/humble/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
ros2 node info /controller_gateway
ros2 topic info -v /controller/in/command_frame
ros2 topic info -v /controller/out/feedback_frame
ros2 topic echo /odom --once
ros2 topic echo /imu/data_raw --once
ros2 topic echo /PowerVoltage --once
```

两个通信节点是 `/r680a_frame_port` 与 `/controller_gateway`。每个方向应有一个数据源。若需要换名，在启动前给两端设置相同的 `R680A_FRAME_TX`、`R680A_FRAME_RX`，值为不同的绝对话题名，观察指令也随之调整。切换回默认名可执行 `unset R680A_FRAME_TX R680A_FRAME_RX` 后重启两端。

仅在上述模拟环境中，先确认 `ros2 topic info -v /cmd_vel` 只有预期的模拟驱动订阅，再测试一次直行和停止。模拟板会保持最后速度，请执行完整代码块。

```bash
ros2 topic pub --once /cmd_vel geometry_msgs/msg/Twist '{linear: {x: 0.25}}'
ros2 topic echo /odom --once
ros2 topic pub --once /cmd_vel geometry_msgs/msg/Twist '{}'
ros2 topic pub --once /arm_cmd std_msgs/msg/Float32MultiArray '{data: [0.5, 0.0, 0.0, 0.0]}'
```

终端 C 的 `twist.twist.linear.x` 应先约为 0.25 再归零。相同机械臂输入可能被原业务过滤，原始速度输入每次都会写出。

**先在 B 按 Ctrl+C**，保持 A 运行。等 B 退出后再停止 A。DDS 确认最多等 4 秒。用第 5 步核对最后两条依次为 `7B 00 00 00 00 00 00 00 00 7B 7D` 和 `AA 00 00 06 22 01 87 00 08 BB 7D`，并检查双方退出码。

**单独看控制器收帧**　只启动终端 A，先不运行 Orin。将 A 的启动行换为以下命令。记录文件必须是新路径。

```bash
trace="$PWD/log/south-$$.bin"
mkdir -p "$PWD/log"
R680A_SIM_TX_FILE="$trace" ros2 run controller_gateway controller_gateway_node
# 发送完毕后按 Ctrl+C 停掉节点，再执行
od -An -v -tx1 -w11 "$trace"
```

在另一个加载了 Humble 的终端发送直行和停止。先确认所在域只有本机模拟控制器。

```bash
source /opt/ros/humble/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
ros2 topic info -v /controller/in/command_frame
# 预期仅有 controller_gateway 订阅，发布者为 0
ros2 topic pub --once /controller/in/command_frame std_msgs/msg/UInt8MultiArray '{data: [123,0,0,0,250,0,0,0,0,129,125]}'
ros2 topic pub --once /controller/in/command_frame std_msgs/msg/UInt8MultiArray '{data: [123,0,0,0,0,0,0,0,0,123,125]}'
```

终端 A 停止后查看记录，应恰好有两行，分别对应直行与停止的完整 11 字节。双端联调时由 Orin 独占下行，请勿再直接向该话题发帧。

### 5. 只重跑自动验收

先停止手工测试。已有安装时可跳过构建，从仓库根目录直接运行以下命令。测试自动启动和回收子进程，业务输入与帧通道均重映射至进程专属名称。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
source /opt/ros/humble/setup.bash
source orin_ws/install/setup.bash
source controller_ws/install/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
python3 tools/verify_loop.py
```

要验证两端编译后的**默认帧话题**，在上一步的终端执行下列命令。使用独占的本机域，先关闭该域内的节点和监听工具。脚本探测到其他节点时会停止。此选项会清除两个子进程的帧话题覆盖配置，业务输入和断流回放仍使用测试专用话题。

```bash
ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=94 python3 tools/verify_loop.py --default-topics
```

应看到下列端点检查通过，随后检查正常闭环的 19 次写入和回放的 4 次写入。

```text
/controller/in/command_frame: r680a_frame_port -> controller_gateway OK
/controller/out/feedback_frame: controller_gateway -> r680a_frame_port OK
```

每次闭环的目录是仓库内的 `log/loop-*/`，终端会打印完整路径。`controller.log` 包含模式及诊断，`south.bin` 是南向模拟端实际接受的二进制字节，`loop.hex` 是 ROS 下行，`replay.hex` 是断流回放时的下行，`*.tsv` 记录测试端收发时间。脚本故意发一次长度为 3 的灯光输入，驱动应报长度错误且不下发。`docs/verification.md` 还提供用厂家虚拟串口做逐次对照的方法。

本机一轮测量中，原始单调时钟显示约 50 Hz，普通单调时钟约 45.45 Hz。脚本分别报告频率、间隔中位数和最大间隔。不要用 WSL 测量值推断实板实时性。

### 更新代码并同步至 GitHub

**所有 Git 操作只在 Windows PowerShell 执行**，包括查询、比较、暂存、提交、推送及打包。不要在 WSL 或目标板调用 Git。打开 PowerShell 后先执行以下命令。

```powershell
Set-Location -LiteralPath 'C:\tangyapeng\wsl_workspace\_car_wsl_development'
(Get-Command git.exe).Source
```

本机应显示 `C:\Program Files\Git\cmd\git.exe`。共享仓库的 `main` 已启用提交后自动推送，手工提交也会触发。保存、编译和运行都不会触发推送。请在各端工作区根目录构建。即使误在任一端的 `src/` 下生成 `build/`、`install/`、`log/`，Git 也会忽略这三个目录。

1. 在仓库根执行 `git status -sb`、`git remote -v` 和 `git log --oneline origin/main..HEAD`，确认本次准备发布的内容。读取与推送地址均应为 `git@github.com:Mastang1/orin-c1-ros.git`。
2. 同步更新这份手册和进度，完成相关测试。用 `git add --` 后接本次文件路径，执行 `git diff --cached`、`git diff --cached --check` 和 `python tools/check.py --staged`。
3. 执行 `git commit -m "说明本次修改"`。提交前检查通过后，Git 创建本地提交并触发推送。用 `git rev-parse HEAD` 和 `git ls-remote --exit-code origin refs/heads/main` 核对两端提交号。
4. 若推送失败，本地提交仍在。先查看[钩子配置和重试步骤](verification.md)，无需重新提交。推送只同步 Git 版本，目标板仍按第 6 步部署。

### 从共享仓库导出源码

先提交需要交付的变更，在 Windows PowerShell 执行以下命令。两个文件名均带版本号，压缩包内只有本端提交过的 `src/`。若复用第 6 步的文件名，请在复制到目标板时去掉版本号。

```powershell
Set-Location -LiteralPath 'C:\tangyapeng\wsl_workspace\_car_wsl_development'
$rev = git rev-parse --short HEAD
New-Item -ItemType Directory -Force -Path .wsl/packages | Out-Null
git -c core.autocrlf=false archive --format=tar.gz -o ".wsl/packages/R680A-Orin-src-$rev.tar.gz" HEAD:orin_ws src
git -c core.autocrlf=false archive --format=tar.gz -o ".wsl/packages/R680A-Controller-src-$rev.tar.gz" HEAD:controller_ws/recipes-ros-controller src
```

## 目标板部署

### 主控板用 Yocto Scarthgap 交叉构建

**区分两个压缩包。** 先把 Windows 导出的源码包交给内网构建机，再将内网针对本板生成的安装包交给主控板。主控板无需包管理器，不会自动启动。WSL 的 x86_64 文件只用于本机回归。

| 使用位置 | 文件 | 用途 |
|---|---|---|
| 构建机 `sources/meta-test/` | `recipes-ros-controller-<提交号>.tar.gz` | 含配方、源码、打包工具、脚本和[导入说明](../controller_ws/recipes-ros-controller/README.md) |
| ARM64 主控板 | `controller-gateway-0.1.0.tar.gz` 和同名 `.sha256` | 含节点、包索引、脚本及[板端 README](../controller_ws/recipes-ros-controller/controller_gateway/files/offline/README.md) |

**A. 在 Windows 仓库根目录导出内网包。** 已取得交付包时跳到 B。单独的 `R680A-Controller-src` 包用于原生构建，不含配方。从子目录导出时应保留命令中的 `-c core.autocrlf=false`。该参数只影响本次命令，可避免 Windows Git 转换脚本换行。

```powershell
$rev = git rev-parse --short HEAD
New-Item -ItemType Directory -Force -Path .wsl/packages | Out-Null
git -c core.autocrlf=false archive --format=tar.gz -o ".wsl/packages/recipes-ros-controller-$rev.tar.gz" HEAD:controller_ws recipes-ros-controller
```

**B. 导入已有的 meta-test 层。** 将源码包拷到内网。若已有同名目录，先备份到层外并对照内网改动。进入 `sources/meta-test/` 解压，得到以下结构。不要再嵌套 `controller_ws/`。

```text
meta-test/
├── conf/layer.conf
└── recipes-ros-controller/
    ├── README.md
    ├── ipcs-uio.inc
    ├── ipcs-stub-test/ipcs-stub-test_0.1.0.bb
    ├── controller_gateway/
    │   ├── controller-gateway_0.1.0.bb
    │   └── files/offline/    打包工具、管理脚本及板端 README
    └── src/controller_gateway/
        ├── CMakeLists.txt
        ├── package.xml
        ├── main.cpp
        ├── northbound_transport/
        │   ├── CMakeLists.txt
        │   ├── include/
        │   ├── src/
        │   └── test/
        └── southbound_transport/
            ├── CMakeLists.txt、README.md
            ├── include/
            └── ipcs/
                ├── include/ipcs_transport.hpp
                ├── config/output/
                └── stub_test/
```

[配方](../controller_ws/recipes-ros-controller/controller_gateway/controller-gateway_0.1.0.bb) 从 `${THISDIR}/../src` 找到 ROS 源码，从 `files/offline/` 取打包文件。清理旧版专用的 `controller_ws/` 匹配项并避免两份配方同时生效。若 `layer.conf` 已匹配 `${LAYERDIR}/recipes-*/*/*.bb` 则无需改动。仅在未覆盖时追加以下配置。

```bitbake
BBFILES += "${LAYERDIR}/recipes-ros-controller/*/*.bb"
```

**C. 构建。** 在已经初始化的内网 Yocto 构建终端执行。确认只有一份来自 `meta-test` 的配方，发行版为 `humble`，目标架构为 `aarch64`。

```bash
bitbake-layers show-recipes controller-gateway
bitbake-getvar -r controller-gateway --value ROS_DISTRO
bitbake-getvar -r controller-gateway --value TARGET_ARCH
bitbake controller-gateway
out=$(bitbake-getvar -r controller-gateway --value DEPLOY_DIR_IMAGE)
echo "$out"
(cd "$out" && sha256sum -c controller-gateway-0.1.0.tar.gz.sha256)
```

本包只从本地取源。内网需备好 Humble 层及依赖缓存。若提示 `Nothing PROVIDES`，核对 `ament-cmake-native`、`rclcpp`、`std-msgs`。板端运行库不能替代交叉编译 sysroot。配方按 `package.xml` 的 `UNLICENSED` 使用 `LICENSE = "CLOSED"`。

`do_install` 保留标准 ROS 安装布局，`do_deploy` 从中选取节点副本、ament 索引和包描述，连同脚本生成安装包。两个文件通常位于 `tmp/deploy/images/<machine>/`。只重跑打包任务可用 `bitbake -c deploy controller-gateway`。若另外需要镜像集成，可在目标镜像配方写入 `IMAGE_INSTALL:append = " controller-gateway"`，重建镜像后使用系统前缀 `/opt/ros/humble`。离线部署无需执行这一步。

**D. 安装与手动运行。** 把构建机输出的安装包及校验文件复制到主控板的空目录。板上需有 Humble、ROS 2 CLI、Python 3.9+ 及其标准库。使用有安装权限的账户，模拟节点可用普通账户，IPCS 构建须具备模块及设备访问权限。默认根目录为 `/opt/controller`。若系统分区只读，在每个终端先执行 `export CONTROLLER_ROOT=/data/controller`，确认该目录可执行且支持符号链接、文件锁。使用受信任的安装包，校验失败请停止。

```bash
sha256sum -c controller-gateway-0.1.0.tar.gz.sha256
tar -xzf controller-gateway-0.1.0.tar.gz
cd controller-gateway-0.1.0
cat README.md
sh ./install.sh
source /opt/ros/humble/setup.bash
. "${CONTROLLER_ROOT:-/opt/controller}/setup.sh"
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
unset R680A_FRAME_TX R680A_FRAME_RX
ros2 pkg prefix controller_gateway
ros2 pkg executables controller_gateway
ros2 run controller_gateway controller_gateway_node
```

若镜像有自己的 Humble 初始化命令，替换 `source` 那一行。包前缀应指向 `current` 或其对应版本目录。检查前述启动标识。实板须由 CM7 提供上行数据。前台运行时按 Ctrl+C 停止。验证零速 RX 见第 4 步的“单独看控制器收帧”。不可同时加载其他控制端的安装。

**单串口测试（仅模拟构建）**　先加载 Humble 和控制端环境并设置上面的本机域，跳过前台启动命令。直接在后台启动节点，保存它的进程号。按 Ctrl+C 结束测速后再执行最后一行。

```sh
R680A_SIMULATE=1 "${CONTROLLER_ROOT:-/opt/controller}/current/lib/controller_gateway/controller_gateway_node" &
pid=$!
ros2 topic echo /controller/out/feedback_frame --once
ros2 topic hz /controller/out/feedback_frame
kill "$pid"
```

预期每帧 24 字节，频率约 50 Hz。单独复制新版 README 时放在旧包之外，覆盖旧包内的文件会导致校验失败。

**E. 更新与卸载。** 先停止节点。新包在新目录解压、校验、安装。安装器以版本号和内容摘要区分重复构建，切换 `current` 并保留旧版本。回退和卸载步骤见下文“回退”。

### 6. 两块目标板分别原生构建

以下安装目录仅为两块独立目标板的示例，已有部署可保留原有路径。WSL 开发和测试始终使用前述共享目录。每块板只需要对应的源码包。先把压缩包放到该板的 `$HOME` 下。包内只有 `src/`，不含编译产物。以下上板步骤待用实际设备验证。

| 目标板 | 文件 | 工作区示例 |
|---|---|---|
| Orin NX | `R680A-Orin-src.tar.gz` | `~/orin_ws` |
| 已部署 Humble 的主控板 | `R680A-Controller-src.tar.gz` | `~/controller_ws` |

在各板打开一个未加载旧工作区的新终端。下面两组选择本板的一组。如果目标目录已存在，换用新的版本目录，保留原有系统及开机配置。严禁覆盖现有整车工程。

```bash
# 只在 Orin NX 上
ws="$HOME/orin_ws"
archive="$HOME/R680A-Orin-src.tar.gz"
```

```bash
# 只在主控板上
ws="$HOME/controller_ws"
archive="$HOME/R680A-Controller-src.tar.gz"
```

两板分别接着执行。解包失败时停止并核对文件。先确认 `uname -m`、ROS 版本和包列表。

```bash
source /opt/ros/humble/setup.bash
uname -m
echo "$ROS_DISTRO"
mkdir "$ws" && tar -xzf "$archive" -C "$ws" && cd "$ws" && colcon list --names-only
```

只有在当前目录确认为刚创建的工作区且包列表正确时继续。依赖齐全可直接构建。若需要安装缺失的系统依赖，在已完成初始化的 rosdep 环境运行 `rosdep check --from-paths src --ignore-src --rosdistro humble`。核对后按需执行 `rosdep install --from-paths src --ignore-src --rosdistro humble`。Orin 还要核对厂家 CMake 查找的 `nav2_msgs`，不能拷贝本机 x86_64 的解包目录到 ARM 板。

```bash
cd "$ws"
colcon build
source install/setup.bash
colcon list --names-only | while read -r pkg; do
  ros2 pkg prefix "$pkg"
  ros2 pkg executables "$pkg"
done
```

每一项都应来自本板的 `$ws/install`。主控板程序相对路径为 `install/controller_gateway/lib/controller_gateway/controller_gateway_node`，Orin 程序为 `install/turn_on_wheeltec_robot/lib/turn_on_wheeltec_robot/wheeltec_robot_node`。`ros2 run` 用包索引找到当前终端加载的这些程序。不要复制其他机器的库或安装目录。

### 7. 跨板模拟联调

仅在与真车隔离的网络中运行，两端先确认没有旧驱动或其他控制端。新终端加载 Humble，使用原生构建的板再加载本板 `install/setup.bash`。离线安装的控制端还要加载 `. "${CONTROLLER_ROOT:-/opt/controller}/setup.sh"`，核对前缀为活动版本。直接集成到 Yocto 镜像的控制端核对包前缀为 `/opt/ros/humble`。两板先执行 `unset R680A_FRAME_TX R680A_FRAME_RX`，再执行 `export ROS_LOCALHOST_ONLY=0 ROS_DOMAIN_ID=68`，核对中间件和网络发现。按第 4 步的顺序仅执行各板对应的 `ros2 run` 行。不要再执行第 4 步的仅本机设置。核对双方端点、字节、反馈和退出顺序，记录板型、架构、提交、安装路径和实测日志。

## 回退

离线部署先停止模拟节点，进入解压后的安装包目录。执行 `ls -l "${CONTROLLER_ROOT:-/opt/controller}"` 查版本 ID。按需选择一项，示例 ID 替换为实际值。

```sh
# 切回已安装的版本
sh ./install.sh --activate 0.1.0-0123456789ab
# 卸载指定版本
sh ./uninstall.sh 0.1.0-0123456789ab
# 卸载本解压包对应的版本
sh ./uninstall.sh
```

卸载活动版本会移除 `current` 和 `setup.sh` 链接，不会自动选取其他版本。保留其他版本和系统 ROS。若需继续使用，请在新终端加载所选版本。

Yocto 镜像部署时，先停止模拟节点，再恢复上一个已验证的镜像。若要从后续镜像移除该包，撤销本次的 `IMAGE_INSTALL` 追加项并重建。仅在移走配方目录时撤销对应的 `BBFILES` 条目，保留 `meta-test` 原有设置。

先停止 Orin，确认尾帧后停止主控板。WSL 关闭终端即可退出运行环境。板端使用独立版本目录时，新开终端重新加载 Humble 和上一版 `install/setup.bash`。用 `ros2 pkg prefix` 核对路径后再恢复原部署。不要将原厂串口版接入模拟闭环。

如需临时联调仍使用上一版帧话题的对端，在两端启动前执行以下两行，核对两端输出完全一致。完成过渡后，执行 `unset R680A_FRAME_TX R680A_FRAME_RX` 并重启两个新节点。任何时候只启用一对话题。

```bash
export R680A_FRAME_TX=/wheeltec/frame_tx
export R680A_FRAME_RX=/wheeltec/frame_rx
```

## 更新记录

- 2026-12-31　精简 Scarthgap 网关配方，移除安装后的重复检查。保留 `ipcs-uio.inc` 和现有 `local.conf` 设置，仍用 `bitbake controller-gateway` 生成离线包和 `.sha256`。镜像集成、板端安装和回退命令不变。

- 2026-12-31　北向、南向和 IPCS 的头文件均直接放在各自的 `include/`。外部调用方改用 `#include <southbound_transport.hpp>` 和 `#include <ipcs_transport.hpp>`，包含路径指向安装前缀下的 `include/`。重新构建控制端和调用方，节点启动、验收和卸载命令不变。

- 2026-12-31　P3 修订后，协议校验、坏帧日志和模拟实现归入北向目录，南向只传原始字节。重新构建控制端，启动、验收及卸载命令保持不变。

- 2026-12-31　P3 改为双向透传。控制端重新构建后按上表选用 IPCS 或测试源。移除北向周期参数及正常帧打印，自动验收改为比对南向提交字节。安装目录和卸载操作不变。

- 2026-12-31　新增 P2 南向 C++11 库、托管通道替身测试和可选 Yocto 构建。模拟节点不加载该库，实板通道收发仍需单独联调。
- 2026-12-31　IPCS Stub Test 已通过用户审核。[P1 接口设计](CONTROLLER_DESIGN.md#southbound-p1)采用 C++11 纯虚接口与独立实现类，停止时由实现类释放资源。沿用第 4 步运行模拟节点，IPCS 通道测试仍单独启动，无需重新构建或部署。
- 2026-12-31　增加独立的 IPCS 通道测试及 Yocto 配方，配置位于 `southbound_transport/ipcs/config/output/`。运行 ROS 2 模拟闭环时无需安装此测试程序。
- 2026-12-31　[配置参考目录](../controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/config/output/)收录原始头文件、C 源文件和 9 张截图，供查阅与比对。无需重新构建或部署。
- 2026-12-31　新增[串口业务帧协议](../refs/up-down-frames.md)。核对报文时，按上行（北向）查反馈帧，按下行（南向）查指令帧。本次仅更新参考资料和文档，无需重新构建或部署。
- 2026-12-31　主控板按南北向分目录。原 `src/main.cpp` 的 ROS 2 生命周期移入 `northbound_transport/src/run.cpp`。沿用原包名、安装路径、运行命令和话题。更新内网源码时按[主控板 Yocto 部署步骤](#主控板用-yocto-scarthgap-交叉构建)完整导入，再用原配方构建。
- 2026-12-31　已补充 IPCS 文件地图、接入计划和本机编译限制（`2c0fb66`、`0e1cbb7`）。两个 ROS 2 工程与 `c939bf0` 一致，无需重新构建或部署。启动时看到 `Simulation only` 表示仍在使用模拟反馈。
- 2026-12-30　新增 IPCS 驱动参考路径、实板分发及上行计划。当前模拟包无需重新部署。
- 2026-12-30　精简板端 README，补充单串口后台运行、反馈测速和停止步骤。已有安装可直接使用。
- 2026-12-30　修正 Windows 子目录打包命令，保留 Linux 所需的 LF 换行。若自行导出过 CRLF 版，请用本节的新命令重新导出。
- 2026-12-30　配方与源码改用内网 `meta-test/recipes-ros-controller/` 布局。新增板端离线包、完整性与架构检查、独立安装、手动切换、卸载及同目录 README。Orin 和主控板业务代码未变。
- 2026-12-30　新增主控板 Scarthgap 离线配方，同步说明 `meta-test` 目录布局、单包编译、镜像集成、手动启动和回退。原有 `colcon` 构建和两端通信保持不变。
- 2026-12-30　控制器包和节点改为 `controller_gateway`，程序改为 `controller_gateway_node`。两端改用控制器视角的默认帧话题。Orin 包、启动命令及业务话题保留。同步更新控制器源码包导出、部署、回退、单端收帧和双端回归步骤。

- 2026-12-30　Git 统一由 Windows PowerShell 执行，`main` 提交后自动推送至 GitHub。源码打包命令也改为 PowerShell。Windows 检查会先排除构建输出，再判断文件类型，避免访问日志中的 Linux 链接。两端 ROS 2 源码和部署步骤未变，无需重新上板。
- 2026-12-30　Windows 与 WSL 共用一个仓库。两端各自构建安装，去掉开发目录软链接。启动前从对应的 `install/` 加载，闭环日志归入仓库。目标板仍仅拷贝各自的 `src/`。
- 2026-12-29　新增 [Orin NX 开发更新对比](ORIN_DEVELOPMENT_DIFF.md)，对照原厂导入版与 ROS 2 改造版。此次仅更新文档，构建、安装和启动步骤不变，无需重新部署。
- 2026-12-29　实现双端 ROS 2 通信、完整帧打印和模拟反馈。新增 `bash init.sh loop`、源码部署包及虚拟串口对照。说明退出确认、时钟差异与上板限制。
- 2026-12-28　完成厂家基线导入、需求、双端详细设计、Orin 修改边界检查及提交前手册检查。
