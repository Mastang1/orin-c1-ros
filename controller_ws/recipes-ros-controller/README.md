# 在 meta-test 中构建 controller-gateway

这是 Yocto Scarthgap 构建输入。目标板使用 BitBake 生成的离线安装包。安装、运行、升级和卸载步骤见 [板端 README](controller_gateway/files/offline/README.md)，该文件会和 `install.sh` 一起打包。

## 1. 导入一次

把压缩包解到已有的 `sources/meta-test/` 根目录。若内网有修改，请先把已有同名目录备份到层外，并核对本地修改。避免同时保留旧位置的配方。

```text
meta-test/
├── conf/layer.conf
└── recipes-ros-controller/
    ├── ipcs-stub-test/ipcs-stub-test_0.1.0.bb
    ├── controller_gateway/
    │   ├── controller-gateway_0.1.0.bb
    │   └── files/offline/
    └── src/controller_gateway/
        ├── CMakeLists.txt
        ├── package.xml
        ├── main.cpp
        ├── northbound_transport/
        │   ├── CMakeLists.txt
        │   ├── include/
        │   ├── src/
        │   └── test/
        └── southbound_transport/
            ├── CMakeLists.txt
            ├── README.md
            ├── include/southbound_transport.hpp
            └── ipcs/
                ├── include/ipcs_transport.hpp
                ├── config/output/
                └── stub_test/
```

保留完整的 `src/controller_gateway/`。`main.cpp` 调用北向 ROS 2 入口，北向子目录带有自己的 CMake 构建规则。[南向独立测试](src/controller_gateway/southbound_transport/README.md)由 `ipcs-stub-test` 配方单独编译。升级时请用完整新目录替换已备份的旧目录，避免混入旧的 `src/`、`include/` 和 `test/`。

若 `meta-test/conf/layer.conf` 已有 `${LAYERDIR}/recipes-*/*/*.bb` 即可发现，无需重复添加。只有没有匹配规则时才追加以下一行。若曾为旧版追加过带 `controller_ws/` 的专用规则，移除该旧规则。

```bitbake
BBFILES += "${LAYERDIR}/recipes-ros-controller/*/*.bb"
```

## 2. 构建离线安装包

在内网已初始化的构建终端执行。沿用本板的 MACHINE 和现有 Humble 层。确认只发现一份来自 meta-test 的 0.1.0 配方。

```bash
bitbake-layers show-recipes controller-gateway
bitbake-getvar -r controller-gateway --value ROS_DISTRO
bitbake-getvar -r controller-gateway --value TARGET_ARCH
bitbake controller-gateway
out=$(bitbake-getvar -r controller-gateway --value DEPLOY_DIR_IMAGE)
printf '%s\n' "$out"
(cd "$out" && sha256sum -c controller-gateway-0.1.0.tar.gz.sha256)
```

预期 ROS 发行版为 `humble`，ARM64 板的目标架构为 `aarch64`。配方用 `${THISDIR}/../src` 和 `files/offline/` 本地取源。构建机须已有 `ament-cmake-native`、`rclcpp`、`rcl-interfaces`、`std-msgs` 的配方和离线依赖。程序依赖系统 Humble，不附带整套 ROS。

## 3. 交付主控板

将同一次构建的两个文件一起传到匹配的板子。

- `controller-gateway-0.1.0.tar.gz`
- `controller-gateway-0.1.0.tar.gz.sha256`

通常位于 `tmp/deploy/images/<machine>/`。无需改镜像或安装包管理器。主控板解压后先看 `README.md`，不要直接执行本源码目录里的 `install.sh`。仅需重跑部署任务时执行 `bitbake -c deploy controller-gateway`。
