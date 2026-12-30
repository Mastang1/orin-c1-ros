# R680A · Orin NX 开发更新对比

**改动集中在 [turn_on_wheeltec_robot](../orin_ws/src/turn_on_wheeltec_robot/)**。原厂驱动继续组帧、判帧和处理业务，新增的 `RosFramePort` 负责通过 ROS 2 传输原始字节。原有 10 处 `write()` 调用全部保留。接收入口增加一项长度检查。

| 原厂导入版 | ROS 2 改造版 | 🟢 原样保留 | 🟠 修改 | 🔵 新增 | 🔴 删除 |
|---|---|---:|---:|---:|---:|
| `a25ef67` · 61 个文件 | 当前工作区 · 63 个文件 | 58 | 3 个文件共 4 行 | 2 个文件共 301 行 | 0 |

[目录对照](#tree) · [4 行代码差异](#lines) · [新适配器](#port) · [10 处写入与样例](#calls) · [验证与复核](#check)

<a id="tree"></a>

## 1. 原厂与改造版的目录对照

**左侧为原厂导入版，右侧为改造版。** 颜色和文字标在每行末尾。目录标记概括其下文件，统计只计算文件。两版的 ROS 包、目录层级和可执行程序名称相同。

```text
a25ef67  /  61 files                    c8aef9f  /  63 files
src/                                    src/
├── depend/                             ├── depend/                             🟢 保留
│   ├── ackermann_msgs-ros2/            │   ├── ackermann_msgs-ros2/            🟢 保留
│   └── serial_ros2/                    │   └── serial_ros2/                    🟢 保留
├── stepper_arm/                        ├── stepper_arm/                        🟢 保留
├── wheeltec_robot_msg/                 ├── wheeltec_robot_msg/                 🟢 保留
└── turn_on_wheeltec_robot/             └── turn_on_wheeltec_robot/             🟠 有改动
    ├── CMakeLists.txt                      ├── CMakeLists.txt                  🟠 修改
    ├── package.xml                         ├── package.xml                     🟢 保留
    ├── config/                             ├── config/                         🟢 保留
    ├── launch/                             ├── launch/                         🟢 保留
    ├── msg/                                ├── msg/                            🟢 保留
    ├── wheeltec_udev.sh                    ├── wheeltec_udev.sh                🟢 保留
    ├── include/                            ├── include/
    │   └── turn_on_wheeltec_robot/         │   └── turn_on_wheeltec_robot/
    │       ├── Quaternion_Solution.h       │       ├── Quaternion_Solution.h   🟢 保留
    │       └── wheeltec_robot.h            │       ├── wheeltec_robot.h        🟠 修改
    │                                       │       └── ros_frame_port.hpp      🔵 新增
    └── src/                                └── src/
        ├── ImuProcessor.cpp                    ├── ImuProcessor.cpp            🟢 保留
        ├── Quaternion_Solution.cpp             ├── Quaternion_Solution.cpp     🟢 保留
        └── wheeltec_robot.cpp                  ├── wheeltec_robot.cpp          🟠 修改
                                                └── ros_frame_port.cpp          🔵 新增
```

### 这 5 个包从哪里来

Windows 源码根目录为 `C:\tangyapeng\wsl_workspace\_car_wsl_development\orin_ws\src`。以下路径相对该目录。目录树以 `c8aef9f` 为准。当前版本只调整了新增适配器的 2 个默认话题字符串，文件数量和行号不变。源码链接指向所在工作区。

| 包所在目录 | 包名 | 原厂 → 改造版 | 变化范围 |
|---|---|---:|---|
| [depend/ackermann_msgs-ros2/](../orin_ws/src/depend/ackermann_msgs-ros2/) | `ackermann_msgs` | 8 → 8 | 🟢 消息和构建文件保留 |
| [depend/serial_ros2/](../orin_ws/src/depend/serial_ros2/) | `serial` | 13 → 13 | 🟢 保留原厂超时和异常类型 |
| [stepper_arm/](../orin_ws/src/stepper_arm/) | `stepper_arm` | 11 → 11 | 🟢 机械臂应用保留 |
| [wheeltec_robot_msg/](../orin_ws/src/wheeltec_robot_msg/) | `wheeltec_robot_msg` | 4 → 4 | 🟢 消息定义保留 |
| [turn_on_wheeltec_robot/](../orin_ws/src/turn_on_wheeltec_robot/) | `turn_on_wheeltec_robot` | 25 → 27 | 🟢 22 个保留 · 🟠 3 个修改 · 🔵 2 个新增 |

厂家整车包 `Orin_wheleltec_ros2_src_20261210.zip` 的 `src/` 下有 45 个一级目录。最初从中选取底盘驱动、原车消息及两个依赖，共 50 个文件。另从 `Orin_wheeltec_stepper_arm_src_20261210.zip` 选取机械臂的 11 个文件。两份原包均位于 `references/archives/`。可按[来源说明](references.md)和[文件清单](../references/manifest.json)核对原包成员及 SHA-256。

整车包中未导入的导航、SLAM、雷达等目录不计作删除。独立的 [模拟主控板](../controller_ws/recipes-ros-controller/src/controller_gateway/) 也不计入本表。

<details>
<summary>展开完整清单 · 63 个文件逐项标色</summary>

```text
src/
├── depend/
│   ├── ackermann_msgs-ros2/
│   │   ├── msg/
│   │   │   ├── AckermannDrive.msg                        🟢 保留
│   │   │   └── AckermannDriveStamped.msg                 🟢 保留
│   │   ├── .gitignore                                    🟢 保留
│   │   ├── CHANGELOG.rst                                 🟢 保留
│   │   ├── CMakeLists.txt                                🟢 保留
│   │   ├── mainpage.dox                                  🟢 保留
│   │   ├── package.xml                                   🟢 保留
│   │   └── README.rst                                    🟢 保留
│   └── serial_ros2/
│       ├── include/
│       │   └── serial/
│       │       ├── impl/
│       │       │   ├── unix.h                            🟢 保留
│       │       │   └── win.h                             🟢 保留
│       │       ├── serial.h                              🟢 保留
│       │       └── v8stdint.h                            🟢 保留
│       ├── src/
│       │   ├── impl/
│       │   │   ├── list_ports/
│       │   │   │   ├── list_ports_linux.cc               🟢 保留
│       │   │   │   ├── list_ports_osx.cc                 🟢 保留
│       │   │   │   └── list_ports_win.cc                 🟢 保留
│       │   │   ├── unix.cc                               🟢 保留
│       │   │   └── win.cc                                🟢 保留
│       │   └── serial.cc                                 🟢 保留
│       ├── CMakeLists.txt                                🟢 保留
│       ├── package.xml                                   🟢 保留
│       └── README.md                                     🟢 保留
├── stepper_arm/
│   ├── config/
│   │   └── auto_pick_colorBlock.yaml                     🟢 保留
│   ├── launch/
│   │   ├── arm_2_auto_pick_colorBlock.launch.py          🟢 保留
│   │   └── usb_cam.launch.py                             🟢 保留
│   ├── msg/
│   │   └── Position.msg                                  🟢 保留
│   ├── scripts/
│   │   └── Arm_P_I_Solution.py                           🟢 保留
│   ├── src/
│   │   ├── arm_2_keyboard_control.cpp                    🟢 保留
│   │   ├── auto_pick_colorBlock.cpp                      🟢 保留
│   │   ├── car_avoidance.cpp                             🟢 保留
│   │   └── stepper_motor_arm.cpp                         🟢 保留
│   ├── CMakeLists.txt                                    🟢 保留
│   └── package.xml                                       🟢 保留
├── turn_on_wheeltec_robot/
│   ├── config/
│   │   ├── camera_info.yaml                              🟢 保留
│   │   ├── ekf.yaml                                      🟢 保留
│   │   ├── ekf_carto.yaml                                🟢 保留
│   │   ├── ekf_nav.yaml                                  🟢 保留
│   │   ├── imu.yaml                                      🟢 保留
│   │   ├── robot_model.yaml                              🟢 保留
│   │   ├── wheeltec_param.yaml                           🟢 保留
│   │   └── wheeltec_param_back.yaml                      🟢 保留
│   ├── include/
│   │   └── turn_on_wheeltec_robot/
│   │       ├── Quaternion_Solution.h                     🟢 保留
│   │       ├── ros_frame_port.hpp                        🔵 新增
│   │       └── wheeltec_robot.h                          🟠 修改
│   ├── launch/
│   │   ├── base_serial.launch.py                         🟢 保留
│   │   ├── imu_processor.launch.py                       🟢 保留
│   │   ├── robot_mode_description.launch.py              🟢 保留
│   │   ├── turn_on_wheeltec_robot.launch.py              🟢 保留
│   │   ├── wheeltec_camera.launch.py                     🟢 保留
│   │   ├── wheeltec_ekf.launch.py                        🟢 保留
│   │   ├── wheeltec_lidar.launch.py                      🟢 保留
│   │   └── wheeltec_sensors.launch.py                    🟢 保留
│   ├── msg/
│   │   └── Position.msg                                  🟢 保留
│   ├── src/
│   │   ├── ImuProcessor.cpp                              🟢 保留
│   │   ├── Quaternion_Solution.cpp                       🟢 保留
│   │   ├── ros_frame_port.cpp                            🔵 新增
│   │   └── wheeltec_robot.cpp                            🟠 修改
│   ├── CMakeLists.txt                                    🟠 修改
│   ├── package.xml                                       🟢 保留
│   └── wheeltec_udev.sh                                  🟢 保留
└── wheeltec_robot_msg/
    ├── msg/
    │   ├── Data.msg                                      🟢 保留
    │   └── Supersonic.msg                                🟢 保留
    ├── CMakeLists.txt                                    🟢 保留
    └── package.xml                                       🟢 保留
```

</details>

<a id="lines"></a>

## 2. 🟠 原有文件只替换 4 行

以下差异取自两个提交。`-` 表示原厂行，`+` 表示替换后的行。为便于阅读，省略相同的行首缩进和行尾注释。

### 2.1 替换通信类型，保留原有调用

[wheeltec_robot.h 第 21 行](../orin_ws/src/turn_on_wheeltec_robot/include/turn_on_wheeltec_robot/wheeltec_robot.h#L21) 引入适配器接口。

```diff
-#include <serial/serial.h>
+#include "turn_on_wheeltec_robot/ros_frame_port.hpp"
```

[第 203 行](../orin_ws/src/turn_on_wheeltec_robot/include/turn_on_wheeltec_robot/wheeltec_robot.h#L203) 保留成员名 `Stm32_Serial`，只替换它的类型。

```diff
-serial::Serial Stm32_Serial;
+r680a::RosFramePort Stm32_Serial;
```

编译器由此将原来的 `Stm32_Serial.open()`、`write()`、`read()` 和 `close()` 等调用绑定到 `r680a::RosFramePort`。适配器头文件仍包含 `<serial/serial.h>`，以复用 `serial::Timeout` 和 `serial::IOException`。这也解释了为什么 `serial_ros2/`、原异常处理和串口字样的日志仍然存在。

### 2.2 接收入口增加长度检查

[wheeltec_robot.cpp 第 513 行](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L513) 是整个业务源文件的唯一变化，位于 `Get_Sensor_Data()`。

```diff
-Stm32_Serial.read(Receive_Data_Pr,sizeof(Receive_Data_Pr));
+if (Stm32_Serial.read(Receive_Data_Pr,sizeof(Receive_Data_Pr)) != 1) return false;
```

| 读取结果 | 原厂处理 | 改造版处理 |
|---|---|---|
| 读到 1 字节，包括 `0x00` | 交给原判帧逻辑 | 🟢 同样交给原判帧逻辑 |
| 超时未读到字节 | 忽略返回长度，可能读取未填充的局部数组 | 🟠 本次返回 `false`，保留已有半帧和计数，等待后续数据 |

判断的是**读到的字节数**。原 2 秒超时配置保留。`false` 只结束这一次传感器读取，[外层控制循环](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L716)仍执行原来的 `spin_some`。后续校验、解析、里程计和 IMU 发布代码都没有改动。

### 2.3 把适配器编入原可执行程序

[CMakeLists.txt 第 61 行](../orin_ws/src/turn_on_wheeltec_robot/CMakeLists.txt#L61) 只增加一个编译单元。

```diff
-add_executable(wheeltec_robot_node src/wheeltec_robot.cpp src/Quaternion_Solution.cpp)
+add_executable(wheeltec_robot_node src/wheeltec_robot.cpp src/Quaternion_Solution.cpp src/ros_frame_port.cpp)
```

`wheeltec_robot_node` 仍是原入口。`package.xml`、8 个配置文件和 8 个启动文件均保留。适配器在该进程内创建专用节点 `/r680a_frame_port`，无需单独启动转发程序。原有 `base_serial.launch.py` 的文件名也保留。

<a id="port"></a>

## 3. 🔵 两个新增文件如何接管收发

| 文件 | 行数 | 首先查看的位置 |
|---|---:|---|
| [ros_frame_port.hpp](../orin_ws/src/turn_on_wheeltec_robot/include/turn_on_wheeltec_robot/ros_frame_port.hpp#L15) | 29 | 第 15–23 行声明驱动实际使用的 9 个兼容接口 |
| [ros_frame_port.cpp](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L61) | 272 | 第 61 行建立通道，第 123 行逐字节读取，第 220、236、255 行分别写、读、关闭 |

🟠 本轮命名迁移只更新 [ros_frame_port.cpp 第 63–64 行](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L63) 的两个默认话题字符串。原厂文件与 10 处写入均未新增差异。控制器的 `in` 对应 Orin 下行，`out` 对应 Orin 上行。

### 同一业务入口，两种传输路径

```text
下行   /cmd_vel → Cmd_Vel_Callback → 组帧与 BCC → write() 第 130 行
        ├─ 原厂   serial::Serial      → UART
        └─ 改造   RosFramePort        → /controller/in/command_frame → 主控板

上行   原厂       UART                            → serial::Serial     ┐
       改造       /controller/out/feedback_frame  → RosFramePort 缓存  ┘
                    ↓ 每次交付 1 字节
       read() 第 513 行 → 原判帧与校验 → 里程计、IMU、电压等业务发布
```

两个话题均使用 `std_msgs/msg/UInt8MultiArray` 的 `data` 字段。QoS 为 `Reliable`、`Volatile`、`KeepAll`。如需改名，在两端设置相同的 `R680A_FRAME_TX`、`R680A_FRAME_RX`，两者须为不同的绝对话题名。

| 原驱动行号 | 原调用 | 新实现行号 | 改造后的行为 |
|---|---|---|---|
| 836–837 | `setPort`、`setBaudrate` | [167–168](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L167) | 保存参数用于诊断，无物理端口配置 |
| 838–839 | `setTimeout` | [169–172](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L169) | 复制原单次读取超时值 2000 ms |
| 840 | `open` | [174–188](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L174) → [61–100](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L61) | 创建独立 ROS 上下文、节点、发布者、订阅者和等待集合 |
| 841 | `flushInput` | [195–218](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L195) | 清理缓存和启动积压，取空即停，上限为 256 条或 10 ms |
| 196、847 | `isOpen` | [190–193](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L190) | 只检查本地通道是否存在，主控在线状态还需核对端点 |
| 见第 4 节 | `write` | [220–234](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L220) | 在原调用内复制全部字节并发布一次，失败沿用原异常分支 |
| 513 | `read` | [236–253](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L236) → [123–153](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L123) | 从当前消息逐字节取出，耗尽后再取下一条，订阅回调不解析业务 |
| 914 | `close` | [255–271](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L255) | 有匹配订阅者时最多等待 4 秒取得 DDS 确认，然后释放通道 |

[发送路径第 226–228 行](../orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp#L226)保留原始长度 `n`。适配器没有发送定时器，不合并、补发或去重。

```cpp
Frame sample;
sample.data.assign(data, data + n);
impl_->channel->tx->publish(sample);
```

主控板默认每 20 ms 生成一帧 24 字节的模拟底盘反馈。这个周期只影响上行。DDS 确认仅说明传输层的确认情况，机械臂收帧由模拟主控板记录日志，不能据此判定动作完成。

<a id="calls"></a>

## 4. 🟢 10 处原始写入保持不变

下表链接到 `wheeltec_robot.cpp`。所有位置都保留 `Stm32_Serial.write(Send_Data.tx,sizeof (Send_Data.tx));`，当前数组长度为 11 字节。10 处是源码位置，运行时发送次数由业务事件决定。

| 触发场景 | 函数 | 原厂与改造版行号 | 状态 |
|---|---|---|---|
| RGB 灯光 | `Set_LightRgb_Callback` | [83](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L83) | 🟢 保留 |
| 底盘速度 | `Cmd_Vel_Callback` | [130](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L130) | 🟢 保留 |
| 机械臂 | `arm_cmd_Callback` | [179](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L179) | 🟢 保留 |
| 升降柱 | `Lift_Column_Height_Callback` | [216](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L216) | 🟢 保留 |
| 回充控制 | `Recharge_Flag_Callback` | [426](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L426)、[446](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L446) | 🟢 保留 |
| 安全控制 | `Security_Callback` | [474](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L474)、[492](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L492) | 🟢 保留 |
| 析构时先停车、再收臂 | `~turn_on_robot` | [880](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L880)、[907](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L907) | 🟢 保留 |

### 离线样例 · 为什么机械臂要保留第 11 字节

下面按原厂组帧逻辑推导期望值，供离线对照。A 和 B 从两个全新实例开始，B1 至 B3 连续执行。每一行中，原厂 `write` 的实参字节与改造版话题 `data` 应完全一致。

| 步骤 | 业务输入 | 两版共同的预期结果（十六进制） |
|---|---|---|
| A | 首先输入机械臂 `[0.5, 0, 0, 0]` | `AA 01 F4 00 00 00 00 00 5F BB 00` |
| B1 | 仅 X 速度为 0.25 m/s | `7B 00 00 00 FA 00 00 00 00 81 7D` |
| B2 | 随后输入机械臂 `[0.5, 0, 0, 0]` | `AA 01 F4 00 00 00 00 00 5F BB 7D` |
| B3 | 原样重复 B2 | 原回调过滤重复指令，写入 0 次、发布 0 条 |

[机械臂组帧](../orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp#L174)只更新到下标 9，却仍写出整个 11 字节数组。下标 10 在 A 中保留初始的 `00`，在 B2 中沿用速度帧的 `7D`。截短为 10 字节或强制补零都会改变原始输出。B3 的过滤发生在原业务回调，适配器只处理已经触发的写入。

<a id="check"></a>

## 5. 验证结果与复核方法

| 范围 | 证据 | 能得出的结论 |
|---|---|---|
| 源码差异 | 两份原厂 ZIP 的 61 个导入文件、`a25ef67` 与 `c8aef9f` | 只涉及上述 5 个文件。Git 显示 `+305 / −4`，其中 301 行来自新增文件，另 4 行是替换 |
| WSL 历史实测 | [WSL 验收记录](verification.md) | 原驱动虚拟串口 19 次写入、ROS 2 下行 19 条、模拟主控板 19 条记录，共 209 字节。该组输入的字节、长度与顺序一致 |
| 两块目标板 | [双板验收要求](verification.md#构建与双板验收) | 原生构建、网络发现和跨板收发待验证。模拟主控板未接 CM7 或 IPC-SHM |

在 Windows PowerShell 中使用 Git for Windows 运行下面的只读检查。前两条 Git 命令复现本文固定版本的差异，第三条比较迁移前后提交的目录内容，第四条检查当前工作区。最后两条检查当前工作区边界和原厂归档。

```powershell
Set-Location -LiteralPath 'C:\tangyapeng\wsl_workspace\_car_wsl_development'
git diff --stat a25ef67 c8aef9f -- src/
git diff --diff-filter=M -U0 a25ef67 c8aef9f -- src/
git diff --stat c8aef9f:src HEAD:orin_ws/src
git status --short -- orin_ws/src/
python tools/check_orin.py
python tools/check.py --archives
```

**部署影响**　切换默认话题需重新构建并加载双端安装。排查运行版本时，先用 `ros2 pkg prefix turn_on_wheeltec_robot` 核对安装目录，再看启动日志中的 `ROS 2 frame port TX=... RX=... (no UART)`，并确认两个话题的端点。原串口日志字样可能仍会出现。

[使用与部署手册](USER_GUIDE.md) · [Orin 详细设计](ORIN_DESIGN.md) · [通信改造需求](REQUIREMENTS.md) · [文档索引](INDEX.md)
