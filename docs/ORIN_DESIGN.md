# R680A 详细设计 · Orin NX 通信适配

**交付状态**　2026-12-29 已完成适配器、编译安装和 WSL 本地闭环。两块板尚未实测。驱动继续保留串口日志原文，可通过 `ROS 2 frame port TX=... (no UART)` 和包前缀识别新版本。

**实现索引**　`orin_ws/src/turn_on_wheeltec_robot/src/ros_frame_port.cpp` 第 61 行建立通道，第 123 行按字节消费，第 167–174 行接收配置并打开，第 190、195 行查询及清空，第 220、236、255 行分别实现写、读和关闭。完整源码部署步骤见 `docs/USER_GUIDE.md`。

**改在哪里**　只给原成员 `Stm32_Serial` 换一个兼容实现。所有写入仍由原来的十个位置触发。读到一个字节就交给原解析器，没读到就跳过这一轮解析。主控板收到的字节、次数和顺序不得改变。

## 1. 从厂家工程定位

工作区为 `C:\tangyapeng\wsl_workspace\_car_wsl_development`。以下行号固定到厂家导入提交 `a25ef67`，来自 20261210 的两个 Orin Humble 压缩包。开发入口是根目录 `orin_ws/src/turn_on_wheeltec_robot/`，下表路径相对于该包。

| 文件 | 核对位置 |
|---|---|
| `include/turn_on_wheeltec_robot/wheeltec_robot.h` | 第 21、203 行声明串口依赖和成员。第 63–76、147 行给出帧结构常量及 11 字节发送数组 |
| `src/wheeltec_robot.cpp` | 第 9–15 行主函数，第 19–27 行异或校验，第 507–655 行接收，第 661–721 行控制循环，第 729–851 行构造，第 857–915 行析构 |
| `CMakeLists.txt` | 第 61–62 行创建并设置 `wheeltec_robot_node` 依赖。第 64–78 行为其他目标和安装 |
| `../depend/serial_ros2/include/serial/serial.h` | `Timeout` 第 112–120 行，`IOException` 第 712 行，接口声明见第 3 节 |

《R680A 运动底盘与机械臂开发手册》20260806 版第 14 页讲控制节点，第 16–20 页讲上行，第 20–21 页讲底盘下行，第 22 页讲机械臂。协议有效长度与实际写入长度有差别时，传输层以实际调用为准。资料位置见 `docs/references.md`。

## 2. 允许修改的全部位置

下表是实施时唯一允许的原文件差异。只替换表中的字面片段，保留该行其他内容、缩进、注释和换行。所有业务文件以厂家版本为准，不能通过格式化或迁移逻辑扩大范围。

| 原位置 | 原片段 | 替换为 |
|---|---|---|
| `wheeltec_robot.h:21` | `#include <serial/serial.h>` | `#include "turn_on_wheeltec_robot/ros_frame_port.hpp"` |
| `wheeltec_robot.h:203` | `serial::Serial Stm32_Serial;` | `r680a::RosFramePort Stm32_Serial;` |
| `wheeltec_robot.cpp:513` | `Stm32_Serial.read(Receive_Data_Pr,sizeof(Receive_Data_Pr));` | `if (Stm32_Serial.read(Receive_Data_Pr,sizeof(Receive_Data_Pr)) != 1) return false;` |
| `CMakeLists.txt:61` | `add_executable(wheeltec_robot_node src/wheeltec_robot.cpp src/Quaternion_Solution.cpp)` | `add_executable(wheeltec_robot_node src/wheeltec_robot.cpp src/Quaternion_Solution.cpp src/ros_frame_port.cpp)` |

**第 513 行的原因**　第 510 行的局部数组没有初值。原代码忽略读取长度，超时后仍会在第 515 行取值。新条件只判断是否取得一个真实字节。返回 `false` 结束的是 `Get_Sensor_Data()`，外层 `Control()` 仍会执行第 702–716 行，包括原有业务回调。保留原解析状态，断流时不填零、不清计数、不阻塞到永远。正常收帧路径保持原样。

**仅新增两个文件**　`include/turn_on_wheeltec_robot/ros_frame_port.hpp` 固定以下声明，UTF-8、LF，文件末尾有换行。`src/ros_frame_port.cpp` 以 `#include "turn_on_wheeltec_robot/ros_frame_port.hpp"` 引入它，定义 `Impl` 和全部方法。只允许通道、缓冲、资源管理和相关诊断。禁止引用原业务类、重定义业务符号、解释帧或发布业务话题。保留原 `serial` 编译依赖兼容超时和异常类型，不创建 `serial::Serial` 实例、不访问设备。

```cpp
#pragma once
#include <serial/serial.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace r680a {
class RosFramePort final {
public:
  RosFramePort();
  ~RosFramePort() noexcept;
  RosFramePort(const RosFramePort &) = delete;
  RosFramePort & operator=(const RosFramePort &) = delete;
  void setPort(const std::string & port);
  void setBaudrate(std::uint32_t baudrate);
  void setTimeout(serial::Timeout & timeout);
  void open();
  void flushInput();
  bool isOpen() const noexcept;
  std::size_t write(const std::uint8_t * data, std::size_t n);
  std::size_t read(std::uint8_t * data, std::size_t n);
  void close() noexcept;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}  // namespace r680a
```

## 3. 接口替换对照

位置均为 `wheeltec_robot.cpp` 原行号。除了第 513 行，**调用、实参、顺序、捕获分支都不改**。编译时由成员类型选择新实现。

| 调用点 | 串口声明行 | 新实现的职责 |
|---|---|---|
| 836 `setPort(usart_port_name)` | 413 | 保存兼容配置供诊断。即使参数为 `/dev/wheeltec_controller` 也不打开设备 |
| 837 `setBaudrate(serial_baud_rate)` | 498 | 接受原参数，原默认值 115200。不据此限速、分帧或设置 ROS 定时器 |
| 838–839 `simpleTimeout(2000)`、`setTimeout(_time)` | 112、461 | 复制超时值。一次单字节读取的等待上限为 2000 ms，不持有局部对象的引用 |
| 840 `open()` | 205 | 创建独立通信上下文、节点、发布端、订阅端和等待集合。初始化完成后置为打开 |
| 841 `flushInput()` | 595 | 清空本地未读字节，非阻塞取走初始化时已排队的积压。取空即停，建议最多 256 次或 10 ms，先到上限即停并记警告，不持续丢弃后续数据 |
| 847、196 `isOpen()` | 212 | 返回本地通信对象是否就绪。对端发现另行观察，不改变升降发送条件 |
| 10 处 `write(buf,n)` | 372 | 在调用内复制全部 n 字节，调用一次 `publish`，成功返回 n。失败交原异常分支，无重发 |
| 513 `read(buf,1)` | 265 | 成功只写目标数组的一个字节并返回 1。超时或退出时返回 0，目标数组保持原样 |
| 914 `close()` | 216 | 完成尾帧发送后的有界等待，再释放资源。可重复关闭，析构兜底不再发送 |

### 10 处写入必须逐处保留

每处原文均为 `Stm32_Serial.write(Send_Data.tx,sizeof (Send_Data.tx));`。原业务订阅创建于第 813–829 行。以下按事件计数，禁止用反馈频率推导下行数量。

| 行号 | 原业务入口 | 必须保留的触发与顺序 |
|---|---|---|
| 83 | `Set_LightRgb_Callback` / `set_rgb_color` | 数组长度为 4 才写 1 次 |
| 130 | `Cmd_Vel_Callback` / `/cmd_vel` | 每次回调写 1 次，含重复和零速度 |
| 179 | `arm_cmd_Callback` / `arm_cmd` | 第 150–160 行任一关节与上次接受值的差的绝对值大于 0.01 或夹爪变化才写 |
| 216 | `Lift_Column_Height_Callback` / `lift_column_height` | 第 196 行本地通道已打开才写 |
| 426 | `Recharge_Flag_Callback` / `robot_recharge_flag` | 先写启动或取消设置 |
| 446 | 同一回充回调 | 仅取消时追加零速帧 |
| 474 | `Security_Callback` / `chassis_security` | 先写安全设置，开和关均发送 |
| 492 | 同一安全回调 | 再写状态帧，保持两次独立调用 |
| 880 | `~turn_on_robot` | 正常退出先写停车 |
| 907 | 同一析构函数 | 再写收臂，之后第 914 行关闭 |

第 759 行清零发送缓冲区。机械臂第 174、903 行只写到下标 9，安全设置第 471 行的尾字节赋值位于注释中。三处的下标 10 可能沿用 `00` 或 `7D`。不得截为 10 字节、修复尾字节或重算 BCC。连续写入时，每条消息独立拥有自己的数据，禁止异步引用随后会改写的 `Send_Data.tx`。

## 4. 两端共用的 ROS 2 约定

下表是本项目的设计默认值，厂家串口协议没有规定 ROS 话题名、消息类型、QoS 和模拟频率。

| 话题 | 唯一发布端 → 订阅端 | 一条消息承载什么 |
|---|---|---|
| `/controller/in/command_frame` | Orin `/r680a_frame_port` → 主控板 `/controller_gateway` | 一次原 `write` 的全部字节，现有调用均为 11 字节 |
| `/controller/out/feedback_frame` | 主控板 `/controller_gateway` → Orin `/r680a_frame_port` | 正常模拟每条 1 帧。流式测试允许分段或连帧 |

- 两端均用 `std_msgs/msg/UInt8MultiArray`，只用 `data`，`layout.dim` 为空、`data_offset=0`。不加序号、长度、时间戳、确认位或第三个板间话题。Humble 本机的 `share/std_msgs/msg/UInt8MultiArray.msg` 标注此示例类型已弃用。本版为复用现有依赖和透明传字节选用它，两端须同时确认类型可用。
- 两端请求相同的 `rclcpp::QoS(rclcpp::KeepAll()).reliable().durability_volatile()`。每个方向只允许一个数据源。发现前的消息不回放，不在应用层重发。DDS 资源和阻塞时间受中间件限制，持续积压时必须记录故障，不能宣称绝对无丢包。
- 默认无需配置。若需换名，启动前在两端使用相同的环境变量 `R680A_FRAME_TX`、`R680A_FRAME_RX`，值须为两个不同的合法绝对话题名。测试先确认匹配，再给业务输入。模拟上行默认 50 Hz，下行没有发送定时器。

## 5. `RosFramePort::Impl` 的开发顺序

### 5.1 建立通道

1. 原 `main` 已在第 11 行执行 `rclcpp::init`。保留 `/wheeltec_robot`、原执行方式和参数。新成员构造时只分配本地状态，等第 840 行再建立 ROS 资源。
2. 在同一进程内创建专用 `rclcpp::Context`。使用 `rclcpp::InitOptions`，设置 `shutdown_on_signal = false`，调用 `ctx->init(0, nullptr, opts)`。`NodeOptions` 绑定此上下文并设 `use_global_arguments(false)` 和 `use_intra_process_comms(false)`。新节点不接管原节点的重命名或执行器。使用相同测试域和中间件。
3. 新节点建立 TX 发布端、RX 订阅端。用 `rclcpp::WaitSet({}, {}, {}, {}, {}, {}, ctx)` 绑定同一上下文，加订阅和 `rclcpp::GuardCondition(ctx)`。订阅使用 `rclcpp::SubscriptionWaitSetMask`，仅保留 `include_subscription`，其余两项设为 `false`，避免未消费的 QoS 事件反复唤醒。订阅只由 `take` 消费，不把该节点加入业务执行器。创建订阅所需的回调不能承担数据处理。保留订阅、发布端与唤醒对象的强引用。
4. 在原默认上下文注册 `add_on_shutdown_callback`，保存回调句柄。回调通过弱引用置停止读取标志并触发唤醒，捕获所有异常，不销毁通信对象。注册后复查原上下文的状态以覆盖退出竞争。
5. 初始化失败要回收部分资源，向第 843 行转换为 `serial::IOException`，`isOpen()` 为假。若原循环继续运行，关闭状态的读取也须可中断且有等待上限，避免空转。启动日志记录通道名和实际错误，原串口日志文案不改。

### 5.2 一次调用内发布

`业务回调或析构 → 原组帧和 BCC → write → 复制 [buf, buf+n) → publish → 返回 n`。

不等待下一个反馈周期，不与下一次写入共用可变缓冲区。关闭、参数错误或发布异常要记录诊断，再用 `serial::IOException(__FILE__, __LINE__, 原因)` 交给第 85、132、182、218、882、909 行或第 428、448、476、494 行现有捕获分支。发布返回只证明本地提交。可靠传输不提供原串口写超时等价保证，也不证明主控板执行过动作。

### 5.3 保持原读取顺序

`DDS 订阅队列 → take 一条 → 局部字节数组与游标 → read 每次 1 字节 → 原判帧 → 原解析与发布`。

- 当前仅有 `read(buf,1)`，不承诺实现完整串口库。每次进入时用 `steady_clock` 计算一次截止时间。缓存还有数据时立即交付一个字节并推进游标。耗尽后才尝试取下一条消息。
- 无缓存时先非阻塞 `take(message, info)`，为空则用剩余时间 `wait`。每次等待先确认剩余时间为正，避免负值导致无限等待。就绪后再取，空消息和虚假唤醒不延长截止时间。等待结果对象应在下一次等待前释放。
- 返回 0 只表示本次没有交付字节。超时保留半帧及所有解析状态。正常收到的 `00` 是有效数据，必须返回 1。订阅异常要记录并限制重复失败频率，不向原循环抛出未经处理的异常。
- 原第 716 行 `spin_some` 在读取之后，若等它调度同一订阅才能唤醒读取，会造成相互等待。专用等待集合使接收不依赖该回调。仍保留原 2 秒上限，断流时业务输入可能等到本次读取结束才会处理。长时间断流恢复后，原积分时间差可能变大，记录该现象，不在适配层修改积分。

| 原位置 | 不得搬进通信层的处理 |
|---|---|
| 515–543 | 三路缓冲、计数和前一字节同步。底盘帧头前需 `7F` 或 `7D`，回充前需 `FC` 或 `7D`，测距前需 `7D`。首帧可能只用于同步，不补尾字节 |
| 546–569、572–599、602–652 | 8 字节回充、19 字节测距、24 字节底盘判尾与 BCC、解码、标志赋值 |
| 661–697、302–307 | 原采样时刻、比例系数、积分、姿态解算、`odom` 和 `imu/data_raw`。`PowerVoltage` 每 12 个被接受的底盘帧发布一次 |
| 702–716 | 原充电、测距条件发布与业务回调处理。禁止另启业务执行线程 |

### 5.4 正常退出

原上下文停止 → 唤醒未完成的读 → 原循环自然结束 → 第 880 行停车 → 第 907 行收臂 → 第 914 行关闭。

通信上下文在前两次写入期间仍须可用。`close()` 只对本通信发布端调用有界 `wait_for_all_acked`，上限 4 秒。WSL 跨进程测到确认有时约需 2.9 秒，2 秒可能误报超时。此处不影响读取的 2000 ms 上限。若中间件不支持、超时或无匹配端，要记录。移除退出回调，依次释放等待集合和通信实体，最后关闭专用上下文。禁止关闭整个进程的默认上下文。移除回调时不能持有其所需的锁。`close` 和析构均不可抛异常。退出是否成功以主控板实际收帧日志判定，强杀、断网和对端先退出均无法保证尾帧送达。

## 6. 构建与验收

**开发工作量**　按第 2 节新增声明和实现，沿用原 `CMakeLists.txt:62` 的 `rclcpp`、`std_msgs`、`serial` 等依赖及现有安装规则。本机 Humble 头文件使用 C++17 特性，保持原目标依赖和实际编译选项，禁止强制降为 C++14。`package.xml`、`ImuProcessor`、`Quaternion_Solution.cpp`、`stepper_arm`、串口库、原 launch 与参数文件全部冻结。不能通过其他包或启动脚本绕开限制。

**修改后立即检查**　在 Windows PowerShell 的仓库根目录运行以下命令。首条在未改造时应为 `vendor`，完整替换后应为 `ros-port`。提交前还要检查暂存区。`--baseline` 仅用于未改的厂家导入。

```powershell
python tools/check_orin.py
python tools/test_orin.py -v
git diff a25ef67:src HEAD:orin_ws/src
git status --short -- orin_ws/src/
# 完成同一变更的源码、文档与手册暂存后
python tools/check.py --staged
```

检查器把三份旧文件的四处替换在内存中还原，再核对全部 61 个原文件的 SHA-256、文件集合与新头文件。其余原文件必须逐字节相同。单独评审新增实现，核对只使用两个通道、无业务状态和帧改写。静态检查无法证明新实现按时正确收发。

**独立构建**　WSL 直接进入共享仓库的 `orin_ws/`，其中 `src/` 已含 5 个包。按[使用手册](USER_GUIDE.md)准备 `nav2_msgs` 等依赖。以下启动段仅限 WSL 隔离模拟，先核实改造版安装前缀且主控板模拟端在运行。原厂串口版禁止用于本次启动。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development/orin_ws
source /opt/ros/humble/setup.bash
dep="/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development/.wsl/deps/opt/ros/humble"
if [ -d "$dep" ]; then
  export CMAKE_PREFIX_PATH="$dep${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
fi
colcon build
source install/setup.bash
ros2 pkg prefix turn_on_wheeltec_robot
ros2 pkg executables turn_on_wheeltec_robot
```

```bash
# 仅限通过源码检查的模拟版本，独占测试域示例
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
ros2 run turn_on_wheeltec_robot wheeltec_robot_node
```

**验收顺序**　先查通道匹配，再对照 `docs/verification.md`。先在无真车的基线记录中取得每次真实写入，再按同输入核对下行次数、完整字节、先后和延迟。覆盖全部十处、相同速度三连发、机械臂阈值、两种旧尾字节、回充和安全双写。向上行回放整帧、拆分、连帧和错 BCC，特别验证单独的零字节、超过 2 秒的半帧停顿和恢复。正常退出时保持主控板运行到确认两帧。对端设计见 `docs/CONTROLLER_DESIGN.md`。

本地接口依据为 WSL Humble 的 `/opt/ros/humble/include/rclcpp/rclcpp/`，其中 `init_options.hpp:32`、`context.hpp:129,244,254`、`wait_set_template.hpp:78,130,275,655`、`subscription.hpp:282`、`publisher_base.hpp:235` 可逐项核对。WSL 语法检查、链接、闭环与两块板的原生部署要分别记录。
