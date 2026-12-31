# Controller Board ↔ CM7 南向通信计划

## 接手先读

**当前进度**　2026-12-31，用户已确认 Stub Test、P1、P2 通过，并将 P3 扩展至编码与模拟验证。[双向透传](docs/CONTROLLER_DESIGN.md#gateway-p3)已按用户确认的通用字节接口修订，北向、南向和 IPCS 的头文件已统一上移到各自的 `include/`。待用户审核 P3。六类指令及三类反馈共用 `INSTANCE`、`CHANNEL`，默认均为 1。WSL 验收见[进度](progress.md#p3-review)。Yocto ARM64、板端 UIO 及 CM7 联调仍待验证。

| 阶段 | 本次允许交付的内容 | 状态 | 用户审核记录 |
|---|---|---|---|
| [P1](#p1) | [南向抽象接口与完整函数签名设计](docs/CONTROLLER_DESIGN.md#southbound-p1) | 已通过 | 2026-12-31 用户审核通过 C++11 五接口方案 |
| [P2](#p2) | 按已批准的接口开发 IPCS 实现 | 已通过 | 2026-12-31 用户审核通过 P2，要求执行 P3 |
| [P3](#p3) | 北向协议处理、南向通用字节收发、双向透传及模拟验证 | 待审核 | — |

**每次只处理一个阶段。** 完成后将该行改为“待审核”，更新本页当前进度和 [progress.md](progress.md)，列出交付路径、验证结果、未决问题和下一步。按 [AGENTS.md](AGENTS.md) 同步手册、检查、提交并核对推送，随后结束本轮，等待用户审核。P3 也必须停止。

- 更换 Agent 时以本表为准。待审核时不得启动或预做下一阶段。若用户要求修改，仅修订当前阶段并再次送审。
- 只有用户明确通过后，才记录审核日期与结论并推进。测试通过、Git 提交、上轮对其他任务的授权均不能代替用户审核。
- 若缺资料，标为“受阻”并写清缺少的输入和已完成项。后续从该阶段恢复。执行状态与实板验证结果分开记录。

## 顶层南北向通信的业务帧

后续顶层南北向通信传输的就是[串口通信协议参考文档](refs/up-down-frames.md)中定义的原始业务帧。P1 接口设计、P2 IPCS 实现和 P3 集成均以此文档为参考，逐帧核对帧长、字段顺序、字节序、单位、帧头帧尾和 BCC 校验。

| 业务数据流向 | 原串口链路 | 目标链路 |
|---|---|---|
| **上行 = 北向**（反馈帧） | STM32 → Orin | CM7 → 主控板 → Orin NX |
| **下行 = 南向**（指令帧） | Orin → STM32 | Orin NX → 主控板 → CM7 |

表中的方向按业务帧的目的端划分。主控板的北向 ROS 2 接口和南向 IPCS 接口均需双向收发。

## 已有链路和约束

改造前基线 `795d9e8`。主控板包位于 [controller_gateway/](controller_ws/recipes-ros-controller/src/controller_gateway/)。[北向节点](controller_ws/recipes-ros-controller/src/controller_gateway/northbound_transport/src/controller_gateway.cpp) 已能接收 Orin 指令并打印，按最后的有效速度以默认 50 Hz 发布模拟反馈。[南向目录](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md) 包含独立测试工程，ROS 节点尚未连接 CM7。

- 下行从 `/controller/in/command_frame` 接收速度、机械臂、灯光、升降、回充及安全控制指令。正常链路每条有效指令顺序分发一次，保留全部 11 字节，包括机械臂尾字节、重复写入、停车和收臂。非法帧不得分发。
- 上行将 CM7 的底盘 24 字节、测距 19 字节、回充 8 字节有效帧按到达顺序发布至 `/controller/out/feedback_frame`。实板没有新帧就不发布，不合成反馈、不重放旧帧。
- 保持 `orin_ws/`、北向两个话题、消息类型、QoS 和原始帧格式不变。WSL 仅做模拟验证和源码分析，禁止在本机编译 `src/ipcs_new/` 驱动或示例。

依据见[需求 IPCS-01](docs/REQUIREMENTS.md#ipcs-01)、[南北向分层](docs/CONTROLLER_DESIGN.md#gateway-layout)、[板级约束与接口依据](docs/CONTROLLER_DESIGN.md#ipcs-plan)。

<a id="p1"></a>

## P1 · 设计可替换的南向接口

**2026-12-31 审核通过**　[主控板详细设计第 7 节](docs/CONTROLLER_DESIGN.md#southbound-p1)给出 C++11 纯虚接口 `ISouthboundTransport` 与实现类声明。五个操作中，`stop` 负责停止并释放资源。声明与样本核对见[进度](progress.md#p1-review)。用户已同意进入 P2。

1. 从六类指令、三类反馈及双向时序提取共同需求。明确帧边界、方向、逻辑路由、有效长度和缓冲区所有权。
2. 采用接口与实现分离的设计。给出 C++11 纯虚接口与实现类的完整函数签名，覆盖初始化、就绪、发送、接收、停止及资源释放。说明返回值、错误类型、回调线程、阻塞与超时、队列满、断流和退出时的行为。
3. 说明上层如何选用或注入不同实现。用 IPCS 和一个模拟实现对照同一组调用，验证公共接口无需暴露 ROS 消息、IPCS 实例、通道号或共享内存指针。

**交付与停止**　在[主控板详细设计](docs/CONTROLLER_DESIGN.md)中提交接口声明、参数与错误约定、生命周期及收发时序、可替换性检查表。只做设计，不写驱动、不接线。提交后停止，等用户审核 P1。

<a id="p2"></a>

## P2 · 开发 IPCS 实现

**2026-12-31 审核通过**　用户确认全部业务共用一个通道，`INSTANCE=1`、`CHANNEL=1` 为默认值。[C++11 实现](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/src/ipcs_transport.cpp)沿用 P1 五个操作。[替身测试](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/ipcs/test/test_ipcs_transport.cpp)、[构建说明](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md)及[验收记录](progress.md#p2-review)已提交。按一个托管缓冲区承载一帧处理，待 CM7 确认。用户已同意进入 P3。

1. 向 BSP 和 CM7 端核对 UIO/CDEV、实例、通道、缓冲区模式、内存布局、通知方式、路由和依赖来源。记录未确认项，禁止套用示例板的地址、中断或通道。
2. 在 `southbound_transport/ipcs/` 内实现生命周期、原始帧收发、缓冲区归还、故障报告与安全退出。驱动细节封装在实现内，保持北向现有回调与模拟路径不变。
3. 整理控制端 CMake 与 Yocto 依赖，隔离目标板和 WSL 构建。用替身验证契约、顺序、资源耗尽、对端未就绪和停止时的在途回调。匹配的 BSP 环境负责驱动构建与板级收发验证。

**交付与停止**　提交实现、测试、构建说明和验证记录。标清模拟通过项与尚未实测项。停止并等用户审核 P2，不提前接入北向节点。

<a id="p3"></a>

## P3 · 基于南向接口实现双向透传

**2026-12-31 修订送审**　用户确认调整 P1 的收发参数，保留五个操作。P3 同时交付分层修订、实现和回归结果。见[主控板详细设计](docs/CONTROLLER_DESIGN.md)、[节点](controller_ws/recipes-ros-controller/src/controller_gateway/northbound_transport/src/controller_gateway.cpp)、[南向实现](controller_ws/recipes-ros-controller/src/controller_gateway/southbound_transport/README.md)及[测试记录](progress.md#p3-review)。

南向只向北向提供 `ISouthboundTransport`。调用 `send(data, length)` 和 `receive(data, capacity, length, timeout)` 传递一条完整原始消息。IPCS 负责通道、缓冲区、回调和队列。北向独立处理业务帧，测试模拟端位于北向测试目录。

1. 下行在北向校验 ROS 布局和 11 字节协议，调用 `filter` 按帧头分流。保留本地处理入口，目前仅 `default` 分支，全部有效帧逐次原样调用 `send`。
2. 上行由北向接收线程调用 `receive`，容量不足时扩容重取。有效的 24、19、8 字节反馈按序发布。删除北向常规帧打印、速度缓存和周期反馈。双向校验失败打印完整十六进制报文并丢弃。
3. 启动调用 `open`、`wait_ready`，停止调用 `stop` 并等待接收线程退出。本次不扩展重连策略。模拟实现支持注入 RX 和核对 TX。分别验证无输入不发布、恢复不重放、重复指令及退出尾帧。

**头文件调整**　三个模块直接按文件名引用头文件。CMake 安装及 Yocto 开发包沿用相同布局，见[回归记录](progress.md#p3-headers)。接口及收发逻辑保持不变。

**Scarthgap 配方**　已精简网关配方，保留模拟和 IPCS 构建、分包及离线交付，见[回归记录](progress.md#p3-recipe)。

**停止条件**　提交推送后等待 P3 审核。实板构建与 CM7 收发须另行记录。
