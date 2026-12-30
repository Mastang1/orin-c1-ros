# controller-gateway 单串口测试

```sh
# 安装
pkg=controller-gateway-0.1.0
sha256sum -c "$pkg.tar.gz.sha256" && tar -xzf "$pkg.tar.gz" && cd "$pkg" && sh ./install.sh

# 已加载 ROS 2 Humble 后执行
. /opt/controller/setup.sh
export ROS_LOCALHOST_ONLY=1 ROS_DOMAIN_ID=68
/opt/controller/current/lib/controller_gateway/controller_gateway_node >/dev/null 2>&1 &
pid=$!

ros2 topic echo /controller/out/feedback_frame --once
ros2 topic hz /controller/out/feedback_frame  # 约 50 Hz，Ctrl+C 结束测速
```

```sh
kill "$pid"  # 停止节点
```

卸载（可选）`sh ./uninstall.sh`
