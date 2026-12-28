# 本地检查与验收

## 目前可执行的检查

进入工作区后选择一条命令。基础检查只依赖 Python 3.10+ 标准库。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
bash init.sh
bash init.sh baseline
bash init.sh archives
```

- 默认检查文档索引、包名、依赖边界、资料指纹和功能状态。允许后续正常修改工作源码。
- `baseline` 追加核对首批导入源码的文件集合和全部字节，适合首次接手时确认基线。
- `archives` 追加核对两个本地原包及所选成员。只从 Git 获取项目时，可由资料来源目录补入两份原包。
- Windows 直接运行 `python tools/check.py --baseline --archives` 也能完成离线验收。

## WSL 构建

在装有 ROS 2 Humble 的 Ubuntu 22.04 环境使用一个新终端。建议把构建输出放在 Linux 文件系统。
默认构建路径为 `$HOME/.cache/r680a_wsl_development`，可通过 `R680A_BUILD_ROOT` 切换。

```bash
cd /mnt/c/tangyapeng/wsl_workspace/_car_wsl_development
bash init.sh build
```

该命令只检查依赖和执行构建。若 rosdep 报缺少依赖，在确认环境后运行下面的命令再重新构建。

```bash
source /opt/ros/humble/setup.bash
rosdep install --from-paths src --ignore-src -y
```

重新打开终端验证包路径，使用自定义目录时传入与构建时相同的 `R680A_BUILD_ROOT`。

```bash
source "${R680A_BUILD_ROOT:-$HOME/.cache/r680a_wsl_development}/install/setup.bash"
ros2 pkg prefix turn_on_wheeltec_robot
ros2 pkg prefix stepper_arm
```

当前代码保留原厂串口调用，构建不启动节点。双端设计确认后再加入模拟入口。

## 后续闭环验收清单

| 用例 | 判定条件 |
|---|---|
| 命令透传 | 同一输入下，与基线记录逐次比对长度、字节、顺序，含速度、机械臂、灯光、升降、回充、安全和退出 |
| 状态相关的尾字节 | 首次机械臂指令、速度后机械臂指令、首次安全设置都保留缓冲区原值 |
| 两次写入 | 安全控制和取消回充的两次写入逐条可见 |
| 反馈闭环 | 静止、直行、转向、停止，模拟端周期发送速度等数据。Orin 原解析链输出里程计、IMU、电压 |
| 字节队列 | 首帧同步、跨帧分段、连帧、坏校验、对端暂时无数据、退出时不挂起 |
| 打印替身 | 每次收到数据都有完整长度和十六进制记录。机械臂等指令可查收到的确认，无真实分发 |

保留测试环境、输入序列、原始字节、预期和实际结果。仅在双进程实测后标记闭环完成。
