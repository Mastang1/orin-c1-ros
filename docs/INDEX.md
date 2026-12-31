# R680A 文档索引

| 要做什么 | 入口 |
|---|---|
| 确认两端工作范围、帧兼容要求与交付条件 | [通信改造需求](REQUIREMENTS.md) |
| 并排看 Orin 原厂与改造版目录、4 行差异、2 个新增文件和 10 处写入 | [Orin NX 开发更新对比](ORIN_DEVELOPMENT_DIFF.md) |
| 查 Orin 允许修改的四个位置、十处写入点及 ROS 接口设计 | [Orin NX 详细设计](ORIN_DESIGN.md) |
| 接手主控板与 CM7 的南向通信 | [三个阶段及审核记录](../plan.md) · [需求 IPCS-01](REQUIREMENTS.md#ipcs-01) · [技术约束](CONTROLLER_DESIGN.md#ipcs-plan) · [本地文件地图](../AGENTS.md#文件地图) |
| 查主控板新包结构、逐字节布局、反馈模拟和测试向量 | [南北向目录与职责](CONTROLLER_DESIGN.md#gateway-layout) · [主控板详细设计](CONTROLLER_DESIGN.md) |
| 运行 `bash init.sh loop`、单端构建、手工联调与双板部署 | [使用与部署手册](USER_GUIDE.md) |
| 导入 meta-test 层、构建离线包、安装及卸载 | [Yocto Scarthgap 部署](USER_GUIDE.md#主控板用-yocto-scarthgap-交叉构建) · [板端 README](../controller_ws/recipes-ros-controller/controller_gateway/files/offline/README.md) |
| 查厂家源码包、手册页码与校验清单 | [资料来源](references.md) |
| 对照厂家虚拟串口、检查原始调用点、测试样本及验收结果 | [检查与验收](verification.md) |
| 查看已经完成和待验证的工作 | [当前进度](../progress.md) · [功能清单](../features.json) |
