# 本地检查与验收

## Codex 执行前校验

在 Codex 中打开本仓库并信任项目。在「设置 → Hooks」或 CLI 的 `/hooks` 中审阅本项目的两项钩子，确认后启用。
更改钩子定义后需要重新审阅。可在项目中新开会话核对加载情况。从别的工作目录访问本项目时，不能假定会自动加载。

[项目钩子](../.codex/hooks.json) 在提交请求（`UserPromptSubmit`）和每次工具调用（`PreToolUse`）前
运行[检查脚本](../tools/require_model.py)。只接受事件顶层的 `model` 精确匹配 `gpt-6.3-astra`。
标识缺失、模型不符或输入损坏时返回 2 并停止。Windows 使用 `python`，Linux 使用 `python3`。两侧都通过文件路径定位校验脚本，不调用 Git。

工具检查仅放行命令行、文本补丁、模型核验、向用户询问和请求权限。拒绝桌面控制、浏览器自动化、
通用交互式脚本工具与未识别的工具。遇到命令行权限问题先向用户说明并询问，禁止切换到图形界面操作。
检查脚本能识别部分常见的界面自动化命令，无法分析所有外部脚本。调用脚本前也要遵守[项目规则](../AGENTS.md)。
钩子只覆盖 Codex 支持的事件，不影响用户手动打开的终端。

`bash init.sh` 使用离线用例检查配置、命令行放行、询问通道、模型拒绝和界面工具拦截。
客户端需单独信任。可在 `/hooks` 核对两项钩子及其来源，不需要启动桌面自动化做验证。
详情见 [Codex Hooks 官方说明](https://learn.chatgpt.com/docs/hooks)。

## 手册随提交更新

`docs/USER_GUIDE.md` 是给部署人员的主文档。每次更新都要修订受影响的步骤，并说明验证结果。
所有 Git 命令、暂存区检查和 Git 钩子测试只用 Windows PowerShell 与 Git for Windows。执行 `Set-Location -LiteralPath 'C:\tangyapeng\wsl_workspace\_car_wsl_development'` 进入共享仓库。新克隆后先执行下列命令。若已有其他 Git 钩子，先检查并保留原有逻辑。

```powershell
git config --local core.hooksPath .githooks
git config --get core.hooksPath
python tools/test_guide.py -v
```

本仓库的 [pre-commit](../.githooks/pre-commit) 调用 `tools/check.py --staged`。
`git am` 和自动创建合并提交时也复用此检查。非空更新需要同时暂存手册，删除、只改日期或空白、缺少必要章节都会被拒绝。
先检查 `git diff --cached`，再执行 `git add docs/USER_GUIDE.md` 并重新提交。只修改工作区文件不够。
脚本检查暂存版本和章节。命令与本次功能是否一致仍需按手册实测。此 Git 钩子与 Codex 的模型校验相互独立。

若此机器的 Git 因仓库所有者不同而中止，请先核实目录和所有者。
确认是本仓库后，可在本次 Git 命令中加 `-c safe.directory=C:/tangyapeng/wsl_workspace/_car_wsl_development`，无需全局放行。

## 提交后自动推送

在本机共享仓库使用 [post-commit](../.githooks/post-commit)。开启前确认 `git remote get-url --all origin` 与 `git remote get-url --push --all origin` 都只输出 `git@github.com:Mastang1/orin-c1-ros.git`，并确认 GitHub SSH 已授权。当前仓库已配置，以下命令供重新配置和核对使用。

```powershell
git config --local core.hooksPath .githooks
git config --local r680a.autoPush true
git config --local --get r680a.autoPush
python tools/test_guide.py -v
```

提交前、提交后及推送前均调用 [Windows 环境检查](../.githooks/windows-only)。只读 Git 操作按项目规则同样限于 Windows。新克隆需单独启用钩子和自动推送。测试在 `log/` 下用临时 Git 仓库和模拟 SSH 离线验证。钩子只在本地 `main` 提交后触发，向 `origin/main` 推送该提交及其未发布的历史。多地址、目标不符或镜像配置会阻止推送。远端有独立提交时，普通推送会被拒绝。

Git 可能在推送失败后仍显示提交成功。先核实上述两个地址，排除 SSH 或网络故障，再执行 `git fetch origin main` 和 `git log --oneline --left-right origin/main...HEAD`。若出现 `<` 表示远端有本地未包含的提交，先停下确认合并方案。若只有预期的 `>` 提交，在 `main` 上执行以下命令重新触发钩子并核对提交号。若远端尚未创建 `main`，先用 `git ls-remote origin` 确认仓库为空。

```powershell
git hook run post-commit
git rev-parse HEAD
git ls-remote --exit-code origin refs/heads/main
git status --short --branch
```

两个完整提交号一致才算已同步。若首次推送后缺少跟踪分支，执行 `git branch --set-upstream-to=origin/main main`。

## Orin 通信边界

[Orin 设计](ORIN_DESIGN.md)第 2 节与 [检查器](../tools/check_orin.py)固定 `a25ef67` 导入清单。全部 61 个原始源码树文件逐字节比对，不能通过修改清单或上一个提交隐藏差异。

```powershell
# 每次修改后，仓库根目录
python tools/check_orin.py
python tools/test_orin.py -v
git diff a25ef67:src HEAD:orin_ws/src
git status --short -- orin_ws/src/
# 暂存后，包含手册与原始源码边界
python tools/check.py --staged
```

- `vendor` 仅指完整基线。`ros-port` 只允许 `wheeltec_robot.h:21,203`、`wheeltec_robot.cpp:513`、`CMakeLists.txt:61` 四处字面替换以及两个规定的新文件。检查器在内存撤回替换，原文件哈希必须与导入清单一致。其余源码树中的新文件、删除、链接、换行或业务改动都会失败。工作区忽略 `__pycache__` 中的 `.pyc`。
- 新增头文件与设计中的声明逐字节匹配。实现文件限 `orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp`，检查器核对其头文件引用。实现逻辑必须另行评审，特别检查是否改写帧、引入业务逻辑或另加定时下行。完整功能还需通过构建和收发测试验证。
- Git 钩子对暂存区和工作区分别检查，不能通过只暂存合法部分或暂存后恢复文件掩盖业务改动。`python tools/check_orin.py --staged` 可单查 Git 暂存区。若 Windows 因所有权拒绝访问，核实后可用上节的单次 Git 选项加 `hook run pre-commit`。
- `tools/test_orin.py` 在内存验证合法替换、缺项、10 个写入长度、同一行夹带逻辑、阈值、回调、积分、校验、超时、其他包与清单。`tools/test_guide.py` 在隔离 Git 仓库实际测试手册及两种越界提交。测试不向正式源码写入内容。

## 2026-12-29 实测与复现

WSL Ubuntu 22.04.5 x86_64、ROS 2 Humble、`rclcpp 16.0.21`、`rmw_fastrtps_cpp 6.2.10`。测试域 68 仅本机可见。默认话题的手工测试另用空闲域 93。两个开发工作区和两份独立源码包均在 WSL 完成编译、安装和运行。没有连接真实设备。

| 检查 | 结果 |
|---|---|
| 原厂基准 | 修改前核对 2 个厂家 ZIP、61 个源码树文件及 4 个参考文件。改造后 `check_orin.py` 只接受指定的四处字面替换和两个新文件，10 处写入仍在原位 |
| 构建与安装 | Orin 5 个包，板端 1 个包。部署包均仅含 `src/`，解包后与正式源码逐文件比对，空目录分别执行 `colcon build` 成功 |
| 主控板单元测试 | 4 个编码解码与 2 个节点测试全部通过。`colcon test-result` 还会统计两个 CTest 项，显示共 8 项 |
| 原厂实际写入 | 从 `a25ef67` 重新构建驱动，用 Linux PTY 代替设备。`strace` 在伪终端记录 19 次 `write`，每次 11 字节并返回 11。共 209 字节。以系统调用确定边界 |
| 双进程对照 | 同样输入，ROS 2 下行 19 条，主控板确认 19 条。逐帧对齐全部 209 字节、次序和长度，无多发、漏发、错序或字节差异。另验证重复速度、过滤机械臂和非法 RGB |
| 上行回放 | 半帧等待超过 2 秒，期间原回调处理安全双写，恢复后接续。空消息不推进解析，坏 BCC 不生成里程计。连发 19、8、24、24 字节帧，测距 1.25 m、充电标志、负速度及零速均正确。第 12 个有效底盘帧出现首条电压。回放共 4 条下行，含 2 条退出帧 |
| 默认话题 | 手工 `ros2 run` 查询两方向均 1 个发布者、1 个订阅者，均为 Reliable、Volatile。`/cmd_vel` 发 X 速度 0.25 m/s，`/odom` 反馈 0.25，电压 24 V。零速、机械臂与退出停车、收臂均逐条收到，两端返回 0 |
| 运行时钟 | 部署包一轮观察 159 条上行。`CLOCK_MONOTONIC_RAW` 为 50.02 Hz，中位 19.99 ms，最大 20.67 ms。`CLOCK_MONOTONIC` 为 45.47 Hz，中位 21.99 ms，最大 22.74 ms。测试端记录的是观察间隔，不代表实时性保证 |

**限制**　WSL 构建中可见时钟偏移警告，以及厂商 serial 库和退出收臂第 895、898 行的原有转换警告。原厂 `wheeltec_robot.h:203` 注释末尾保留一个空格，`git diff --check` 会提示该行。边界检查要求保留该处原始字节。若 Ctrl+C 恰好发生在读等待，原控制循环末尾还会调用 `spin_some`，偶尔记录已关闭的 ROS 上下文。原厂 PTY 测试同样复现。保留其实现，另查实际两条尾帧和退出码。

本机跨进程 DDS 确认曾在 2 秒内未完成，而主控板已完整收到帧。独立探测观察到约 2.9 秒的确认等待，通信关闭改为最多等待 4 秒，复测成功。原 2000 ms 读取超时不变。无对端、网络断开或强制结束均不保证交付。默认上行频率不决定下行发送时机。

### 2026-12-30 共享目录复核（更名前的记录）

从共享仓库根运行 `bash init.sh loop`。`ros2 pkg prefix` 确认 5 个 Orin 包均从 `orin_ws/install/` 加载，主控板包从 `board_ws/install/` 加载。CMake 在仓库内 `.wsl/deps/` 找到本机的 `nav2_msgs`。本次使用本机隔离域 86，主控板测试汇总 8 项、0 错误、0 失败。正常闭环记录 19 次写入，分段和超时等回放记录 4 次写入，两次均收到停车和收臂帧。各次日志以终端打印的 `log/loop-*/` 路径为准。仍有时钟偏移和原厂转换警告。此次只验证 WSL，不含新的原厂 PTY 对照和实板运行。

### 2026-12-30 控制器命名迁移回归

WSL Ubuntu 22.04 x86_64、Humble，全部使用 `ROS_LOCALHOST_ONLY=1`。下表的日志均位于本机共享仓库的 `log/`，不随源码提交。旧控制端构建目录保存在 `.wsl/previous-board/`，新控制器从干净的工作区构建。

| 运行方式 | 结果 | 本机日志 |
|---|---|---|
| 域 96，`bash init.sh loop` | 控制端 1 包、Orin 5 包成功。控制端测试汇总 8 项，0 错误、0 失败、0 跳过。重映射后的闭环 19 次写入、回放 4 次，176 帧反馈，原始单调时钟 50.01 Hz | `loop-d52q09q1/` |
| 域 94，`python3 tools/verify_loop.py --default-topics` | 下行 `/controller/in/command_frame` 由 `r680a_frame_port` 发布，`controller_gateway` 订阅。上行 `/controller/out/feedback_frame` 方向相反。两个话题的类型均为 `std_msgs/msg/UInt8MultiArray`。175 帧反馈，原始单调时钟 50.00 Hz，普通单调时钟 45.45 Hz | `loop-xj1fy974/` |
| 域 95，`--vendor` | 从 `a25ef67` 导出并核实 61 个原厂文件，重编译原驱动。虚拟串口 19 次写入、ROS 2 消息和控制器 RX 日志逐帧一致，共 209 字节。两种闭环模式的 `loop.hex` 也与 `vendor.hex` 完全一致 | `loop-juqfhdfa/` |
| 域 97，控制器单独运行 | 直接发布直行、停止、机械臂和 3 字节非法帧。依次打印 250、0、机械臂收帧确认、长度错误拒收 | `controller-rx-_km0srh4/controller.log` |

初次构建可见 WSL 时钟偏移警告，重新构建通过。原厂虚拟串口和改造驱动在收到退出信号后都出现过上下文已关闭的错误日志。两者均依次写出停车、收臂帧并以 0 退出。模拟闭环没有连接实车、CM7 或 IPC-SHM。默认话题的验收步骤见[使用手册](USER_GUIDE.md)。

### 重跑检查

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
bash init.sh
python3 tools/test_orin.py -v
bash init.sh loop
```

改造版若有两个本地原包，可单独运行 `python3 tools/check.py --archives` 核对原包。`bash init.sh archives` 同时核对原包和未改动的基线。它与 `bash init.sh baseline` 都要求 `orin_ws/src/` 完全等同于未经修改的原厂源码，仅用于未改造的导入状态。不要为使这两条命令成功改写任何基线。

### 与原厂虚拟串口逐次对照

先完成使用手册中的双端安装。需要 `strace` 和仓库中的 `a25ef67`。先用 Windows PowerShell 导出基线，后续构建和模拟只在没有实车控制器的隔离 WSL 环境中进行。脚本使用新建的 `/dev/pts/*` 虚拟串口、独立进程话题名和原厂程序路径。原厂程序由脚本自动启动和停止，不手工运行原厂驱动。

```powershell
Set-Location -LiteralPath 'C:\tangyapeng\wsl_workspace\_car_wsl_development'
New-Item -ItemType Directory -Force -Path .wsl/packages | Out-Null
git archive --format=tar -o .wsl/packages/vendor-a25ef67.tar a25ef67 src
```

在 WSL 解包并构建。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
source /opt/ros/humble/setup.bash
vendor_ws=$(mktemp -d "$PWD/.wsl/vendor.XXXXXXXX")
tar -xf .wsl/packages/vendor-a25ef67.tar -C "$vendor_ws"
(
  cd "$vendor_ws" || exit 1
  dep="/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development/.wsl/deps/opt/ros/humble"
  if [ -d "$dep" ]; then
    export CMAKE_PREFIX_PATH="$dep${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
  fi
  export MAKEFLAGS=-j2
  colcon build --packages-up-to turn_on_wheeltec_robot --parallel-workers 2
)
source orin_ws/install/setup.bash
source controller_ws/install/setup.bash
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
python3 tools/verify_loop.py --vendor "$vendor_ws/install/turn_on_wheeltec_robot/lib/turn_on_wheeltec_robot/wheeltec_robot_node"
```

在脚本输出的日志目录中核对 `serial.trace`、`vendor.hex`、`loop.hex`、`south.bin`、`controller.log` 与 `replay.hex`。`*.tsv` 包含观察时刻、事件和原始值，可比对触发顺序、延迟和间隔。`vendor.hex` 与 `loop.hex` 应逐字节相同，`south.bin` 必须等于按序拼接的下行原始字节。P3 起 `controller.log` 仅记录运行方式和错误。厂商对照跑的是同一组业务输入，反馈源为虚拟静止帧，双端闭环另按实际速度回传。本次没有验证双板网络、拥塞丢包、异常掉电和真实执行机构。

## 构建与双板验收

按[使用与部署手册](USER_GUIDE.md)验证 WSL 和两块目标板。每端记录提交、源码清单、系统版本、`uname -m`、`ROS_DISTRO`、构建命令、安装前缀和可执行文件。
使用同一版本中本端的源码独立执行 `colcon build`。检查新终端加载本端安装环境后的包路径，排除旧工作区、手工修改或其他平台产物。
联调时核对两个方向的发布、订阅关系、消息类型和 QoS。只验证 WSL 时，两块板仍标记为待验证。

## 原厂收发位置

以 `a25ef67` 的 `src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp` 为准。下行次数按实际写入计数。联调时记录每处调用的触发条件、顺序、长度和完整字节。

| 输入或阶段 | 原写入行 | 预期下行消息 |
|---|---|---|
| `set_rgb_color` | 83 | 输入长度为 4 时 1 条，否则 0 条 |
| `/cmd_vel` | 130 | 每次进入回调 1 条，包括重复速度和零速度 |
| `arm_cmd` | 179 | 任一关节与上次接受值之差的绝对值大于 0.01，或夹爪变化时 1 条，否则 0 条 |
| `lift_column_height` | 216 | 原通道打开条件成立时 1 条，否则 0 条 |
| `robot_recharge_flag` | 426、446 | 启动 1 条。取消依次为取消帧、零速帧 |
| `chassis_security` | 474、492 | 开与关均依次发送设置帧、状态帧 |
| 正常退出 | 880、907 | 先停车，再收臂，各 1 条。第 914 行关闭通道 |

- 第 513 行一次读取 1 字节，第 523–543 行依赖前一字节判断帧头。第 661–716 行保留原控制循环和回调顺序。第 838 行的原读取超时为 2000 ms。
- 头文件 `include/turn_on_wheeltec_robot/wheeltec_robot.h` 中发送数组为 11 字节。机械臂第 174 行写入下标 9，第 471 行安全设置的尾字节赋值位于注释内。两种情况下都要核对下标 10 的历史值。

## 通信替换的验收用例

以下是验收条件，具体已验证范围见上表。基准为 `a25ef67`，测试只用隔离的虚拟串口、模拟端和录制数据。不得启动真车节点。

1. **录制。** 使用相同初值、业务输入与反馈时序。在测试端按实际调用记录原写入点、触发次序、相对时间、长度和全部字节。虚拟串口可能拆分或合并读取，不能用对端 read 次数代替原 write 次数。
2. **回放。** 对齐原业务事件、回调和写入点，再对照下行发布记录及南向发送记录。上行对照注入数据、逐次 read 返回字节及原业务输出。测试编号和时间只写入测试日志。
3. **判定。** 连接已建立的正常场景要求零漏发、零多发、零错序、零字节差异。不得改变触发源、原周期配置、分支和回调执行顺序。分别记录发送时刻、接收时刻和抖动，不能只比较平均频率。

| 用例 | 应有结果 |
|---|---|
| 静默、事件和周期 | 仅上行反馈时下行 0 条。相同速度连续触发 3 次下行 3 条。上游按原周期触发 N 次有效写入就发 N 条，不因模拟频率变化而改变 |
| 原业务条件 | RGB 长度错误、未变化的机械臂、升降通道未打开均不发。原条件满足时每次写入发 1 条 |
| 同一回调连续写入 | 启动回充 1 条，取消回充 2 条，安全开、关各 2 条。逐次比对第 1 条是否被第 2 条覆盖 |
| 旧尾字节 | 全新实例的首个机械臂有效命令或首个安全设置，首次写出的第 11 字节为 `00`。在速度命令后分别重测，应为 `7D` |
| 上行流 | 同一串 24 / 19 / 8 字节样本分别整帧、分段、连帧、夹坏校验回放。有效字节、原判帧结果和业务发布序列与基线一致，不人工保证首帧被接受 |
| 空读与恢复 | 中途停流超过 2 秒不推进解析、不虚构字节，循环尾仍处理回调。恢复后接续原状态。仅由第 513 行检查读取长度，不能修改其上的逻辑 |
| 正常退出 | 等待输入时请求正常退出，主控板保持运行。确认收到停车帧、收臂帧各一次且顺序正确，再停主控板。断链、拥塞和异常退出单独记录 |
| 模拟闭环 | 在隔离环境覆盖静止、直行、转向和停止。主控板按反馈周期上报原始速度，Orin 按原逻辑积分，校验 IMU、电压发布条件。机械臂核对南向提交字节 |

### 可手算的下行样本

以下为由组帧源码推导的测试期望，非实测记录。仅用于离线比对，不向真车发送。

| 初始状态及输入 | 预期下行字节（十六进制） |
|---|---|
| 全新实例，机械臂输入 `[0.5, 0, 0, 0]` | `AA 01 F4 00 00 00 00 00 5F BB 00` |
| 全新实例，速度仅 X 为 0.25 m/s | `7B 00 00 00 FA 00 00 00 00 81 7D` |
| 紧接上一行速度，首次输入同一机械臂值 | `AA 01 F4 00 00 00 00 00 5F BB 7D` |
| 紧接上一行，机械臂值原样重复 | 0 条 |

[通信改造需求](REQUIREMENTS.md) · [使用与部署手册](USER_GUIDE.md)

## 主控板离线安装包回归

2026-12-30，在 WSL Ubuntu 22.04 x86_64 和 Humble 上验证，仅连接本机隔离模拟域。源码迁移后先在根目录执行 `bash init.sh loop`，再执行 `python3 -B tools/test_offline.py -v`。测试在仓库的 `.wsl/` 中创建隔离安装目录，无需管理员权限或修改系统 ROS。

| 检查 | 本机结果 |
|---|---|
| 新路径的 colcon 构建和闭环 | 域 98，控制端测试汇总 8 项通过。177 条反馈，原始时钟 50.01 Hz，19 次正常写入和 4 次回放通过。见本地 `log/loop-4n6xskkb/`。构建出现 WSL 时钟偏差警告 |
| 配方与部署任务 | 用 BitBake 2.8.1 的解析和取源接口加载 Scarthgap 上游类，校验两份本地输入。用 x86_64 工具链在解包的源码上原生编译，执行展开的安装和部署函数，核对归档与 SHA-256 |
| 离线包启动 | 域 99，解压、安装、加载 `setup.sh`、确认 ROS 包前缀，运行节点并发送 11 字节零速帧。RX 正确，收到 10 条 24 字节反馈，退出码 0，卸载后安装目录为空。见本地 `log/yocto-offline-bb-6adaye3v.log` |
| 离线管理测试 | 4 组通过。覆盖重复安装、同版本不同内容切换、回退、卸载、损坏包、非本包文件与链接、越界版本、架构不符及重复打包一致性 |

内网验收须在已有层运行 `bitbake controller-gateway`，核对实际 `MACHINE`、`TARGET_ARCH`、校验文件和 [部署步骤](USER_GUIDE.md#主控板用-yocto-scarthgap-交叉构建)。记录 ARM64 板上运行、切换和卸载结果。WSL 未执行内网完整任务图，未验证实板或真车。
