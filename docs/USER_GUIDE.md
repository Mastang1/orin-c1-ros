# R680A 使用与部署手册

2026-12-29 · ROS 2 Humble · WSL Ubuntu 22.04 · Orin NX 与模拟主控板

**在本机重新构建并跑一次闭环**　打开 Ubuntu 终端，执行以下两行即可。两个工作区已经创建。脚本会依次构建安装，运行主控板测试，拉起模拟进程，校验收发并自动停止。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
bash init.sh loop
```

看到 `loop: 19 writes` 和 `replay: 4 writes` 且退出码为 0 即通过。`Logs` 后是本次日志目录。想让两个进程持续运行，请按第 4 步操作。

## 功能与边界

下行把每次串口写入换成一条 ROS 2 消息。上行把收到的消息恢复为字节流，仍在原位置每次读一个字节。原来的底盘、机械臂、灯光、升降、回充、安全控制、里程计和 IMU 逻辑均保留。主控板在本地打印原始数据，不连接 CM7、串口或执行器，不访问 IPC-SHM。

| 通道 | 方向 | 应观察到的结果 |
|---|---|---|
| `/wheeltec/frame_tx` | Orin → 主控板 | 原回调写几次就发送几次。每次 11 字节，含机械臂的历史尾字节 |
| `/wheeltec/frame_rx` | 主控板 → Orin | 启动即回静止反馈。按最后一次有效速度生成 24 字节反馈，默认每 20 ms 一帧 |

两端都用 `std_msgs/msg/UInt8MultiArray` 的 `data`，QoS 为 Reliable、Volatile、KeepAll。只需这两个板间话题。收到机械臂指令后，主控板在日志确认收帧，不发送动作完成消息。模拟 IMU 和电压使用静态样本。无新速度时保持上次速度，测试结束前要发零速。

**使用范围**　已在 WSL 两个本机进程间验证。主控板是模拟端，不能用来控制真车。两块目标板的原生构建和跨板联调仍待验证。

## 目录与文档

| 内容 | 位置 |
|---|---|
| Windows 正式仓库 | `C:\tangyapeng\wsl_workspace\_car_wsl_development` |
| WSL 仓库 | `/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development` |
| Orin 开发工作区 | `/home/tangyp/r680a_deploy/orin_ws`，`src` 链接到仓库根 `src/`，共 5 个包 |
| 主控板开发工作区 | `/home/tangyp/r680a_deploy/board_ws`，`src` 链接到仓库 `board_ws/src/`，只有 `r680a_frame_board` |
| Orin 适配器 | `src/turn_on_wheeltec_robot/src/ros_frame_port.cpp`。原业务在同目录 `wheeltec_robot.cpp` |
| Orin 改动核对 | [开发更新对比](ORIN_DEVELOPMENT_DIFF.md)提供彩色目录树、逐行差异和收发样例。核对实际驱动时，先查包前缀，再看启动日志中的 `(no UART)` |
| 主控板入口与协议 | `board_ws/src/r680a_frame_board/src/` 下的 `main.cpp`、`frame_board.cpp` 和 `frame_codec.cpp` |
| 开发约束 | `docs/REQUIREMENTS.md`、`AGENTS.md`、`docs/ORIN_DESIGN.md` 第 2、3 节 |
| 设计与样例 | `docs/BOARD_DESIGN.md` 第 3、4 节，`docs/verification.md` 中的对照方法 |
| 使用与状态 | `docs/USER_GUIDE.md`、`docs/INDEX.md`、`docs/references.md`、`progress.md`、`features.json` |

在 Windows 修改正式仓库中的文件，WSL 会直接看到变化。两个工作区的 `build/`、`install/`、`log/` 各自独立。不要在含两个工程的仓库根目录无范围地执行 `colcon build`，也不要把 WSL 的符号链接当作板端源码复制。

## 构建与安装

### 1. 进入 WSL 并检查源码

从 Windows PowerShell 进入 `wsl.exe -d Ubuntu-22.04`。以下代码块均在 Ubuntu Bash 运行。使用未加载其他整车工作区的新终端。

```bash
repo=/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
cd "$repo"
source /opt/ros/humble/setup.bash
echo "$ROS_DISTRO"
command -v colcon
bash init.sh
readlink -f "$HOME/r680a_deploy/orin_ws/src"
readlink -f "$HOME/r680a_deploy/board_ws/src"
```

应显示 `humble`、`Orin worktree: ros-port`，以及两个正确的源码目录。初次在其他机器克隆时，`bash init.sh loop` 会建立缺少的工作区链接。若同名目录已有别的源码，脚本会停止。可通过 `R680A_DEPLOY_ROOT` 指向新的空目录。

每次改动后执行 `python3 tools/check_orin.py`。看到 `vendor` 表示还是原厂串口版，请勿启动。看到 `FAIL` 时用 `git diff a25ef67 -- src/` 和 `git status --short -- src/` 查差异，不要覆盖源码或修改清单。提交前运行 `python3 tools/test_orin.py -v`，同时暂存手册与相关修改，再运行 `python3 tools/check.py --staged`。钩子配置见 `docs/verification.md`。

### 2. 确认本机依赖

本机已有 Humble、colcon 和测试依赖。Orin 原厂 CMake 还会查找 `nav2_msgs`。本次使用经 APT 摘要核对的本地包，解到 `$HOME/r680a_deploy/deps/opt/ros/humble`，只在 Orin 构建时加入 `CMAKE_PREFIX_PATH`。没有全局安装，`ros2 pkg prefix nav2_msgs` 仍可能找不到它。主控板不需要这个包。

在新机器上准备 Humble、编译工具、colcon、rosdep 及各端声明的依赖。Orin 需要 `nav2_msgs`、OpenCV、`cv_bridge`、`image_transport` 等。主控板需要 `ament_cmake`、`rclcpp`、`rcl_interfaces`、`std_msgs` 及测试用的 `ament_cmake_gtest`。自动闭环还需要 Humble 的 `rclpy`、`geometry_msgs`、`nav_msgs` 和 `sensor_msgs`。可在相应工作区按第 6 步检查依赖。

### 3. 分别手工构建

已经执行 `bash init.sh loop` 的读者可跳到第 4 步。仅修改一端时也可以只重建该端。每端使用独立的新终端。

**主控板**

```bash
cd "$HOME/r680a_deploy/board_ws"
source /opt/ros/humble/setup.bash
colcon list --names-only
colcon build
source install/setup.bash
ros2 pkg prefix r680a_frame_board
ros2 pkg executables r680a_frame_board
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
colcon test --return-code-on-test-failure
colcon test-result --verbose
```

**Orin NX**

```bash
cd "$HOME/r680a_deploy/orin_ws"
source /opt/ros/humble/setup.bash
dep="$HOME/r680a_deploy/deps/opt/ros/humble"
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
cd "$HOME/r680a_deploy/board_ws"
source /opt/ros/humble/setup.bash
source install/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
ros2 run r680a_frame_board frame_board_node --ros-args -p feedback_hz:=50.0
```

应持续出现 `TX id=... len=24`。这里的 TX 指主控板发往 Orin，所用话题是 `/wheeltec/frame_rx`。改变 `feedback_hz` 只影响上行。

**终端 B，Orin**

```bash
cd "$HOME/r680a_deploy/orin_ws"
source /opt/ros/humble/setup.bash
source install/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
ros2 run turn_on_wheeltec_robot wheeltec_robot_node
```

应看到 `ROS 2 frame port TX=/wheeltec/frame_tx RX=/wheeltec/frame_rx (no UART)`。原驱动还会打印 `serial port opened`，这是保留的原业务文案。若没有前面的 `no UART` 标志，停止并核对安装前缀。通信节点在驱动进程内，不需额外转发程序。

**终端 C，观察和验收**

```bash
source /opt/ros/humble/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
ros2 topic info -v /wheeltec/frame_tx
ros2 topic info -v /wheeltec/frame_rx
ros2 topic echo /odom --once
ros2 topic echo /imu/data_raw --once
ros2 topic echo /PowerVoltage --once
```

两个通信节点是 `/r680a_frame_port` 与 `/r680a_frame_board`。每个方向应有一个数据源。若需要换名，在启动前给两端设置相同的 `R680A_FRAME_TX`、`R680A_FRAME_RX`，值为不同的绝对话题名，观察指令也随之调整。切换回默认名可执行 `unset R680A_FRAME_TX R680A_FRAME_RX` 后重启两端。

仅在上述模拟环境中，先确认 `ros2 topic info -v /cmd_vel` 只有预期的模拟驱动订阅，再测试一次直行和停止。模拟板会保持最后速度，请执行完整代码块。

```bash
ros2 topic pub --once /cmd_vel geometry_msgs/msg/Twist '{linear: {x: 0.25}}'
ros2 topic echo /odom --once
ros2 topic pub --once /cmd_vel geometry_msgs/msg/Twist '{}'
ros2 topic pub --once /arm_cmd std_msgs/msg/Float32MultiArray '{data: [0.5, 0.0, 0.0, 0.0]}'
```

终端 A 应记录 `RX`，直行对应 `vx_raw=250`。终端 C 应看到 `twist.twist.linear.x` 约为 0.25。机械臂出现 `kind=arm status=RECEIVED`。相同机械臂输入重复发送可能被原业务过滤，原始速度输入每次都会写出。

**退出时先在 B 按 Ctrl+C**，保持 A 运行。等待 A 依次打印 `7B 00 00 00 00 00 00 00 00 7B 7D` 与 `AA 00 00 06 22 01 87 00 08 BB 7D`，确认 B 退出后再停止 A。DDS 确认最多等 4 秒。原循环在退出时偶尔记录 `context is not valid`，原厂程序中也已复现。若退出码非零、尾帧缺失或顺序错误，联调未通过。

### 5. 只重跑自动验收

先停止手工测试。已有安装时可跳过构建，从仓库根目录直接运行以下命令。测试自动启动和回收子进程，业务输入与帧通道均重映射至进程专属名称。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
source /opt/ros/humble/setup.bash
source "$HOME/r680a_deploy/orin_ws/install/setup.bash"
source "$HOME/r680a_deploy/board_ws/install/setup.bash"
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
python3 tools/verify_loop.py
```

`board.log` 是逐帧日志，`loop.hex` 是实际下行，`replay.hex` 是断流回放时的下行，`*.tsv` 记录测试端收发时间。脚本故意发一次长度为 3 的灯光输入，驱动应报长度错误且不下发。`docs/verification.md` 还提供用厂家虚拟串口做逐次对照的方法。

本机一轮测量中，原始单调时钟显示约 50 Hz，普通单调时钟约 45.45 Hz。脚本分别报告频率、间隔中位数和最大间隔。不要用 WSL 测量值推断实板实时性。

## 目标板部署

### 6. 两块目标板分别原生构建

每块板只需要对应的源码包。先把压缩包放到该板的 `$HOME` 下。包内只有 `src/`，不含编译产物。两个包都已在 WSL 空目录解包测试。以下上板步骤待用实际设备验证。

| 目标板 | 文件 | 工作区示例 |
|---|---|---|
| Orin NX | `R680A-Orin-src.tar.gz` | `~/r680a_deploy/orin_ws` |
| 已部署 Humble 的主控板 | `R680A-Board-src.tar.gz` | `~/r680a_deploy/board_ws` |

在各板打开一个未加载旧工作区的新终端。下面两组选择本板的一组。如果目标目录已存在，换用新的版本目录，保留原有系统及开机配置。严禁覆盖现有整车工程。

```bash
# 只在 Orin NX 上
ws="$HOME/r680a_deploy/orin_ws"
archive="$HOME/R680A-Orin-src.tar.gz"
```

```bash
# 只在主控板上
ws="$HOME/r680a_deploy/board_ws"
archive="$HOME/R680A-Board-src.tar.gz"
```

两板分别接着执行。解包失败时停止并核对文件。先确认 `uname -m`、ROS 版本和包列表。

```bash
source /opt/ros/humble/setup.bash
uname -m
echo "$ROS_DISTRO"
mkdir -p "$HOME/r680a_deploy"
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

每一项都应来自本板的 `$ws/install`。主控板程序相对路径为 `install/r680a_frame_board/lib/r680a_frame_board/frame_board_node`，Orin 程序为 `install/turn_on_wheeltec_robot/lib/turn_on_wheeltec_robot/wheeltec_robot_node`。`ros2 run` 用包索引找到当前终端加载的这些程序。不要复制其他机器的库或安装目录。

### 7. 跨板模拟联调

仅在与真车隔离的网络中运行，两端先确认没有旧驱动或其他控制端。新终端分别加载 Humble 和本板 `install/setup.bash`。两板执行 `export ROS_LOCALHOST_ONLY=0 ROS_DOMAIN_ID=68`，核对中间件和网络发现。按第 4 步的顺序仅执行各板对应的 `ros2 run` 行。不要再执行第 4 步的仅本机设置。核对双方端点、字节、反馈和退出顺序，记录板型、架构、提交、安装路径和实测日志。

## 回退

先停止 Orin，确认尾帧后停止主控板。WSL 关闭终端即可退出运行环境。板端使用独立版本目录时，新开终端重新加载 Humble 和上一版 `install/setup.bash`。用 `ros2 pkg prefix` 核对路径后再恢复原部署。不要将原厂串口版接入模拟闭环。

## 更新记录

- 2026-12-29　新增 [Orin NX 开发更新对比](ORIN_DEVELOPMENT_DIFF.md)，对照原厂导入版与 ROS 2 改造版。此次仅更新文档，构建、安装和启动步骤不变，无需重新部署。
- 2026-12-29　实现双端 ROS 2 通信、完整帧打印和模拟反馈。新增 `bash init.sh loop`、源码部署包及虚拟串口对照。说明退出确认、时钟差异与上板限制。
- 2026-12-28　完成厂家基线导入、需求、双端详细设计、Orin 修改边界检查及提交前手册检查。
