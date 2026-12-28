# 本地检查与验收

## Codex 执行前校验

在 Codex 中打开本仓库并信任项目。在「设置 → Hooks」或 CLI 的 `/hooks` 中审阅本项目的两项钩子，确认后启用。
更改钩子定义后需要重新审阅。可在项目中新开会话核对加载情况。从别的工作目录访问本项目时，不能假定会自动加载。

[项目钩子](../.codex/hooks.json) 在提交请求（`UserPromptSubmit`）和每次工具调用（`PreToolUse`）前
运行[检查脚本](../tools/require_model.py)。只接受事件顶层的 `model` 精确匹配 `gpt-6.3-astra`。
标识缺失、模型不符或输入损坏时返回 2 并停止。Windows 使用 `python`，Linux 使用 `python3` 与 Git。

工具检查仅放行命令行、文本补丁、模型核验、向用户询问和请求权限。拒绝桌面控制、浏览器自动化、
通用交互式脚本工具与未识别的工具。遇到命令行权限问题先向用户说明并询问，禁止切换到图形界面操作。
检查脚本能识别部分常见的界面自动化命令，无法分析所有外部脚本。调用脚本前也要遵守[项目规则](../AGENTS.md)。
钩子只覆盖 Codex 支持的事件，不影响用户手动打开的终端。

`bash init.sh` 使用离线用例检查配置、命令行放行、询问通道、模型拒绝和界面工具拦截。
客户端需单独信任。可在 `/hooks` 核对两项钩子及其来源，不需要启动桌面自动化做验证。
详情见 [Codex Hooks 官方说明](https://learn.chatgpt.com/docs/hooks)。

## 手册随提交更新

`docs/USER_GUIDE.md` 是给部署人员的主文档。每次更新都要修订受影响的步骤，并说明验证结果。
新克隆到开发机后，在仓库根目录执行下列命令。若已有其他 Git 钩子，先检查并保留原有逻辑。

```bash
git config --local core.hooksPath .githooks
git config --get core.hooksPath
python3 tools/test_guide.py -v
```

本仓库的 [pre-commit](../.githooks/pre-commit) 调用 `tools/check.py --staged-guide`。
`git am` 和自动创建合并提交时也复用此检查。非空更新需要同时暂存手册，删除、只改日期或空白、缺少必要章节都会被拒绝。
先检查 `git diff --cached`，再执行 `git add docs/USER_GUIDE.md` 并重新提交。只修改工作区文件不够。
脚本检查暂存版本和章节。命令与本次功能是否一致仍需按手册实测。此 Git 钩子与 Codex 的模型校验相互独立。

Windows 可用 `python` 运行相同测试。若此机器的 Git 因仓库所有者不同而中止，请先核实目录和所有者。
确认是本仓库后，可在本次 Git 命令中加 `-c safe.directory=C:/tangyapeng/wsl_workspace/_car_wsl_development`，无需全局放行。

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

该入口在编译前执行 `rosdep check`。未经初始化或依赖未完整安装时会停止。
原厂基线的直接构建、临时加载依赖和安装路径核对见 [使用手册](USER_GUIDE.md)。
普通 `colcon build` 和带 `--symlink-install` 的构建都完成安装。当前原厂代码保留串口调用，勿启动硬件节点。

## 双板原生构建与传输验收

先核对 [使用手册](USER_GUIDE.md) 的第 5、6 步。每台机器使用同一版本中对应的源码和自己的空构建目录。
每次交付记录提交 ID、源码清单或摘要、系统版本、`uname -m`、`ROS_DISTRO`、完整命令、输出和安装路径。
不得复用 WSL 产物、旧安装空间或其他板的私有依赖，不允许在板端改源码或构建文件来通过测试。

| 验收项 | 通过条件 |
|---|---|
| Orin NX | 各包完整声明依赖，原生 `colcon build` 后能加载 `install/setup.bash`，包与可执行文件来自本次安装，业务接口与原始帧行为不变 |
| 主控板 | 从空工作区仅放通信包及必要接口源码，加载已部署的 Humble 与声明依赖。直接 `colcon build` 完成安装，不依赖原厂整车包、串口库、IPC-SHM 或 CM7 |
| 双向链路 | 两端话题名称、消息类型和 QoS 匹配。对照节点发布与订阅列表，板间只有两个应用话题，分别是下行原始写入和上行原协议反馈。不得额外增加 ACK 话题 |
| 数据等价 | 逐次比较收发长度、字节和顺序。主控板打印完整帧并在本地确认收到，Orin 原解析链可还原反馈。不得插入确认字节 |
| 重复部署 | 按手册从新目录重复构建、加载和检查，验证旧版本可以独立恢复。更新手册中的实际路径、启动命令和记录 |

原厂源码在 WSL 编译成功，仅证明原厂基线可构建。不能由此推断改造后的双端工程已在两块板通过。
尚未拿到某块板的独立实测证据时，`features.json` 对应板保留待验证状态。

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
