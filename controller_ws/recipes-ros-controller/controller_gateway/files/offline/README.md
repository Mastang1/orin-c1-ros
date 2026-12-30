# controller-gateway 离线安装与运行

供已部署 ROS 2 Humble 的 Linux 主控板使用。节点只打印收到的指令并模拟底盘反馈，不驱动执行器。请在与真车隔离的网络中测试。无开机服务，无需包管理器、联网或在板上编译。

## 1. 从内网构建机取得安装包

由构建人员将 `recipes-ros-controller/` 放到 `meta-test/` 根目录。在已初始化的 Scarthgap 环境执行 `bitbake controller-gateway`。从 `tmp/deploy/images/<machine>/` 取与板型对应的 `.tar.gz` 及同名 `.sha256`，两者一起传到板上。不要直接执行源码目录里的脚本。下文用 0.1.0 举例。

## 2. 安装

板上需要可用的 Humble、ROS 2 CLI、Python 3.9+ 和下列标准库，以及支持执行文件、符号链接和文件锁的可写目录。用有权限写入 `/opt/controller` 的账户安装，运行时可用普通账户。若系统只读，先在每个相关终端执行 `export CONTROLLER_ROOT=/data/controller`，下文的变量会使用该目录。请使用受信任的安装包和目录，校验和只用于发现文件损坏。

在放有安装包的目录执行。请使用全新的解压目录，若任一步失败先停止。

```sh
python3 -c 'import fcntl, hashlib, pathlib, re, tempfile, sys; assert sys.version_info >= (3, 9)'
sha256sum -c controller-gateway-0.1.0.tar.gz.sha256
tar -xzf controller-gateway-0.1.0.tar.gz
cd controller-gateway-0.1.0
cat VERSION ARCH
uname -m
sh ./install.sh
ls -l "${CONTROLLER_ROOT:-/opt/controller}"
```

安装器检查文件、架构和校验和，在同一文件系统内暂存并切换 `current`。版本目录为 `版本号-12位摘要`。同一包可以重复安装。相同版本号的不同内容分别保留，不覆盖旧目录或系统 `/opt/ros/humble`。保留一份解压包以便以后管理。

## 3. 手动启动与验收

新开终端，按板上已有方式初始化 Humble。以下示例适用于 Bash。若镜像仅提供其他环境脚本，替换第一行。自定义安装路径时先导出同一 `CONTROLLER_ROOT`。

```bash
source /opt/ros/humble/setup.bash
. "${CONTROLLER_ROOT:-/opt/controller}/setup.sh"
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
unset R680A_FRAME_TX R680A_FRAME_RX
ros2 pkg prefix controller_gateway
ros2 pkg executables controller_gateway
ros2 run controller_gateway controller_gateway_node
```

包前缀应是本次安装的 `current` 或对应版本目录。若指向其他工作区请停止。启动后可见 `Simulation only` 和持续的 24 字节 TX 帧。仅在该域没有 Orin 或其他控制端时，在同板第二个终端初始化 Humble 并执行以下零速测试。

```sh
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
ros2 topic pub --once /controller/in/command_frame std_msgs/msg/UInt8MultiArray '{data: [123,0,0,0,0,0,0,0,0,123,125]}'
```

第一个终端应出现 `RX`、`len=11` 和 `vx_raw=0`。用 Ctrl+C 停止。跨板模拟联调时两端均设为 `ROS_LOCALHOST_ONLY=0` 并使用相同域，保持与真车隔离，由 Orin 独占指令话题。

## 4. 升级、回退和卸载

先停止节点。升级时将新包解压到新目录，按第 2 步安装，再按第 3 步重启。回退时在任一已解压的安装包目录执行以下命令，将示例 ID 替换为实际的旧目录名。

```sh
ls -l "${CONTROLLER_ROOT:-/opt/controller}"
sh ./install.sh --activate 0.1.0-0123456789ab
```

卸载时二选一。建议先切换到要保留的版本，再卸载旧版本。

```sh
# 卸载当前解压包对应的版本
sh ./uninstall.sh
# 或者仅卸载指定的已安装版本
sh ./uninstall.sh 0.1.0-0123456789ab
```

卸载活动版本会移除 `current` 和 `setup.sh` 链接，不自动切换到旧版本。其他版本和系统 ROS 保持原样。若目录被改动、校验失败或有额外文件，安装器会拒绝覆盖或删除，先备份并检查。切换或卸载后请使用新终端。
