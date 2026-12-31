# R680A 项目进度

已完成[通信改造需求](docs/REQUIREMENTS.md)中的 WSL 双进程闭环。执行 `bash init.sh loop` 构建两端、运行主控板单元测试并自动验收。使用路径、依赖和操作见[使用与部署手册](docs/USER_GUIDE.md)。

## 当前工作区

本机只使用 `/mnt/c/tangyapeng/wsl_workspace/_car_wsl_development`。`orin_ws/src/` 与 `controller_ws/recipes-ros-controller/src/` 为真实源码目录，构建和安装各自独立。根目录 `log/` 保存模拟闭环日志，`.wsl/previous-src/` 保存迁移前的生成物。

**2026-12-31**　已在 `AGENTS.md` 的每次调用必读章节明确，`src/ipcs_new/` 是嵌入式驱动，当前 Windows / WSL 环境无法编译通过。本地仅做源码分析和 ROS 2 模拟验证。驱动构建与实板收发仍待验证。

## 南向通信交接 · IPCS-01

**接手先读 [plan.md](plan.md)**。阶段状态、交付物和用户审核结论以该文件为准。每次只处理一个阶段，交付即停止。

[需求](docs/REQUIREMENTS.md#ipcs-01) · [板级约束与验收](docs/CONTROLLER_DESIGN.md#ipcs-plan) · [本地文件地图](AGENTS.md#文件地图)

- [x] 按[南北向分层](docs/CONTROLLER_DESIGN.md#gateway-layout)整理控制端。北向负责 ROS 2 收发和协议处理，南向提供通用接口与 IPCS 实现，模拟端在北向测试目录。包根仅 `main.cpp` 一个 C++ 入口。
- [x] 登记 `src/ipcs_new/` 独立源码目录，核对用户态驱动 API 与示例。真实驱动仅在匹配的 BSP 环境构建。
- [x] 2026-12-31 已登记三个阶段。登记时仅有北向模拟闭环，尚未执行 P1。先设计可替换的接口和签名，审核后再开发 IPCS 实现，最后单独设计北向收发与南向分发。
- [x] 2026-12-31 已将[串口业务帧协议](refs/up-down-frames.md)原样复制到 `refs/`，源文件与副本的 SHA-256 一致。[南向通信计划](plan.md#顶层南北向通信的业务帧)已明确上行反馈为北向、下行指令为南向。

<a id="p3-recipe"></a>

### 2026-12-31 · P3 精简 Scarthgap 配方

- [网关配方](controller_ws/recipes-ros-controller/controller_gateway/controller-gateway_0.1.0.bb) 从 73 行减至 46 行。删除重复的安装检查和 Python 校验函数。由 meta-ros 处理 ROS 包名和开发头文件，`PACKAGECONFIG[ipcs]` 声明主包的构建及运行依赖。保留外部 BSP 输入变更追踪。
- WSL 用 BitBake 2.8.1 和本地 Scarthgap 类解析并取源。对比修改前后的模拟、IPCS `1/1` 和覆盖为 `0/3` 三种配置，依赖、CMake 参数、包架构及 BSP 输入一致。使用 x86_64 原生工具链构建模拟版和 IPCS 替身版，执行展开后的安装和部署任务。核对共享库及头文件布局，两份离线包均通过 SHA-256 校验、安装和卸载，`ros2 pkg executables` 均能列出节点程序。`tools/test_offline.py` 4 项通过。
- 构建日志在 `controller_ws/build/p3-recipe-4b2azvor/{sim,stub}/build.log`，有 WSL 时钟偏差警告。未构建嵌入式驱动，内网 Scarthgap ARM64 完整构建和实板联调待验证。P3 待审核。

<a id="p3-headers"></a>

### 2026-12-31 · P3 头文件目录调整

- 按用户确认，将[北向](controller_ws/recipes-ros-controller/src/controller_gateway/northbound_transport/include/)、[南向](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/include/)和 [IPCS](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/include/) 的 6 个头文件上移一层。同步引用、CMake 安装和 Yocto 开发包路径。与 `c0e858f` 对照，16 个 C++ 源文件及头文件除引用路径外内容一致。
- WSL Ubuntu 22.04 x86_64、Humble。6 个头文件分别独立编译通过。`bash init.sh loop` 控制端汇总 26 项，0 失败。域 96 重映射及域 97 默认话题、厂家虚拟串口对照通过，19 条下行合计 209 字节逐字节一致，回放 4 条及退出尾帧通过。日志 `log/loop-8ugetjy5/` 和 `log/loop-23ywua0j/`。构建出现 WSL 时钟偏差警告。
- 域 99 使用 IPCS 替身全新构建并暂存安装。安装目录直接包含 `southbound_transport.hpp` 和 `ipcs_transport.hpp`，内容与源码逐字节一致，路径与配方清单一致。独立 C++11 调用方编译、链接、257 字节发送及短缓冲重取通过。三类 ROS 反馈、错误帧全量输出与归还通过。Windows Orin 边界 8 项、WSL 独立 Stub 6 项及离线安装 4 项均通过。
- 未编译嵌入式驱动。Yocto ARM64 构建和真实 CM7 收发仍待实板验证。P3 待审核。

<a id="p3-review"></a>

### 2026-12-31 · P3 修订送审

- 用户已确认用通用字节接口替换固定业务类型。保留 `open`、`wait_ready`、`stop`。南向[抽象接口](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/include/southbound_transport.hpp)和 IPCS 实现仅收发原始消息。共享库升级为 `libcontroller_ipcs.so.2`，独立调用方需要重新编译链接。
- [北向节点](controller_ws/recipes-ros-controller/src/controller_gateway/northbound_transport/src/controller_gateway.cpp)负责接收线程、ROS 2 处理、协议校验、坏帧全报文和 `filter`。容量不足时扩容重取。模拟底盘移到 `northbound_transport/test/support/`。`main.cpp` 提供实现选择。详见[调用约定](docs/CONTROLLER_DESIGN.md#southbound-p1)和[时序图](docs/CONTROLLER_DESIGN.md#gateway-p3)。
- WSL Ubuntu 22.04 x86_64、Humble。控制端 `colcon test-result` 汇总 26 项，0 错误、失败或跳过。域 96 运行 `bash init.sh loop`，域 97 运行默认话题及原厂虚拟串口对照，厂家 19 次写入、ROS 下行与南向提交共 209 字节逐字节相同。断流回放 4 次、退出尾帧及顺序通过。日志 `log/loop-fcz86kgl/`、`log/loop-4t3pkf9w/`。构建有 WSL 时钟偏差提示。
- 域 99 用脚本化 C 替身通过 EB 回调注入 25 字节异常消息、三类有效反馈和错误 BCC。北向完整打印两条上行坏帧，ROS 仅收到 24、19、8 字节合法反馈，各缓冲区归还一次。另用独立 C++11 调用方链接暂存安装的共享库，发送 257 字节，1 字节容量重取 25 字节消息通过。
- 通道 `0/1` 的 15 项南向测试用 ASan、UBSan 随机顺序重复 30 轮通过。WSL 独立 Stub 6 项、离线安装回归 4 项通过。Windows Orin 边界及暂存区检查见本次提交。未编译 `src/ipcs_new/`。ARM64、UIO 模块及 CM7 收发仍需在板端验证，驱动须保证长度不超实际池槽。普通断流恢复继续接收，失去就绪状态或发布异常导致接收线程退出后需重启。等待 P3 审核。

### 2026-12-31 · P3 首次送审

- 用户已审核通过 P2，明确将 P3 扩展到编码和模拟验证。[集成设计、时序与路由](docs/CONTROLLER_DESIGN.md#gateway-p3) · [北向网关](controller_ws/recipes-ros-controller/src/controller_gateway/northbound_transport/src/controller_gateway.cpp) · [南向实现](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md)。
- 下行校验后由 `filter` 按帧头分流，当前仅 `default` 路由，所有合法指令原样传递。独立线程按 `receive` 的实际长度上行。删除北向正常帧打印、速度缓存、启动频率参数及周期反馈，坏帧向标准错误输出完整十六进制数据。编译时选择 IPCS 或模拟实现，WSL 闭环显式启用南向模拟底盘。
- WSL Ubuntu 22.04 x86_64、ROS 2 Humble，本机域 96 执行 `bash init.sh loop`，控制端汇总 22 项，0 失败。覆盖六类下行、三类反馈、非法帧全报文、静默恢复、启停失败及重复停止。域 97 运行默认话题与厂家 PTY 对照，19 次写入共 209 字节，厂家、ROS 和南向提交完全一致。回放 4 次写入、退出停车及收臂均通过。见 `log/loop-ne_kdbvn/`、`log/loop-jayeozn0/`。构建出现 WSL 时钟偏差警告。
- 在控制端独立构建目录将 IPCS 分支链接至 `src/ipcs_new_stub`，关闭测试并暂存安装。域 98 的 ROS 下行验证两帧合法、一次坏 BCC，替身通道 `1/1` 恰好提交两次并归还两个回环缓冲区。回环的 11 字节不能当反馈，日志打印完整字节，上行保持静默。启动与释放各一次。节点未链接模拟实现或独立 IPCS 共享库。域 99 另用独立构建目录中的脚本化 C 替身经 EB 接收回调依次注入 24、19、8 字节合法反馈及 8 字节坏 BCC。ROS 仅收到前三帧，顺序和全部字节一致，四个缓冲区各归还一次。
- Windows Orin 边界 8 项、WSL 独立 Stub 6 项、离线安装 4 项通过。未编译嵌入式驱动。Yocto ARM64 构建、两板原生构建、实际 UIO/CM7 收发待验证。需核对每个托管缓冲区一帧、驱动提供的长度不超过所属池槽及对端配置。停在 P3 等待审核。

<a id="p2-review"></a>

### 2026-12-31 · P2 IPCS 实现送审

- P1 已获通过。用户确认六类指令和三类反馈共用 `INSTANCE` / `CHANNEL`，默认 `1/1`。[接口](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/include/southbound_transport.hpp)、[实现](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/src/ipcs_transport.cpp)、[测试](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/test/test_ipcs_transport.cpp)和[构建说明](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md)已交付。P2 送审时北向仍独立模拟。用户已于 2026-12-31 审核通过。
- WSL Ubuntu 22.04 x86_64，G++ 11.4.0，C++11。默认通道与覆盖值 `0/1` 各通过 12 项南向测试。后者用替身链接并暂存安装共享库，独立调用者核对 11 字节提交、同步回调归还和关闭。另测拒绝 `1/0`、`1/4`，初始化失败隔离。默认通道经 ASan、UBSan 随机顺序重复 30 轮通过。
- `bash init.sh loop` 在本机域 93 通过，控制端汇总 21 项、0 失败。正常写入 19 次、回放 4 次及退出尾帧通过，记录在 `log/loop-7ksqezbg/`。23 条记录与三类上行样本另经新校验器核对。构建出现 WSL 时钟偏差提示。独立 Stub 6 项和离线安装 4 项回归通过，模拟节点未链接南向库。
- BitBake 2.8 离线解析默认、启用 IPCS 和独立测试配方，并用占位输入验证模块目录提取与文件准备。真实 IPCS 驱动、Yocto ARM64 构建、UIO 模块和 CM7 双向收发待板端验证。需核对一个托管缓冲区一帧、对端池容量及双方内存和中断设置。

<a id="p1-review"></a>

### 2026-12-31 · P1 接口修订送审

- [主控板详细设计第 7 节](docs/CONTROLLER_DESIGN.md#southbound-p1)采用 C++11 纯虚接口与独立实现类。五个操作覆盖六类指令和三类反馈，停止时释放资源，析构负责兜底清理。用户已于 2026-12-31 审核通过。
- WSL G++ 11.4.0 按 C++11 检查五个签名、实现类覆盖、接口调用和帧长度。用现有分类器核对 `log/loop-7fojlfk_/` 的 19 + 4 条历史输入及协议示例。Windows 离线检查、Orin 边界与 8 项回归通过。P1 交付设计，运行时验证见 P2。

## IPCS 独立验证 · 2026-12-31 用户审核通过

2026-12-31，已将 `refs/config` 整体移至 [ipcs/config](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/config/)，11 个文件逐一与移位前 Git 对象核对，内容一致。[独立测试工程](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/stub_test/)共用两份 EB 配置和一份 Makefile。WSL 使用 [ipcs_new_stub](src/ipcs_new_stub/)，板端使用 [Yocto 配方](controller_ws/recipes-ros-controller/ipcs-stub-test/ipcs-stub-test_0.1.0.bb)从指定的真实驱动源码编译 UIO 库。操作见[通道测试说明](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md)。

- 2026-12-31，测试工程移除 `driver` 目标和对内核任务的直接依赖。Yocto 的 `ipc-shm` 独立提供内核模块。测试配方声明构建和运行依赖，只编译 `libipc-shm.a` 和 C++11 demo。
- WSL Ubuntu 22.04 x86_64，GCC/G++ 11.4。清理后重建通过。`python3 tools/test_ipcs_stub.py -v` 的 6 组用例通过，覆盖静态库目标选择、两个实例全部 9 个通道、托管缓冲区归还、非托管补零、输入边界、收发与 SIGTERM。另用临时链接替身核对初始化失败、就绪超时、发送失败、在途回调退出和归还失败。
- 源码核对 9 个用户态函数签名。BitBake 2.8.1 离线解析配方并逐字节核对 5 个解包输入。用临时替身验证从 sysroot 提取模块路径、显式覆盖路径、模块缺失或多版本时拒绝自动选择。安装结果仅含 demo，WSL 回环通过。
- Windows 和 WSL 离线检查及 8 项 Orin 边界用例通过。WSL 域 87 运行 `bash init.sh loop`，主控板 8 项通过，正常下行 19 次、断流回放 4 次及退出尾帧通过，日志 `log/loop-7fojlfk_/`。离线安装包回归 4 项通过。
- Yocto ARM64 真实交叉编译、内核模块加载和两侧硬件收发待在匹配的 BSP 与 CM7 上验证。后续阶段见[计划](plan.md)。

## 版本同步

Git 操作只在 Windows PowerShell 中用 Git for Windows 执行。共享仓库使用 [GitHub](https://github.com/Mastang1/orin-c1-ros) 的 `main`。每次更新通过检查后提交，由本地钩子自动推送，随后核对两端提交号。详见[钩子设置与失败重试](docs/verification.md)。此项只影响开发流程。

## 已验证

- 2026-12-31，Windows 下将 [config 参考资料](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/config/)完整复制到仓库。4 个子目录、11 个文件共 2,411,539 字节，复制前后的源文件与副本逐项核对路径、大小及 SHA-256，全部一致。
- 2026-12-31，南北向重构后在 WSL Humble 单独构建安装 `controller_gateway`，`colcon test-result` 汇总 8 项通过。使用已有 Orin 安装在本机域 81 验证默认话题，正常 19 次写入、断流回放 4 次写入和退出尾帧均通过。记录在 `log/loop-7ypqazy_/`。离线安装与回退等 4 项测试通过。
- 2026-12-31，BitBake 2.8.1 离线解包后逐字节核对 13 个包文件和 6 个离线工具文件。使用解包源码在 WSL x86_64 关闭测试全新构建，暂存安装的节点与 ament 索引检查通过。内网 ARM64 交叉构建和实板 IPCS 收发待验证。
- 2026-12-31，核对 `c939bf0..0e1cbb7`，`orin_ws/` 和 `controller_ws/` 均无差异。`src/ipcs_new/` 未纳入父仓库。Windows 和 WSL 均通过离线检查和 7 项 Orin 边界测试。本轮未重跑双端闭环或实板测试。下一步与 BSP、CM7 端确认 IPCS 通道及报文映射。
- 2026-12-30，[板端 README](controller_ws/recipes-ros-controller/controller_gateway/files/offline/README.md) 和手册已同步单串口测试步骤。README 命令通过 shell 语法检查，未重新打包。
- 2026-12-30，复现 Windows Git 从子树归档时默认转成 CRLF。用 `git -c core.autocrlf=false archive` 导出的内网包共 17 个文件，逐个与工作区字节一致，两个安装管理脚本均有执行位。
- 2026-12-30，主控板导入包根目录改为 `recipes-ros-controller/`，对应内网 `meta-test/`。主控板源码移至其中的 `src/controller_gateway/`，配方位于 `controller_gateway/`。WSL 原构建缓存归档到 `.wsl/controller-build-a61c543/`。双端闭环、BitBake 解析和离线取源、原生打包、安装收发、回退与卸载通过。[验收记录](docs/verification.md#主控板离线安装包回归)。
- 2026-12-30，新增[主控板 Scarthgap 配方和部署说明](docs/USER_GUIDE.md#主控板用-yocto-scarthgap-交叉构建)。在 WSL 用 BitBake 2.8.1 的解析和取源接口加载上游 Scarthgap 类，离线解包 9 个文件与源码逐字节一致。用本机 x86_64 Humble 和 CMake 编译，暂存安装及 ament 索引检查通过。本机域 92 的 `ros2 run` 收到 11 字节零速帧，测试端收到 10 条 24 字节反馈，退出码 0。记录见本地 `log/yocto-staged-bb-msi5h1ob.log`。独立 `colcon` 回归 8 项通过，构建有 WSL 时钟偏差警告。
- 2026-12-30，控制端包已更名为 `controller_gateway`。旧构建产物归档在 `.wsl/previous-board/`。Orin 仅修改自研适配器的两个默认话题常量，保留全部业务逻辑。新默认端点、隔离重映射、单端 RX 打印、退出尾帧、断流回放和厂家 PTY 逐字节对照均通过。控制端测试汇总 8 项通过。详见[命名迁移回归记录](docs/verification.md#2026-12-30-控制器命名迁移回归)。

- 2026-12-30，在共享仓库内完成 WSL 构建、安装及模拟闭环。Orin 5 包、主控板 1 包，`colcon test-result` 汇总 8 项、0 错误、0 失败，正常下行 19 条、回放 4 条，退出尾帧通过。Orin 63 个文件和主控板 9 个文件的内容与迁移前一致。
- 2026-12-29，WSL Ubuntu 22.04.5 x86_64、Humble。Orin 5 包与主控板 1 包分别构建安装。两份只含 `src/` 的部署包在新目录解压后分别通过 `colcon build` 和闭环。主控板 6 个 GoogleTest 通过。
- [Orin 实现](docs/ORIN_DESIGN.md)相对厂家 `a25ef67` 只改 3 份原文件的 4 处片段并新增 2 个文件。全部 10 个写入点未改。Windows 和 WSL 的暂存区、工作区越界与手册检查已验证。
- [主控板实现](docs/CONTROLLER_DESIGN.md)只打印和模拟上报。厂商 PTY 19 次实际写入、ROS 2 的 19 条消息和板端日志逐条相同。超时续读、坏帧、测距、回充、反馈及正常退出通过。参见[验收与复现](docs/verification.md)。
- 手工 `ros2 run` 复核两个话题的方向与端点，直行 X 速度 0.25、停止、机械臂和电压 24.0 V 均符合预期，两端退出码为 0。

## 待验证与已知限制

- 本机未接入内网 `meta-test` 构建环境。完整的 `bitbake controller-gateway`、ARM64 镜像集成及板上手动运行仍待验证。
- 两块实板分别原生构建、网络发现及跨板收发仍待验证。本次未接硬件、未拉取 IPC-SHM。状态见[功能清单](features.json)。
- 本机 `nav2_msgs` 使用仓库内的 `.wsl/deps/`，不随源码交付。WSL 存在时钟差异，原厂退出路径偶发上下文日志。详见手册。项目 Codex 钩子信任状态需在具体客户端确认。
