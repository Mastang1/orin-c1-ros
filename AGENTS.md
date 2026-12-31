# R680A · WSL 本地通信闭环

## 执行前先核验模型

- 本项目只允许 `gpt-6.3-astra`。每轮开始及每次调用工具前核验，包括读取、编辑、命令、构建和测试。
- [项目钩子](.codex/hooks.json) 从 Codex 本次事件读取 `model`。钩子未加载时，先查本次会话的实时模型元数据。
- 标识不完全一致、缺失或无法核实，立即结束任务。不得自动切换模型、改走其他工具或继续试跑。
- 禁止用默认配置、环境变量、提示词、自报模型或上次通过的结果代替校验。启用步骤见[验证说明](docs/verification.md)。

## 每次调用必读 · IPCS 编译限制

每次调用本项目的 Agent（含子任务），完成模型核验后，先读本节再执行任务。

- `src/ipcs_new/` 是面向主控板的嵌入式 IPCS 驱动工程，在当前 Windows / WSL Ubuntu 环境无法编译通过。本机仅查阅源码、核对接口和分析报文。不要尝试编译驱动或其示例，也不要为使其在本机编译而修改驱动。
- WSL 仍可独立构建 `orin_ws/` 和 `controller_ws/`，用模拟端验证 ROS 2 通信。驱动编译需使用匹配目标板 BSP 的构建环境，真实收发需在主控板与 CM7 上验证。分别记录验证状态，不得用模拟结果代替实板结论。

## 每次调用必读 · 南向通信计划

完成模型与 IPCS 环境核验后，先读仓库根目录 [plan.md](plan.md) 的阶段表和[进度](progress.md)，再按任务查阅对应章节。更换 Agent、恢复会话或分配子任务时同样适用。

处理主控板与 CM7 通信时，每次只执行一个阶段。交付后将 `plan.md` 标为待审核，记录结果，完成本阶段的检查和提交推送即停止。只有用户明确审核通过才可进入下一阶段。修改意见只在当前阶段处理，P3 完成也须停止。阶段状态统一在 `plan.md` 维护。

## 操作范围

- 仅使用命令行和非交互脚本处理本项目。禁止使用 Computer Use、桌面控制、浏览器自动化、模拟键鼠、截图或界面操作。不得通过脚本或其他工具间接控制电脑。
- 遇到权限不足、命令行无法完成或必须由用户决定的问题，说明阻塞点并向用户发起询问。只有收到明确答复后才能继续受影响的操作，禁止改用图形界面绕过限制。

## 项目目标

保留 WSL Ubuntu 22.04、ROS 2 Humble 双端模拟闭环。主控板 `controller_gateway` 的南向工作按接口设计、IPCS 实现、南北向集成设计分阶段送审。
项目范围、原始帧兼容要求与验收条件统一维护在[通信改造需求](docs/REQUIREMENTS.md)。
按[文档索引](docs/INDEX.md)查阅相关资料。部署步骤见[使用手册](docs/USER_GUIDE.md)。

## 快速开始

在本仓库根目录执行。基础检查只需 Python 3.10+。闭环需要 WSL Ubuntu、Humble、colcon 及两端依赖。

```bash
python3 tools/check.py
python3 tools/test_orin.py -v
bash init.sh loop
```

## 唯一工作区

- 本机所有项目操作都以 `/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development` 为根目录。Windows 对应 `C:\tangyapeng\wsl_workspace\_car_wsl_development`，两者访问同一份文件。后续会话先确认当前路径，再从这里读取、编辑、构建、安装、运行、测试、打包及提交。
- 两端使用并列的真实目录 `orin_ws/` 和 `controller_ws/`。源码分别为 `orin_ws/src/` 和 `controller_ws/recipes-ros-controller/src/`。控制端直接向内网 meta-test 层交付 `recipes-ros-controller/`，配方放在该目录下的 `controller_gateway/`。仓库根 `src/` 仅允许可选的本地驱动 `src/ipcs_new/` 和同级的最小替身 `src/ipcs_new_stub/`，不得恢复根目录 ROS 工程。禁止在 WSL 主目录、缓存或临时目录另建开发工作区，禁止用外部源码软链接或路径变量重定向工作区。
- 在根目录执行 `bash init.sh build` 构建两端，或执行 `bash init.sh loop` 构建并运行模拟闭环。手工构建须进入对应的 `orin_ws/` 或 `controller_ws/`，不得在根目录或任何 `src/` 内直接执行 `colcon build`。每端的 `build/`、`install/`、`log/` 只放在本端工作区内。启动前只加载本仓库的新安装并核对包前缀。
- 共享闭环记录放在根目录 `log/`。仅本机使用的依赖和迁移前构建记录保存在 `.wsl/`。上述生成物不提交、不打包上板。清理时先确认真实路径和文件性质，不得删除源码或跟随链接清理。未经明确授权，保留共享目录中的现有内容。
- Orin 驱动入口为 `orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp`。原车消息、串口和 Ackermann 依赖、机械臂应用分别位于 `orin_ws/src/wheeltec_robot_msg/`、`orin_ws/src/depend/`、`orin_ws/src/stepper_arm/`。主控板包为 `controller_ws/recipes-ros-controller/src/controller_gateway/`。
- `references/` 保存原始交付物和校验清单。清单内的 `src/` 是厂家原路径，检查时映射到 `orin_ws/src/`，不得改写清单。`tools/` 放可重复执行的检查。实际目标板独立部署规则见下文。

## 文件地图

| 任务 | 从哪里读 |
|---|---|
| Orin 串口替换与边界检查 | `orin_ws/src/turn_on_wheeltec_robot/src/{wheeltec_robot.cpp,ros_frame_port.cpp}`、`tools/check_orin.py` |
| 控制端入口 | `controller_ws/recipes-ros-controller/src/controller_gateway/` 包根的 `main.cpp` 调用 `northbound_transport/src/run.cpp`。包根只保留这一个 C++ 源文件及构建所需的 `CMakeLists.txt`、`package.xml` |
| 北向 ROS 2 | 包内 `northbound_transport/`。`src/controller_gateway.cpp` 负责 `on_command`、`filter`、`receive_feedback` 和 `stop`。北向头文件和测试见 `include/controller_gateway/` 和 `test/`，协议校验和坏帧输出见北向 `include/controller_gateway/{wire,frame_error}.hpp` |
| 南向 CM7 | 包内 `southbound_transport/README.md`。独立 C++11 测试位于 `ipcs/stub_test/`，WSL 用 `python3 tools/test_ipcs_stub.py -v` 验收本地替身。包入口按构建选项向北向注入 IPCS 或独立测试实现。见[南北向集成](docs/CONTROLLER_DESIGN.md#gateway-p3)。跨端回归用 `tools/verify_loop.py` |
| 内网构建和离线交付 | `controller_ws/recipes-ros-controller/controller_gateway/controller-gateway_0.1.0.bb` 与同目录 `files/offline/` |
| IPCS 范围与审核 | [阶段状态与停止条件](plan.md) · [需求 IPCS-01](docs/REQUIREMENTS.md#ipcs-01) · [技术约束](docs/CONTROLLER_DESIGN.md#ipcs-plan) |

### IPCS 本地源码

`src/ipcs_new/` 是用户复制的独立 Git 仓库，以下路径相对该目录。仅在本机查阅，不向父仓库提交源码或 gitlink，不将其加入 colcon 扫描或自动打包。没有该目录的检出仍应能运行 WSL 模拟。

| 路径 | 用途 |
|---|---|
| `README.rst` | NXP IPCF Linux 共享内存驱动、平台配置和并发约束 |
| `ipcs_cores/mpu/ipc-shm.h`、`ipc-shm.c` | 实例和通道配置、初始化、就绪检查、缓冲区、发送、接收回调、轮询与释放 |
| `ipcs_cores/mpu/ipc-queue.h`、`ipc-queue.c` | 底层队列和描述符读写 |
| `mpu/os_uio/`、`mpu/os_cdev/` | Linux 用户态适配与各自的 `libipc-shm.a` 构建入口，具体后端待板级确认 |
| `mpu/Makefile`、`mpu/os_kernel/`、`mpu/hw/` | 内核模块、Linux 驱动接口与 SoC 适配 |
| `mpu/test/sample_user/` | `sample.c` 展示收发，`ipcf_Ip_Cfg.h` 和 `ipcf_Ip_Cfg_*.c` 展示通道配置，`Makefile` 展示链接方式 |
| `mpu/test/sample_multi_instance_user/` | 多实例示例。示例通道、地址和中断号不得直接当作本车配置 |

## 工程约束

1. 先查 [文档索引](docs/INDEX.md)，每次只读一份与任务相关的文档。大文件先查目录，再查行号。
2. 参考资料来自 `C:\Users\tangyp\Documents\Codex\2026-12-28\new-chat-3\work` 中的厂家交付副本。
   以 20261210 两个 Orin ZIP 为准。早期手工复制的 `_car/src` 不作为依据。
3. 双端已在 WSL 模拟闭环验证。南向开发按 [plan.md](plan.md) 逐阶段审核。禁止把模拟结果当成上板验证。需求调整直接更新需求文件，未确认的技术选项单独标明。
4. 只替换通信边界。原事件、周期和条件控制发送。每次原 `write` 都在同一调用内发布一条下行消息，禁止另设发送定时器、合并、补发或去重。保持业务话题、类型、单位、组帧、校验和解析流程。
5. 每次原始写入的长度、每个字节和先后次序都属于兼容性要求。发现异常先记录并复现。
6. 上行数据按序还原为字节流，原读取点逐字节消费。不得在订阅回调中另行解析或发布业务结果。模拟反馈周期只控制模拟数据源。
7. 当前 WSL 模拟路径只用测试目录中的模拟实现，闭环时由模拟端定时反馈，不链接 IPC-SHM、不访问共享内存或 CM7。后续实板路径按 IPCS-01 实现分发与真实上行，禁止混入模拟回包。未经确认不得套用示例板配置。
8. 板间默认话题以控制器为参照。下行 `/controller/in/command_frame`，上行 `/controller/out/feedback_frame`。更改端点时在空闲本机域补跑手册中的 `python3 tools/verify_loop.py --default-topics`。本地测试仅使用模拟端。运行前确认测试域和设备隔离，避免启动原厂真车驱动。
9. 修改前后运行检查，区分静态检查、编译、双节点实测和实车验证。证据不足时保留待验证状态。
10. 修改功能时一起更新测试与进度。基线清单只随明确的厂家版本更新而更新。

## Orin 通信改造强制边界

- 只允许替换 `Stm32_Serial` 的配置、打开、清空、状态、读、写与关闭实现。必须遵守 [Orin 详细设计](docs/ORIN_DESIGN.md)第 2 节的精确清单。保留全部 10 处 `write`、原参数和原异常处理。禁止改动更上层的业务或把它搬到适配器中。
- 改造版只允许在厂家 `a25ef67` 上替换 `wheeltec_robot.h:21,203`、`wheeltec_robot.cpp:513` 和 `CMakeLists.txt:61` 的指定片段，新增 `ros_frame_port.hpp` 和 `ros_frame_port.cpp`。第 513 行仅允许没有读到 1 字节时返回 `false`，不得注入字节或改变判帧、状态和回调顺序。
- 每轮修改后立即在根目录运行 `python3 tools/check_orin.py`。任何失败均停止交付，先定位越界差异，保留用户的其他工作。不得更新厂家清单、放宽检查或跳过钩子来取得通过。
- 提交前在 Windows 运行 `python tools/test_orin.py -v`，暂存后执行 `python tools/check.py --staged`，核对工作区及暂存区。Git 提交钩子复查。还须人工审查新增通信实现并逐帧验收，禁止仅凭静态通过宣称收发等价。
- 主控板按[主控板详细设计](docs/CONTROLLER_DESIGN.md)在独立的 `controller_ws/recipes-ros-controller/src/` 下开发，不向 Orin 的 `orin_ws/src/` 添加板端包。

## 双板交付要求

- 两端独立交付。WSL 验证过的同一提交分别在 Orin NX 和主控板原生构建。只带对应端源码及必要的接口包，禁止复制另一台机器的 `build/`、`install/` 或 `log/`。
- 在目标板加载 ROS 2 Humble 和已声明依赖后，干净工作区必须能直接 `colcon build` 完成编译与安装。禁止改源码、构建文件、硬编码路径或手工拷库。参数和话题映射通过启动参数或配置传入。
- 主控板已部署 Humble。从空工作区新建最小 ROS 2 工程，不依赖整车、串口库或另一端的构建产物。仅用两个应用话题传原始帧，下行收指令，上行发反馈。当前模拟端用南向提交记录确认收到机械臂等指令。实板端按路由分发，不新增确认话题或修改帧。
- 发布前按[双板验收](docs/verification.md)分别记录提交、板型、架构、命令、安装路径和双向实测结果。缺少任一板的证据时，该板保持待验证。
- 每次更新都同步修改[使用与部署手册](docs/USER_GUIDE.md)并一起提交。用面向操作者的步骤说明功能、目录、依赖、构建安装、启动路径与机制、验收和回退。若部署步骤未变，注明本次更新的影响。不得只改日期。

## Git 只在 Windows 侧处理

- 所有 Git 操作一律从 Windows PowerShell 进入 `C:\tangyapeng\wsl_workspace\_car_wsl_development`，用 Git for Windows（本机 `C:\Program Files\Git\cmd\git.exe`）执行。包括只读查询、比较、配置、暂存、提交、拉取、推送、远端验证、归档以及内部调用 Git 的脚本和测试。
- 禁止在 WSL、Linux 或目标板运行 Git。禁止从 WSL 调用 `git.exe` 或通过其他脚本转发。WSL 用于 ROS 2 构建、安装、运行和不调用 Git 的检查。Windows Git 不可用时保留现场并询问用户。
- [Windows 环境检查](.githooks/windows-only) 由提交前、提交后和推送前钩子共同调用。Git 只读命令不会触发这些钩子，同样必须遵守本规则。

## 每次更新后提交并推送

- 本共享仓库使用 `main`，唯一推送目标为 `origin/main`，地址为 `git@github.com:Mastang1/orin-c1-ros.git`。更新前核对分支、工作区、已有暂存内容、待推提交及 `origin` 的读取和推送地址。发现无关暂存、未知提交、远端分叉或目标不符时，保留现场并询问用户。
- 每次完成项目更新，主动同步[手册](docs/USER_GUIDE.md)和进度，执行本文件要求的检查与相关测试。仅按路径暂存本次修改，审阅 `git diff --cached`，运行 `git diff --cached --check` 和 `python tools/check.py --staged`。检查通过后执行 `git commit -m "简要说明本次修改"`。只读任务或没有变化时不创建空提交。
- 本仓库设置 `core.hooksPath=.githooks` 和 `r680a.autoPush=true`。[pre-commit](.githooks/pre-commit) 检查手册和 Orin 边界，[pre-push](.githooks/pre-push) 限制推送环境，[post-commit](.githooks/post-commit) 在本地 `main` 提交成功后将该提交普通推送到固定远端。禁止跳过检查、强推、批量推送分支或标签。
- 每次提交后都要核对 `git rev-parse HEAD` 与 `git ls-remote --exit-code origin refs/heads/main` 的完整提交号，并检查 `git status --short --branch`。两端相同才能报告推送成功。Git 不会因提交后钩子失败而撤销提交。失败时保留提交，查明原因，按[验收说明](docs/verification.md)重试或报告阻塞，不重复提交。

## 变更记录

- 在项目根目录执行命令，提交前检查 Git 差异和新增文件。
- `references/vendor/`、`references/archives/` 和原始资料目录作为只读输入。
- 初次导入的源码可用 Git 找回。改造后用常规检查和差异比对，避免为了通过检查重写基准。
- 记录执行平台、通过的用例和剩余问题。每项工作独立提交并核对远端，便于回退。
- 脚本使用 LF。原厂源码文件保留原有字节，由 Git 属性限制自动换行转换。
