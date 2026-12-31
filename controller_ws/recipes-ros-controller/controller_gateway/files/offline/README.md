# controller-gateway 单串口测试

请先确认安装包类型。默认构建只有在设置 `R680A_SIMULATE=1` 后才模拟底盘。IPCS 版本直接访问板端设备，请先检查匹配的 UIO 模块、权限、CM7 固件与独占通道，实板测试不要使用模拟流程。

```sh
# 安装
pkg=controller-gateway-0.1.0
sha256sum -c "$pkg.tar.gz.sha256" && tar -xzf "$pkg.tar.gz" && cd "$pkg" && sh ./install.sh

# 已加载 ROS 2 Humble 后执行
. /opt/controller/setup.sh
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
# 以下为隔离的模拟测试，确认启动标识为 simulation (50 Hz)
R680A_SIMULATE=1 /opt/controller/current/lib/controller_gateway/controller_gateway_node &
pid=$!

ros2 topic echo /controller/out/feedback_frame --once
ros2 topic hz /controller/out/feedback_frame  # 约 50 Hz，Ctrl+C 结束测速
```

```sh
kill "$pid"  # 停止节点
```

实板完成准备后，在加载环境的终端执行 `ros2 run controller_gateway controller_gateway_node`，应显示 `Southbound: IPCS`。有效下行逐帧送往 CM7，上行仅发布实际收到的有效反馈。无数据不发帧，校验失败打印完整十六进制报文。按 Ctrl+C 停止。

卸载（可选）`sh ./uninstall.sh`
