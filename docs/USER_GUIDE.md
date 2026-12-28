# R680A 使用与部署手册

适用平台为 R680A 底盘与机械臂、Jetson Orin NX、已部署 ROS 2 Humble 的主控板。更新于 2026-12-28。

**第一次使用，请先做第 1 至 4 步。** 目前可在 WSL 构建、安装并检查原厂程序。两端的新通信节点还没有实现。
不要在真车上运行当前的原厂驱动来测试 ROS 2 通信，它仍会尝试打开串口。

## 功能与边界

目标是将原串口的收发改为 ROS 2。保留 Orin 的业务话题、打包、校验、字节顺序和逐字节解析。
主控板端从零新建独立工程。下面的两个应用话题和接收机制为本次设计，待确认后再实现。

| 数据方向 | 暂定话题 | 你应看到什么 |
|---|---|---|
| Orin NX → 主控板 | `/wheeltec/frame_tx` | 原写入点直接发一条消息。主控板打印帧长、完整十六进制数据和接收结果 |
| 主控板 → Orin NX | `/wheeltec/frame_rx` | 反馈按源端事件或周期发送。Orin 仍逐字节读取，按原逻辑解析并计算里程计 |

建议两个话题均用 `std_msgs/msg/UInt8MultiArray`，由 `data` 承载完整原始字节。只有主控板模拟反馈源拟用 50 Hz。下行没有固定发送频率，原程序不写串口时就不发命令。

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
| `docs/architecture.md`、`docs/verification.md` | 架构边界、双板验收和离线样本 |
| `docs/superpowers/specs/2026-12-28-r680a-frame-transport-design.md` | 逐项对应原始写入、读取和退出处理 |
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

**本次实测用的临时方案**　如果其他构建依赖齐全，只缺 `nav2_msgs`，也可在以下子目录解包。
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

最后一条命令应显示解包路径。若仍报缺包，请先解决依赖问题。临时解包时可能出现缺少 `local_setup.*` 的警告，本次以构建结果、安装前缀和程序列表核实成功。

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
| Orin NX | `$HOME/r680a_deploy/orin_ws` | 改造后的 Orin 包及声明的本地依赖 |
| 主控板 | `$HOME/r680a_deploy/board_ws` | 从零创建的独立主控板通信包及必要接口，不含整车工程和串口库 |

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

待双端代码交付后，本节必须补齐经实测的源码交付路径、包名、可执行名、参数和逐终端启动命令。
目前不提供未经验证的启动指令。

1. 使用与真车隔离的测试环境。各终端加载 Humble 和本端安装目录，确认两端使用同一测试域并能互相发现。
2. 先启动主控板模拟端，再启动 Orin 通信端。在 WSL 使用两个终端，上板时各板一个终端。
3. 用 `ros2 topic info -v` 检查两个最终话题。下行应由 Orin 发布、主控板订阅，上行相反。核对消息类型与 QoS。
4. 在隔离的模拟环境查看主控板逐帧打印，以及 Orin 的 `odom`、`imu/data_raw` 和 `PowerVoltage`。核对原字节、顺序和反馈周期。
5. 先结束 Orin 端，确认主控板收到原退出流程的末帧，再停止主控板端。保留日志和板端验证结果。

### 7. 联调时如何看收发结果

双端交付并按第 6 步启动后，在已加载环境的观察终端执行以下只读命令。当前基线不提供这两个话题。

```bash
ros2 topic info -v /wheeltec/frame_tx
ros2 topic info -v /wheeltec/frame_rx
ros2 topic echo /wheeltec/frame_tx --field data
```

按 Ctrl+C 停止观察。另用 `ros2 topic hz /wheeltec/frame_rx` 查看模拟反馈频率。

- 无业务触发时，模拟反馈持续到达，下行命令保持静默。不能用反馈频率判断下行是否缺帧。
- 一次回充取消或一次安全设置应依次看到两条下行数据。相同机械臂值被原逻辑过滤时没有新数据。
- 机械臂写出长度仍是 11 字节。接收时先按字节还原，原解析器可能从后续帧才同步。检查实际帧序列和主控板日志，不能仅凭话题存在判定成功。

## 回退

本轮只需关闭测试终端即可退出环境。不要把临时目录写入启动脚本。若后续使用版本化部署，先停止新节点，
在全新终端加载原来的 Humble 和上一版工作区的 `install/setup.bash`，用 `ros2 pkg prefix` 核实路径后再恢复原运行方式。

## 更新记录

- 2026-12-28　补充通信架构、十处写入的触发条件和双向观察方法。此次仅更新设计及验收要求，原厂构建、部署和运行入口不变。
- 2026-12-28　新增双板原生构建标准、两个帧话题和部署步骤。WSL Ubuntu 22.04.5 x86_64 上临时补齐 `nav2_msgs` 后，
  原厂 5 个包通过普通构建及符号链接安装验证。原厂串口代码及退出组帧仍有编译警告。未启动节点，未验证双板。
- 每次项目更新，维护者应同步修改受影响的步骤并在此说明变化。若部署步骤不变，写明本次影响和验证结果。
  Git 会检查暂存的手册。新克隆仓库的启用方式见 `docs/verification.md`。
