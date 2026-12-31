#!/usr/bin/env python3
"""Local R680A Humble integration tests. Business topics are always isolated."""

import argparse
import os
import signal
import statistics
import struct
import subprocess
import tempfile
import time
import tty
from contextlib import ExitStack
from functools import reduce
from operator import xor
from pathlib import Path

import rclpy
from ament_index_python.packages import get_package_prefix
from geometry_msgs.msg import Twist
from nav_msgs.msg import Odometry
from rclpy.qos import HistoryPolicy, QoSProfile
from sensor_msgs.msg import Imu, Range
from std_msgs.msg import Bool, Float32, Float32MultiArray, Int8, UInt16
from std_msgs.msg import UInt8MultiArray as Frame

from check_orin import ROOT, verify, working_files

DRIVER = "turn_on_wheeltec_robot"
ROBOT = "wheeltec_robot_node"
GATEWAY = "controller_gateway"
COMMAND_TOPIC = "/controller/in/command_frame"
FEEDBACK_TOPIC = "/controller/out/feedback_frame"
INPUTS = {"cmd_vel": Twist, "arm_cmd": Float32MultiArray, "set_rgb_color": Frame,
          "robot_recharge_flag": Int8, "chassis_security": Int8, "lift_column_height": UInt16}
OUTPUTS = {"odom": Odometry, "imu/data_raw": Imu, "PowerVoltage": Float32,
           "ultrasonic_data_A": Range, "robot_charging_flag": Bool}
QOS = QoSProfile(history=HistoryPolicy.KEEP_ALL)
STOP = bytes.fromhex("7b 00 00 00 00 00 00 00 00 7b 7d")
FOLD = bytes.fromhex("aa 00 00 06 22 01 87 00 08 bb 7d")


def packet(body, tail=0x7D):
    return body + bytes([reduce(xor, body), tail])


def feedback(x=0, y=0, z=0):
    return packet(struct.pack(">BB10h", 0x7B, 0, x, y, z, 0, 0, 16384, 0, 0, 0, 24000))


def cmd(a=0, b=0, x=0, y=0, z=0, tail=0x7D):
    return packet(struct.pack(">BBB3h", 0x7B, a, b, x, y, z), tail)


def binary(package, name):
    return Path(get_package_prefix(package)) / "lib" / package / name


def stop_process(proc):
    if proc.poll() is None:
        proc.send_signal(signal.SIGINT)
        try:
            proc.wait(timeout=7)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
            raise


class Trial:
    """A fresh ROS graph prefix per trial. The vendor executable only sees a new PTY."""

    def __init__(self, stack, logs, mode, vendor, default_topics):
        self.mode = mode
        self.stack = stack
        self.logs = logs
        self.frames = []
        self.timeline = stack.enter_context((logs / (mode + ".tsv")).open("w"))
        self.timeline.write("time_ns\tevent\tvalue\n")
        self.up = []
        self.times = []
        self.raw_times = []
        self.events = {key: [] for key in OUTPUTS}
        self.namespace = f"/r680a_test_{os.getpid()}_{mode}/"
        self.node = rclpy.create_node("check_" + mode)
        stack.callback(self.node.destroy_node)
        self.pubs = {k: self.node.create_publisher(t, self.namespace + k, 10)
                     for k, t in INPUTS.items()}
        for key, kind in OUTPUTS.items():
            self.node.create_subscription(kind, self.namespace + key, self.events[key].append, 100)

        self.master = None
        self.last_feed = 0
        self.stream = bytearray()
        self.env = os.environ.copy()
        if mode == "loop" and default_topics:
            # Only a deliberate test on an unused local domain can use the real names.
            self.pump(1.0)
            if self.node.get_node_names_and_namespaces() != [(self.node.get_name(), "/")]:
                raise RuntimeError("Default-topic test requires an empty local ROS domain")
            command, feedback_topic = COMMAND_TOPIC, FEEDBACK_TOPIC
            self.env.pop("R680A_FRAME_TX", None)
            self.env.pop("R680A_FRAME_RX", None)
        else:
            command = self.namespace + "command_frame"
            feedback_topic = self.namespace + "feedback_frame"
            self.env.update(R680A_FRAME_TX=command, R680A_FRAME_RX=feedback_topic)
        args = [str(binary(DRIVER, ROBOT)), "--ros-args"]
        if mode == "vendor":
            self.master, slave = os.openpty()
            stack.callback(os.close, self.master)
            stack.callback(os.close, slave)
            tty.setraw(slave)
            os.set_blocking(self.master, False)
            self.pty = os.ttyname(slave)
            args = ["strace", "-D", "-ttt", "-y", "-xx", "-e", "trace=write",
                    "-o", str(logs / "serial.trace"), str(vendor), "--ros-args",
                    "-p", f"usart_port_name:={self.pty}"]
        else:
            self.node.create_subscription(Frame, command, self.receive, QOS)
            if mode == "loop":
                self.node.create_subscription(Frame, feedback_topic, self.observe, QOS)
                executable = binary(GATEWAY, "controller_gateway_node")
                if b"R680A_SIM_TX_FILE" not in executable.read_bytes():
                    raise RuntimeError("Expected a simulation build, refusing to launch the board node")
                self.env.update(R680A_SIMULATE="1", R680A_SIM_TX_FILE=str(logs / "south.bin"))
                self.gateway = self.launch("controller", [str(executable)])
                self.wait(lambda: len(self.up) >= 3, "initial stationary feedback")
            else:
                self.source = self.node.create_publisher(Frame, feedback_topic, QOS)
        for name in (*INPUTS, *OUTPUTS):
            args.extend(["-r", f"/{name}:={self.namespace}{name}"])
        self.driver = self.launch(mode, args)
        self.wait(lambda: all(p.get_subscription_count() == 1 for p in self.pubs.values()),
                  "command subscriptions")
        if mode == "replay":
            self.wait(lambda: self.source.get_subscription_count() == 1, "replay link")
        else:
            self.wait(lambda: len(self.events["odom"]) >= 5, "initial odometry")
        self.pump(0.2)
        assert not self.frames, "unsolicited command"
        if mode == "loop":
            for topic, sender, receiver in ((command, "r680a_frame_port", GATEWAY),
                                            (feedback_topic, GATEWAY, "r680a_frame_port")):
                pubs = self.node.get_publishers_info_by_topic(topic)
                subs = self.node.get_subscriptions_info_by_topic(topic)
                peers = [s for s in subs if s.node_name != self.node.get_name()]
                assert [p.node_name for p in pubs] == [sender], (topic, pubs)
                assert [s.node_name for s in peers] == [receiver], (topic, peers)
                assert all(e.node_namespace == "/" and e.topic_type == "std_msgs/msg/UInt8MultiArray"
                           for e in pubs + peers), topic
                print(f"{topic}: {sender} -> {receiver} OK")

    def launch(self, name, args):
        log = self.stack.enter_context((self.logs / (name + ".log")).open("wb"))
        proc = subprocess.Popen(args, stdout=log, stderr=subprocess.STDOUT, env=self.env,
                                start_new_session=True)
        self.stack.callback(stop_process, proc)
        return proc

    def record(self, event, value):
        self.timeline.write(f"{time.time_ns()}\t{event}\t{value}\n")

    def receive(self, msg):
        assert not msg.layout.dim and not msg.layout.data_offset
        self.frames.append(bytes(msg.data))
        self.record("tx", self.frames[-1].hex(" "))

    def observe(self, msg):
        self.times.append(time.monotonic())
        self.raw_times.append(time.clock_gettime(time.CLOCK_MONOTONIC_RAW))
        assert not msg.layout.dim and not msg.layout.data_offset
        self.up.append(bytes(msg.data))
        self.record("rx", self.up[-1].hex(" "))

    def tick(self):
        if self.master is not None:
            now = time.monotonic()
            if now - self.last_feed >= 0.02:
                os.write(self.master, feedback())
                self.last_feed = now
            try:
                self.stream.extend(os.read(self.master, 4096))
            except BlockingIOError:
                pass
            while len(self.stream) >= 11:
                self.frames.append(bytes(self.stream[:11]))
                self.record("pty", self.frames[-1].hex(" "))
                del self.stream[:11]
        rclpy.spin_once(self.node, timeout_sec=0.005)

    def pump(self, seconds):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            self.tick()

    def wait(self, ready, label, timeout=5.0):
        end = time.monotonic() + timeout
        while not ready():
            if time.monotonic() > end:
                raise TimeoutError(f"{self.mode}: {label}, {len(self.frames)} writes, see {self.logs}")
            self.tick()

    def send(self, key, value, *expected):
        before = len(self.frames)
        msg = value if key == "cmd_vel" else INPUTS[key](data=value)
        self.record("input", key)
        self.pubs[key].publish(msg)
        self.wait(lambda: len(self.frames) >= before + len(expected), key)
        self.pump(0.1 if not expected else 0.04)
        observed = self.frames[before:]
        assert observed == list(expected), (key, observed, expected)

    def motion(self, x=0, y=0, z=0):
        msg = Twist()
        msg.linear.x, msg.linear.y, msg.angular.z = x / 1000, y / 1000, z / 1000
        before = len(self.events["odom"])
        self.send("cmd_vel", msg, cmd(x=x, y=y, z=z))
        if self.mode == "loop":
            def matches():
                for odom in self.events["odom"][before:]:
                    v = odom.twist.twist
                    if all(abs(a - b / 1000) < 1e-5 for a, b in zip(
                            (v.linear.x, v.linear.y, v.angular.z), (x, y, z))):
                        return True
                return False

            self.wait(matches, "velocity feedback")
            assert feedback(x, y, z) in self.up

    def exercise(self):
        self.send("arm_cmd", [0.5, 0., 0., 0.], bytes.fromhex("AA 01 F4 00 00 00 00 00 5F BB 00"))
        self.send("arm_cmd", [0.5, 0., 0., 0.])
        self.send("arm_cmd", [0.505, 0., 0., 0.])
        for _ in range(3):
            self.motion(250)
        if self.mode == "loop":
            assert self.events["odom"][-1].pose.pose.position.x > 0
        self.motion(-125, 125)
        self.motion(z=-500)
        self.motion()
        if self.mode == "loop":
            self.pump(0.15)
            pos = self.events["odom"][-1].pose.pose.position
            assert pos.z < 0 and pos.y > 0
            assert pos == self.events["odom"][-3].pose.pose.position
        self.send("arm_cmd", [0.5, 0., 0., 1.], bytes.fromhex("AA 01 F4 00 00 00 00 01 5E BB 7D"))
        self.send("set_rgb_color", [1, 2, 3])
        self.send("set_rgb_color", [1, 10, 20, 30], packet(bytes([123, 4, 1, 10, 20, 30, 0, 0, 0])))
        self.send("lift_column_height", 300, cmd(5, 0, 300))
        self.send("robot_recharge_flag", 1, cmd(1, 0xA1))
        self.send("robot_recharge_flag", 0, cmd(1, 0xA0), STOP)
        self.send("chassis_security", 1, cmd(0, 0xB1), cmd(0, 1))
        self.send("chassis_security", 0, cmd(0, 0xB0), STOP)
        assert self.events["PowerVoltage"][-1].data == 24.0
        assert abs(self.events["imu/data_raw"][-1].linear_acceleration.z - 9.8) < 0.01

    def replay(self):
        def feed(buf):
            self.source.publish(Frame(data=list(buf)))

        odom = self.events["odom"]
        frame = feedback(250)
        # First complete packet only synchronizes the original parser.
        feed(feedback() + frame[:5])
        self.pump(0.15)
        assert not odom
        self.pubs["chassis_security"].publish(Int8(data=1))
        self.wait(lambda: len(self.frames) == 2, "callbacks during read timeout", 3)
        assert self.frames == [cmd(0, 0xB1, tail=0), cmd(0, 1)]
        self.pump(0.25)
        assert not odom
        feed(b"")
        feed(frame[5:11])
        feed(frame[11:])
        self.wait(lambda: len(odom) == 1, "resume split frame")
        assert abs(odom[0].twist.twist.linear.x - 0.25) < 1e-6
        feed(frame[:22] + b"\x00\x7d")
        self.pump(0.12)
        assert len(odom) == 1
        distances = packet(struct.pack(">B8H", 0xFA, 1250, 0, 0, 0, 0, 0, 0, 0), 0xFC)
        charging = packet(bytes([0x7C, 0, 100, 2, 1, 1]), 0x7F)
        feed(distances + charging + feedback(-125) + feedback())
        self.wait(lambda: len(odom) == 3 and self.events["ultrasonic_data_A"]
                  and self.events["robot_charging_flag"], "19/8/24/24 byte stream")
        assert abs(self.events["ultrasonic_data_A"][-1].range - 1.25) < 1e-6
        assert self.events["robot_charging_flag"][-1].data
        assert abs(odom[1].twist.twist.linear.x + 0.125) < 1e-6
        assert odom[2].twist.twist.linear.x == 0
        for index in range(4, 13):
            feed(feedback())
            self.wait(lambda: len(odom) == index, "voltage cadence")
            self.pump(0.015)
            assert len(self.events["PowerVoltage"]) == int(index == 12)
        print("Replay: split, timeout, resumed bytes, empty, bad BCC, range, charge, voltage OK")

    def finish(self):
        before = len(self.frames)
        self.record("input", "SIGINT")
        self.driver.send_signal(signal.SIGINT)
        self.wait(lambda: self.driver.poll() is not None, "driver exit", 7)
        self.pump(0.2)
        assert self.driver.returncode == 0, self.driver.returncode
        assert self.frames[before:] == [STOP, FOLD], self.frames[before:]
        if self.mode == "loop":
            stop_process(self.gateway)
            assert self.gateway.returncode == 0
            # Compare actual South.send writes, including duplicate commands and shutdown tails.
            log = (self.logs / "controller.log").read_text()
            assert "Invalid " not in log and "failed" not in log and "RX id=" not in log and "TX id=" not in log, log
            sent = (self.logs / "south.bin").read_bytes()
            assert sent == b"".join(self.frames), "Southbound TX differs from the ROS commands"
            print(f"Southbound TX: {len(self.frames)} identical 11-byte writes")
            assert not any(len(f) != 24 or f[-1] != 0x7D or f[0] != 0x7B
                           or reduce(xor, f[:-1]) != 0 for f in self.up)
            for name, stamps in [("monotonic", self.times), ("raw", self.raw_times)]:
                rate = (len(stamps) - 1) / (stamps[-1] - stamps[0])
                gaps = [1000 * (b - a) for a, b in zip(stamps, stamps[1:])]
                print(f"{len(stamps)} frames, {name}: {rate:.2f} Hz, "
                      f"median {statistics.median(gaps):.2f} ms, max {max(gaps):.2f} ms")
                if name == "raw":
                    assert 45 < rate < 55, "Unexpected feedback rate on the raw monotonic clock"
        if self.mode == "vendor":
            trace = (self.logs / "serial.trace").read_text()
            encoded = "".join(f"\\x{byte:02x}" for byte in self.pty.encode())
            lines = [s for s in trace.splitlines()
                     if f"<{self.pty}>" in s or f"<{encoded}>" in s]
            assert not self.stream and len(lines) == len(self.frames), lines
            for line, frame in zip(lines, self.frames):
                expected = "".join(f"\\x{byte:02x}" for byte in frame)
                assert f'"{expected}", 11)' in line and line.endswith("= 11"), line
        else:
            log = (self.logs / (self.mode + ".log")).read_text()
            assert "ROS 2 frame port TX=" in log
            assert "timed out waiting" not in log and "write failed" not in log
        (self.logs / (self.mode + ".hex")).write_text(
            "".join(frame.hex(" ") + "\n" for frame in self.frames))
        print(f"{self.mode}: {len(self.frames)} writes, including final stop and arm fold OK")
        return self.frames


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vendor", type=Path, help="Optional clean vendor binary for PTY comparison")
    parser.add_argument("--default-topics", action="store_true",
                        help="Check the two default frame topics on an unused local ROS domain")
    args = parser.parse_args()
    if not __debug__ or os.environ.get("ROS_LOCALHOST_ONLY") != "1" or not os.environ.get("ROS_DOMAIN_ID"):
        raise SystemExit("Use unoptimized Python, ROS_LOCALHOST_ONLY=1 and a dedicated ROS_DOMAIN_ID")
    if verify(working_files(ROOT)) != "ros-port" or b"ROS 2 frame port TX=" not in binary(
            DRIVER, ROBOT).read_bytes():
        raise SystemExit("Expected the ROS 2 adapter in both source and installed driver")
    if args.vendor and (not args.vendor.is_file() or Path("/dev/wheeltec_controller").exists()
                        or args.vendor.name != ROBOT or b"ROS 2 frame port TX=" in args.vendor.read_bytes()):
        raise SystemExit("Expected a clean vendor executable and no physical controller")
    for package, side in ((DRIVER, "orin_ws"), (GATEWAY, "controller_ws")):
        prefix = ROOT / side / "install" / package
        if Path(get_package_prefix(package)).resolve() != prefix:
            raise SystemExit(f"Unexpected {package} install, expected {prefix}")
    log_root = ROOT / "log"
    log_root.mkdir(exist_ok=True)
    logs = Path(tempfile.mkdtemp(prefix="loop-", dir=log_root))
    os.environ["ROS_LOG_DIR"] = str(logs / "ros")
    print(f"Logs: {logs}", flush=True)
    rclpy.init(args=[])
    try:
        results = {}
        for mode in (["vendor"] if args.vendor else []) + ["loop", "replay"]:
            with ExitStack() as stack:
                trial = Trial(stack, logs, mode, args.vendor, args.default_topics)
                if mode == "replay":
                    trial.replay()
                else:
                    trial.exercise()
                results[mode] = trial.finish()
        if args.vendor:
            assert results["vendor"] == results["loop"]
            print("Vendor PTY write calls == ROS 2 messages == controller receipts, byte for byte")
    finally:
        rclpy.shutdown()


if __name__ == "__main__":
    main()
