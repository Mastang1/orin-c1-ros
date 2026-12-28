# R680A 项目进度

[通信改造需求](docs/REQUIREMENTS.md)已细化为 [Orin NX 设计](docs/ORIN_DESIGN.md)和[主控板设计](docs/BOARD_DESIGN.md)。已启用 Orin 源码边界检查。当前 `src/` 仍是原厂串口版，按[使用与部署手册](docs/USER_GUIDE.md)只做基线检查和构建。

## 已验证

- 原厂提交 `a25ef67` 的两个 ZIP、61 个源码树文件和 4 个参考文件通过 `bash init.sh archives`。已核对 10 处原始写入和逐字节读取位置。
- 在 WSL Ubuntu 22.04.5 x86_64、Humble 下临时加载 `nav2_msgs` 后，5 个原厂包均通过普通和符号链接构建安装。已检查安装前缀、可执行文件及普通构建的动态库，未启动硬件节点。
- 模型与命令行检查已通过离线用例。Windows 和 WSL 已验证手册和 Orin 提交钩子，在临时仓库分别拦截只改暂存区、只改工作区的里程计变更。
- `tools/test_orin.py` 的 6 组离线用例通过。`tools/check_orin.py` 对工作区和暂存区均使用厂家指纹，全部 10 个 `write` 位置受保护。
- WSL 使用原目标编译参数检查临时副本中的四处替换和拟用的 Humble 接口。C++17 语法检查通过，原厂退出帧的两处转换警告保留。没有生成或运行改造版节点。

## 尚待完成

- 上次检查时，WSL 系统未安装 `nav2_msgs`，rosdep 尚未初始化。临时解包仅用于验证构建。Codex 客户端的项目钩子信任状态需在对应会话中确认。
- 用户确认进入实现后，再开发 Orin 通信改造和独立主控板工程，按[验收用例](docs/verification.md)验证本地闭环。
- Orin NX、主控板的独立原生构建和双板运行均未验证。逐项状态见[功能清单](features.json)。
