# 厂家资料与工程来源

2026-12-28 · R680A · Jetson Orin NX · ROS 2 Humble

## 本次导入来源

```text
C:\Users\tangyp\Documents\Codex\2026-12-28\new-chat-3\work
```

该目录是 12 月 28 日保留的交付资料副本。两份 Orin 原包来自下列厂家目录。

```text
Y:\02_Reference\Robot\Wheeltec\1.WHEELTEC ROS机器人通用资料\7.ROS源码\ROS2源码\Humble源码
```

| 原始文件 | 抽取内容 |
|---|---|
| `Orin_wheleltec_ros2_src_20261210.zip` | 整车驱动、消息、串口与 Ackermann 依赖、Humble 常用指令 |
| `Orin_wheeltec_stepper_arm_src_20261210.zip` | `stepper_arm` 和归档根目录下的 `src/README.md` |

保留原文件名拼写。原 ZIP 位于 `references/archives/`，本地保存，Git 仅跟踪摘取文件与校验值。
[清单](../references/manifest.json) 记录 ZIP、PDF、每个导入文件的来源与 SHA-256。
直接核对压缩包时使用 `bash init.sh archives`。手工复制的 `_car/src` 和旧 SDK 不参与导入。

## 源码映射

当前工作区用 `orin_ws/` 容纳两份原包选取的 `src/`，厂家 ZIP 和校验清单仍使用历史路径。包内路径按原 ZIP 目录保留，去除嵌套 Git 元数据、Python 缓存和构建产物。

| 项目目录 | 用途 |
|---|---|
| `orin_ws/src/turn_on_wheeltec_robot/` | 底盘控制、命令写入、状态读取、原始调度 |
| `orin_ws/src/wheeltec_robot_msg/` | 厂家消息类型 |
| `orin_ws/src/depend/serial_ros2/` | 原始串口的基线实现，ROS 包名为 `serial` |
| `orin_ws/src/depend/ackermann_msgs-ros2/` | 厂家声明的 `ackermann_msgs` 依赖 |
| `orin_ws/src/stepper_arm/` | 机械臂应用，核对键盘和自动抓取的上层话题 |

Nav2 标准消息等系统依赖通过 Humble 的 rosdep 解析。整车其他模块可从原 ZIP 查阅。
原始收发行为以这两份厂家 ZIP 中的源码为准。历史实验中的帧封装和新增消息不作为协议依据。

## 技术资料

两份手册来自 `Y:\02_Reference\Robot\Wheeltec\3.WHEELTEC R680A 机械臂机器人附送资料（V2.0）\R680A大车机械臂`。

| 本地副本 | 可核对内容 |
|---|---|
| [R680A 运动底盘与机械臂开发手册](../references/vendor/R680A运动底盘与机械臂开发手册_20260806.pdf) | 原目录 `3.开发手册`。第 6 页硬件，第 14 页控制节点，第 16–20 页反馈，第 20–21 页底盘指令，第 22 页机械臂 10 字节有效帧 |
| [随车机械臂 ROS 使用手册](../references/vendor/R550A_PLUS机械臂ROS功能使用手册.pdf) | 原目录 `2.STM32底层开发与ROS功能教程`。文件名沿用 R550A_PLUS，第 3 页键盘控制、第 5 页自动抓取 |
| [厂家 Humble 指令](../references/vendor/humble-commands.txt) | 主包内 `src/ROS2-V6.0(humble)常用指令.txt` 第 236–254 行 |
| [机械臂包说明](../references/vendor/stepper-arm-README.md) | 机械臂包内 `src/README.md` 第 25、35–46、57–68 行 |

手册定义协议语义。需要复现串口实际传输时，核对同版本调用点传入的缓冲区和长度。
