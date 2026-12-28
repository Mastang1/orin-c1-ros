# R680A 使用与部署手册

适用平台为 R680A 底盘与机械臂、Jetson Orin NX、已部署 ROS 2 Humble 的主控板。更新于 2026-12-28。

**第一次使用，请先做第 1 至 4 步。** 目前可在 WSL 构建、安装并检查原厂程序。两端的详细设计和源码检查已就绪，新通信节点尚未实现。
不要在真车上运行当前的原厂驱动来测试 ROS 2 通信，它仍会尝试打开串口。

## 功能与边界

目标是将原串口的收发改为 ROS 2。保留 Orin 的业务话题、打包、校验、字节顺序和逐字节解析。
主控板端从零新建独立工程。板间固定使用两个应用话题。设计中下行用 `/wheeltec/frame_tx`，上行用 `/wheeltec/frame_rx`。两个通道均传 `std_msgs/msg/UInt8MultiArray` 的 `data`，下表说明预期行为。

| 数据方向 | 你应看到什么 |
|---|---|
| Orin NX → 主控板 | 原写入点每次写入只发送一条消息。没有写入就没有下行命令。主控板打印帧长、完整十六进制数据和接收结果。 |
| 主控板 → Orin NX | 反馈按源端事件或周期发送。Orin 逐字节读取，按原逻辑解析并计算里程计。模拟反馈周期只影响上行。 |

WSL 本地闭环用速度生成模拟反馈。机械臂等指令只在主控板日志中确认收到，收帧不能证明动作完成。
不增加确认话题，不改帧内容，不拉取 IPC-SHM，不连接 CM7。ROS 2 自带话题和原车业务话题不计入这两个通道。

## 目录与文档

| 位置 | 用途 |
|---|---|
| `C:\tangyapeng\wsl_workspace\_car_wsl_development` | Windows 正式仓库 |
| `/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development` | WSL 看到的同一目录 |
| `src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp` | Orin 原始收发、打包、解析和里程计入口 |
| `src/stepper_arm/`、`src/wheeltec_robot_msg/`、`src/depend/` | 机械臂应用、原车消息、原厂依赖。当前没有主控板通信包 |
| `docs/USER_GUIDE.md`、`docs/INDEX.md` | 本手册和文档索引 |
| `docs/REQUIREMENTS.md` | 两端功能、原始帧兼容要求、强制修改边界 |
| `docs/ORIN_DESIGN.md` | 第 2 节列出只允许修改的四个位置，第 3 节逐项对照原串口接口和 10 处写入 |
| `docs/BOARD_DESIGN.md` | 第 2 节列出新包文件和话题，第 3–4 节说明逐字节打印和模拟反馈，第 5 节为联调草案 |
| `tools/check_orin.py`、`tools/test_orin.py` | 检查 Orin 是否越过通信边界，离线测试禁止的改动 |
| `docs/verification.md` | 原厂收发位置、双板验收和离线样本 |
| `docs/references.md`、`references/` | 厂家 ZIP、手册页码和来源清单 |
| `progress.md`、`features.json` | 哪些功能已验证，哪些还不能部署 |

## 构建与安装

### 1. 打开 WSL 并确认环境

在 Windows PowerShell 执行下列命令。后续代码块均在 Ubuntu 的 Bash 中执行。

```powershell
wsl.exe -d Ubuntu-22.04
```

新开终端，不要预先加载其他机器人工作区。依次执行每一步，命令报错时先检查原因。确认下面的输出包含 `humble`、`colcon` 和 5 个包。

```bash
repo=/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
cd "$repo"
source /opt/ros/humble/setup.bash
echo "$ROS_DISTRO"
command -v colcon
colcon --log-base /dev/null list --base-paths src --names-only
bash init.sh
```

有两个原厂 ZIP 且源码尚未改造时，还可运行 `bash init.sh archives`。此时应显示 65 个文件校验通过。
以后修改工作源码请用普通检查 `bash init.sh`，无需修改厂家清单。

### 1.1 每次修改后先确认没有改到业务

在仓库根目录执行以下命令。它们只读取源码，不打开串口。第二条用内存中的副本验证 10 处写入和其他业务改动能否被拦截。

```bash
cd "$repo"
python3 tools/check_orin.py
python3 tools/test_orin.py -v
```

- 输出 `vendor` 表示仍是完整的原厂串口代码。当前应看到这个结果，不可进入双端运行步骤。
- 输出 `ros-port` 表示源文件差异在许可范围内。仍须审查新实现，再做构建和逐帧验收。
- 输出 `FAIL` 时先看报错文件，再执行 `git diff a25ef67 -- src/` 和 `git status --short -- src/`。不要重写厂家清单或直接覆盖现有工作。
- 提交时把手册与相关变更一起暂存，再运行 `python3 tools/check.py --staged`。正常应出现 `Orin index` 和 `Orin worktree` 两项通过。Git 钩子启用与自测见 `docs/verification.md`。

### 2. 检查依赖

```bash
ros2 pkg prefix nav2_msgs
rosdep check --from-paths src --ignore-src --rosdistro humble
```

- 若 `nav2_msgs` 找不到，两个原厂应用均会在 CMake 配置阶段失败。本机曾出现这个问题。
- 若提示 rosdep 尚未初始化，只在首次配置时执行 `sudo rosdep init`，再以普通用户执行 `rosdep update`。
- 需要长期使用时，可在检查完拟安装的依赖后执行下列命令。它们会修改 Ubuntu 的软件包。主控板无需照搬整车依赖。

```bash
cd "$repo"
sudo apt update
sudo apt install ros-humble-nav2-msgs
rosdep install --from-paths src --ignore-src --rosdistro humble
rosdep check --from-paths src --ignore-src --rosdistro humble
```

**原厂基线构建用过的临时方案**　如果其他构建依赖齐全，只缺 `nav2_msgs`，也可在以下子目录解包。
无需全局安装。仅用于本地编译检查，不能让 rosdep 把它识别为已安装的软件包。
请维持同一终端并直接执行第 3 步。新终端需要重新设置这些路径。

```bash
dep_dir=$(mktemp -d /tmp/r680a-deps.XXXXXXXX)
(cd "$dep_dir" && apt-get download ros-humble-nav2-msgs &&
  dpkg-deb -x ros-humble-nav2-msgs_*.deb unpacked)
prefix="$dep_dir/unpacked/opt/ros/humble"
export AMENT_PREFIX_PATH="$prefix:$AMENT_PREFIX_PATH"
export CMAKE_PREFIX_PATH="$prefix${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
export LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
ros2 pkg prefix nav2_msgs
```

最后一条命令应显示解包路径。若仍报缺包，请先解决依赖问题。临时解包时可能出现缺少 `local_setup.*` 的警告，原厂基线以构建结果、安装前缀和程序列表核实成功。

### 3. 在干净目录构建并安装

下面用 Linux 临时目录演示，避免污染仓库或覆盖已部署工程。记下打印出的路径。

```bash
ws=$(mktemp -d /tmp/r680a-baseline.XXXXXXXX)
cp -a "$repo/src" "$ws/src"
cd "$ws"
pwd
colcon build
```

出现 `Summary: 5 packages finished` 后进入下一步。若有失败或中止，先看 `log/latest_build/包名/stderr.log`。
`colcon build` 已完成安装。`build/` 是构建中间文件，`install/` 是可加载的安装目录，`log/` 保存构建日志。
临时目录只保留本次源码快照，更新源码后请重新复制到新的空目录再编译。

日常开发可在依赖检查通过后改用仓库的 `bash init.sh build`。它先检查 rosdep，再使用 `--symlink-install`，
默认生成 `$HOME/.cache/r680a_wsl_development/install/setup.bash`。使用此入口时，先设置 `ws=$HOME/.cache/r680a_wsl_development` 再执行第 4 步。

## 运行与验证

### 4. 检查装到了哪里

接续第 3 步的终端。下列命令只查询程序，不会启动节点。

```bash
cd "$ws"
source install/setup.bash
ros2 pkg prefix turn_on_wheeltec_robot
ros2 pkg executables turn_on_wheeltec_robot
ros2 pkg prefix stepper_arm
ros2 pkg executables stepper_arm
```

两个前缀应来自本次的 `$ws/install/`。驱动包应列出 `wheeltec_robot_node` 和 `ImuProcessor`。
机械臂包应列出 `arm_2_keyboard_control`、`auto_pick_colorBlock` 和 `car_avoidance`。
若出现旧工程路径，另开终端，先加载 Humble，再加载本次的 `install/setup.bash`。

`source` 把包注册到当前终端的查找路径。后续 `ros2 run 包名 可执行名` 会从该包安装目录下的
`lib/包名/` 查找程序。**当前请在这里停止。** 双端模拟节点尚未提供，不能用上面列出的原厂程序替代。

## 目标板部署

### 5. 两端工程交付后分别原生构建

以下是交付约定，尚未上板验证。下表给出首次部署路径。后续每次部署使用新的版本目录，保留旧版本和原有开机配置。
两块板使用同一提交中各自对应的源码。只传 `src/` 和必要的接口源码，不传 WSL 生成的文件。
主控板已经部署 Humble，直接加载现有环境即可。

| 目标板 | 建议工作区 | 放入 `src/` 的内容 |
|---|---|---|
| Orin NX | `$HOME/r680a_deploy/orin_ws` | 对应提交根 `src/` 下的 5 个包，含经检查的 `turn_on_wheeltec_robot` |
| 主控板 | `$HOME/r680a_deploy/board_ws` | 对应提交 `board_ws/src/` 下的 `r680a_frame_board`，不含整车工程和串口库 |

首次部署时先在两块板的普通用户终端分别创建上表所列工作区。只在对应板上执行相应的一行。

```bash
# Orin NX
mkdir -p "$HOME/r680a_deploy/orin_ws/src"
# 主控板
mkdir -p "$HOME/r680a_deploy/board_ws/src"
```

按上表复制对应版本的文件，各包的 `package.xml` 应在 `src/` 下的包目录中，不能把整车 `src/` 复制给主控板。
在 Orin 上执行 `cd "$HOME/r680a_deploy/orin_ws"`，在主控板上执行 `cd "$HOME/r680a_deploy/board_ws"`。
确认进入了正确目录且已放入源码，再在两块板上分别执行下列命令。若板上 Humble 安装位置不同，加载实际的环境脚本。

```bash
source /opt/ros/humble/setup.bash
uname -m
echo "$ROS_DISTRO"
colcon list --base-paths src --names-only
```

检查包列表，空列表或缺少本端目标包时立即停止。确认依赖齐全后在同一目录继续。

```bash
colcon build
source install/setup.bash
colcon list --base-paths src --names-only | while read -r pkg; do
  ros2 pkg prefix "$pkg"
  ros2 pkg executables "$pkg"
done
```

每个包都应指向本板当前工作区的 `install/`。需要手改源码、CMake、包清单或拷贝其他平台的库时，判定部署未通过。

### 6. 两端联调与停止

**以下是设计阶段的启动顺序。当前原厂版请停在第 4 步。** 改造完成后只在确认隔离的测试环境按两份设计中的命令启动。板端首次部署还需要单独记录实测结果。

1. 先确认改造版通过源码检查，再核实两个终端各自的 `ros2 pkg prefix` 都指向第 5 步的新安装。仅凭 `wheeltec_robot_node` 名称无法区分原厂串口版和改造版。
2. WSL 模拟时为每个终端设置相同、独占的测试域，例如 `export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68`。两块板之间测试时要使用隔离网络，双方均取消仅本机限制，保持域一致。
3. 终端 A 按 `docs/BOARD_DESIGN.md` 第 5 节启动 `r680a_frame_board` 包的 `frame_board_node`。它启动后即按 `feedback_hz` 发静止反馈，设计默认 50 Hz。
4. 终端 B 按 `docs/ORIN_DESIGN.md` 第 6 节启动 `turn_on_wheeltec_robot` 包的 `wheeltec_robot_node`。通信适配器在这个进程内创建，不需要第三个转发程序。
5. 终端 C 参照第 7 步核对两个通道。停止时先结束 Orin，确认主控板依次打印停车和收臂帧，再结束主控板。如果缺帧，保留双方日志并判为待排查。

### 7. 联调时如何看收发结果

本节供双端工程交付后使用。当前基线没有板间通信话题。联调时用 `ros2 topic list -t` 核对实际话题和类型。
在已加载 Humble 且测试域相同的观察终端逐项执行下列命令。持续输出的命令按 Ctrl+C 结束观察后再执行下一条。

```bash
ros2 topic info -v /wheeltec/frame_tx
ros2 topic info -v /wheeltec/frame_rx
ros2 topic echo /wheeltec/frame_tx
ros2 topic hz /wheeltec/frame_rx
ros2 topic echo /odom --once
ros2 topic echo /imu/data_raw --once
ros2 topic echo /PowerVoltage --once
```

下行应从 `/r680a_frame_port` 到 `/r680a_frame_board`，上行相反。两端设计采用 Reliable、Volatile、KeepAll。按实际发现结果核对类型和 QoS。若启动前在双方用 `R680A_FRAME_TX`、`R680A_FRAME_RX` 改了名称，观察命令也要使用同名话题。

- 无业务触发时，模拟反馈持续到达，下行命令保持静默。不能用反馈频率判断下行是否缺帧。
- 一次回充取消或一次安全设置应依次看到两条下行数据。相同机械臂值被原逻辑过滤时没有新数据。
- 机械臂写出长度仍是 11 字节。接收时先按字节还原，原解析器可能从后续帧才同步。检查实际帧序列和主控板日志，不能仅凭话题存在判定成功。

## 回退

本轮没有安装新通信节点，关闭测试终端即可退出环境。不要把临时目录写入启动脚本。若后续使用版本化部署，先停止新节点，
在全新终端加载原来的 Humble 和上一版工作区的 `install/setup.bash`，用 `ros2 pkg prefix` 核实路径后再恢复原运行方式。

## 更新记录

- 2026-12-28　增加 Orin 和主控板两份详细设计、每次修改后的边界检查、拟定部署路径与联调顺序。核对了原厂源码及临时副本的接口语法。构建入口不变，当前没有可启动的双端改造版。

- 2026-12-28　通信要求集中到 `docs/REQUIREMENTS.md`。原厂收发位置和测试样本见 `docs/verification.md`。构建、安装和运行入口不变。
- 2026-12-28　新增双板原生构建标准、两个帧话题和部署步骤。WSL Ubuntu 22.04.5 x86_64 上临时补齐 `nav2_msgs` 后，
  原厂 5 个包通过普通构建及符号链接安装验证。原厂串口代码及退出组帧仍有编译警告。未启动节点，未验证双板。
- 每次项目更新，维护者应同步修改受影响的步骤并在此说明变化。若部署步骤不变，写明本次影响和验证结果。
  Git 会检查暂存的手册。新克隆仓库的启用方式见 `docs/verification.md`。
