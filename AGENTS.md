# R680A · WSL 本地通信闭环

本项目用于在 WSL Ubuntu 22.04、ROS 2 Humble 下验证 Orin NX 与模拟主控板之间的通信。
当前阶段和用户已确认的边界见 [progress.md](progress.md)。先读状态，再按任务查阅一份相关文档。

## 快速开始

在本仓库根目录执行。第一条只需 Python 3.10+，第三条需要已安装的 ROS 2 Humble 和 colcon。

```bash
python3 tools/check.py
bash init.sh baseline
bash init.sh build
```

## 工作区

- `src/turn_on_wheeltec_robot/` 是底盘驱动，优先定位 `src/wheeltec_robot.cpp`。
- `src/wheeltec_robot_msg/` 是原车消息定义。
- `src/depend/` 保存厂商随包提供的串口库与 Ackermann 消息。
- `src/stepper_arm/` 是原厂机械臂应用，可用来核对上层指令。
- `references/` 保存交付物、摘取说明和校验清单，colcon 跳过此目录。
- `tools/` 放可重复执行的检查。生成目录由 Git 忽略。

## 设计约束

1. 先查 [文档索引](docs/INDEX.md)，每次只读一份与任务相关的文档。大文件先查目录，再查行号。
2. 参考资料来自 `C:\Users\tangyp\Documents\Codex\2026-12-28\new-chat-3\work` 中的厂家交付副本。
   以 20261210 两个 Orin ZIP 为准。早期手工复制的 `_car/src` 不作为依据。
3. 当前交付范围是初始化与设计确认。用户确认设计后再实现 Orin 端和模拟主控板端。
4. 保持业务话题、消息类型、单位、打包、校验和解析流程。改动限定在原收发边界。
5. 每次原始写入的长度、每个字节和先后次序都属于兼容性要求。发现异常先记录并复现。
6. 原接收逻辑逐字节取数。模拟反馈沿原路径进入里程计、IMU 和电压发布逻辑。
7. 主控板在 IPC-SHM 边界只打印所有数据。禁止拉取或链接 IPC-SHM，禁止访问共享内存或连接 CM7。
8. 本地测试仅使用模拟端。运行前确认测试域和设备隔离，避免启动原厂真车驱动。
9. 修改前后运行检查，区分静态检查、编译、双节点实测和实车验证。证据不足时保留待验证状态。
10. 修改功能时一起更新测试与进度。基线清单只随明确的厂家版本更新而更新。

## 查阅路径

| 任务 | 入口 |
|---|---|
| 接手或交接 | [当前进度](progress.md) |
| 查找厂家资料、包来源与行号 | [资料来源](docs/references.md) |
| 确认收发边界与反馈方案 | [通信设计](docs/architecture.md) |
| 检查、编译或验收 | [验证说明](docs/verification.md) |
| 判断某项功能是否完成 | [功能状态](features.json) |

## 变更记录

- 在项目根目录执行命令，提交前检查 Git 差异和新增文件。
- `references/vendor/`、`references/archives/` 和原始资料目录作为只读输入。
- 初次导入的源码可用 Git 找回。改造后用常规检查和差异比对，避免为了通过检查重写基准。
- 记录执行平台、通过的用例和剩余问题。每项工作保留便于独立回退的本地提交。
- 脚本使用 LF。原厂源码文件保留原有字节，由 Git 属性限制自动换行转换。
