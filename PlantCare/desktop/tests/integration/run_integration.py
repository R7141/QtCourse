#!/usr/bin/env python3
"""PlantCare P1-R MQTT foundation integration test (P1 regression + P1-R sensor semantics).

Orchestrates, against an isolated temporary Mosquitto container
(name plantcare-p1-mosquitto-test, host port 127.0.0.1:18883, own data dir):

  Session 1: real PlantCare.exe (Qt Widgets) + external publisher process
             - connect, subscribe 5 topics, receive/parse valid messages,
               hardware telemetry (temperature/air_humidity/light, no soil_moisture)
               & simulation telemetry (four fields, soil_moisture independent),
               invalid JSON, missing field, unknown msg_type, topic/device mismatch,
               stale seq ignored, old "humidity" field rejected, invalid
               air_humidity / soil_moisture types rejected, hardware soil_moisture
               rejected, UI log file + UI screenshot.
  Session 2: broker stop -> UI detects connection loss and enters reconnect
             -> broker start -> UI reconnects and re-subscribes -> external
             publisher message is received again.

Evidence is written to docs/experiments/p1r-test-artifacts/ so the original
P1 evidence in p1-test-artifacts/ is preserved unchanged.

Only resources created by this script are cleaned up (the temporary container
and its data directory). The existing purrwatch-mosquitto container on port
1883 is never touched. Stdlib only.
"""

from __future__ import annotations

import json
import os
import shutil
import socket
import subprocess
import sys
import time
import traceback
from pathlib import Path

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    sys.stderr.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

ROOT = Path(__file__).resolve().parents[3]
DESKTOP = ROOT / "desktop"
APP_EXE = DESKTOP / "build" / "app" / "release" / "PlantCare.exe"
PUB_EXE = DESKTOP / "tests" / "build" / "test_publisher" / "release" / "plantcare-test-publisher.exe"
ART = ROOT / "docs" / "experiments" / "p1r-test-artifacts"
QT_BIN = Path(r"A:\QT\5.15.2\mingw81_64\bin")
MINGW_BIN = Path(r"A:\QT\Tools\mingw810_64\bin")
DOCKER = Path(os.environ.get("DOCKER_EXE", r"C:\Program Files\Docker\Docker\resources\bin\docker.exe"))

HOST = "127.0.0.1"
BROKER_PORT = 18883
BROKER_NAME = "plantcare-p1-mosquitto-test"
BROKER_IMAGE = "eclipse-mosquitto:2"

RESULTS: list[tuple[bool, str, str]] = []


def record(ok: bool, name: str, detail: str = "") -> None:
    RESULTS.append((ok, name, detail))
    print(f"[{'PASS' if ok else 'FAIL'}] {name}" + (f" | {detail}" if detail else ""), flush=True)


def child_env(qpa_platform: str | None = None) -> dict[str, str]:
    env = os.environ.copy()
    env["PATH"] = f"{QT_BIN};{MINGW_BIN};" + env.get("PATH", "")
    env["QT_ASSUME_STDERR_HAS_CONSOLE"] = "1"
    if qpa_platform:
        env["QT_QPA_PLATFORM"] = qpa_platform
    else:
        env.pop("QT_QPA_PLATFORM", None)
    return env


def wait_port(host: str, port: int, timeout: float = 10.0) -> bool:
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with socket.create_connection((host, port), timeout=0.5):
                return True
        except OSError:
            time.sleep(0.2)
    return False


def read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except FileNotFoundError:
        return ""


def wait_log(path: Path, predicate, timeout: float, description: str) -> str:
    deadline = time.time() + timeout
    last = ""
    while time.time() < deadline:
        last = read_text(path)
        if predicate(last):
            return last
        time.sleep(0.15)
    raise AssertionError(
        f"timeout waiting for log condition: {description} (file={path})\n"
        f"----- last log ({len(last)} chars) -----\n{last[-4000:]}"
    )


def count_after(text: str, marker: str, needle: str) -> int:
    idx = text.rfind(marker)
    if idx < 0:
        return 0
    return text[idx:].count(needle)


def docker(*args: str, timeout: float = 40.0) -> subprocess.CompletedProcess:
    cp = subprocess.run(
        [str(DOCKER), *args],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    return cp


def write_broker_config() -> Path:
    ART.mkdir(parents=True, exist_ok=True)
    conf = ART / "broker-test.conf"
    # Inside the container the listener must be reachable through Docker port
    # publishing; the host side is published ONLY on 127.0.0.1:18883.
    conf.write_text(
        "listener 1883 0.0.0.0\n"
        "allow_anonymous true\n"
        "persistence true\n"
        "persistence_location /mosquitto/data/\n"
        "log_dest stdout\n"
        "log_type all\n",
        encoding="utf-8",
    )
    return conf


def start_broker(conf: Path, data_dir: Path) -> None:
    data_dir.mkdir(parents=True, exist_ok=True)
    # No --rm here: the container is stopped and restarted during the outage
    # test, then removed explicitly in cleanup_broker().
    cp = docker(
        "run", "-d", "--name", BROKER_NAME,
        "-p", f"{HOST}:{BROKER_PORT}:1883",
        "-v", f"{conf.as_posix()}:/mosquitto/config/mosquitto.conf:ro",
        "-v", f"{data_dir.as_posix()}:/mosquitto/data",
        BROKER_IMAGE,
    )
    if cp.returncode != 0:
        raise RuntimeError(f"docker run failed: {cp.stdout}\n{cp.stderr}")
    if not wait_port(HOST, BROKER_PORT, 15.0):
        raise RuntimeError("temporary Mosquitto port 18883 did not open")


def stop_broker() -> None:
    cp = docker("stop", "-t", "5", BROKER_NAME, timeout=30.0)
    if cp.returncode != 0:
        raise RuntimeError(f"docker stop failed: {cp.stdout}\n{cp.stderr}")


def restart_broker() -> None:
    cp = docker("start", BROKER_NAME, timeout=30.0)
    if cp.returncode != 0:
        raise RuntimeError(f"docker start failed: {cp.stdout}\n{cp.stderr}")
    if not wait_port(HOST, BROKER_PORT, 15.0):
        raise RuntimeError("temporary Mosquitto port 18883 did not reopen after restart")


def cleanup_broker() -> None:
    try:
        docker("rm", "-f", BROKER_NAME, timeout=30.0)
    except Exception:
        pass


def save_broker_log(target: Path) -> None:
    try:
        cp = docker("logs", BROKER_NAME, timeout=20.0)
        target.write_text((cp.stdout or "") + (cp.stderr or ""), encoding="utf-8")
    except Exception as exc:  # pragma: no cover - evidence only
        target.write_text(f"failed to read broker logs: {exc}\n", encoding="utf-8")


def start_app(args: list[str], stdout_path: Path) -> subprocess.Popen:
    fh = stdout_path.open("w", encoding="utf-8", errors="replace")
    # Use the default Windows QPA platform: text rendering in screenshots
    # needs the system font database (the offscreen plugin renders no glyphs).
    proc = subprocess.Popen(
        [str(APP_EXE), *args],
        env=child_env(None),
        stdout=fh,
        stderr=subprocess.STDOUT,
    )
    proc._stdout_file = fh  # type: ignore[attr-defined]
    return proc


def stop_app(proc: subprocess.Popen | None) -> None:
    if proc is None:
        return
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=5)
    fh = getattr(proc, "_stdout_file", None)
    if fh is not None:
        fh.close()


def publish(transcript, topic: str, payload: str, qos: int = 1) -> str:
    cp = subprocess.run(
        [str(PUB_EXE), HOST, str(BROKER_PORT), topic, payload, str(qos)],
        env=child_env(),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=15,
    )
    entry = (
        f"$ plantcare-test-publisher {HOST} {BROKER_PORT} {topic} <{len(payload.encode('utf-8'))} bytes> qos={qos}\n"
        f"{cp.stdout}{cp.stderr}"
    )
    transcript.write(entry)
    transcript.flush()
    if cp.returncode != 0:
        raise RuntimeError(f"external publisher failed rc={cp.returncode}\n{entry}")
    return cp.stdout


def envelope(device_id: str, msg_type: str, timestamp: int, seq: int, source: str,
             payload: dict) -> str:
    return json.dumps(
        {
            "device_id": device_id,
            "msg_type": msg_type,
            "timestamp": timestamp,
            "seq": seq,
            "source": source,
            "payload": payload,
        },
        ensure_ascii=False,
        separators=(",", ":"),
    )


def session1_messaging() -> None:
    print("\n=== Session 1: messaging, parsing, rejection, UI log & screenshot ===", flush=True)
    ui_log = ART / "ui-messaging.log"
    app_stdout = ART / "ui-messaging.stdout.log"
    screenshot = ART / "p1-ui-mainwindow.png"
    transcript = (ART / "publisher-transcript.log").open("w", encoding="utf-8")
    for stale in (ui_log, app_stdout, screenshot):
        if stale.exists():
            stale.unlink()

    proc = None
    try:
        proc = start_app(
            [
                "--host", HOST,
                "--port", str(BROKER_PORT),
                "--client-id", "plantcare-p1-ui-messaging",
                "--autoconnect",
                "--log-file", str(ui_log),
                "--screenshot", str(screenshot),
                "--screenshot-delay-ms", "11000",
                "--quit-after-ms", "12500",
            ],
            app_stdout,
        )

        text = wait_log(
            ui_log,
            lambda t: "[状态] 已连接" in t and t.count("[订阅] 成功") >= 5,
            10.0,
            "UI connected and 5 subscriptions confirmed",
        )
        record(True, "app_connects_local_broker", "log: [状态] 已连接 — 已连接 · 127.0.0.1:18883")
        record(text.count("[订阅] 成功") >= 5, "app_subscribes_5_topics",
               f"subscribed lines={text.count('[订阅] 成功')}")
        for filt in (
            "plantcare/v1/device/+/telemetry",
            "plantcare/v1/device/+/status",
            "plantcare/v1/device/+/heartbeat",
            "plantcare/v1/device/+/ack",
            "plantcare/v1/system/alarm",
        ):
            record(f"filter={filt}" in text, "subscription_filter_confirmed", filt)

        # ---- P1-R valid telemetry: hardware (no soil_moisture) + simulation (4 fields) ----
        publish(transcript, "plantcare/v1/device/PLANT_HW_001/telemetry",
                envelope("PLANT_HW_001", "telemetry", 1798272000, 101, "hardware",
                         {"temperature": 26.5, "air_humidity": 65.2, "light": 720}))
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                envelope("PLANT_SIM_001", "telemetry", 1798272000, 102, "simulation",
                         {"temperature": 25.0, "air_humidity": 60.0, "light": 500,
                          "soil_moisture": 32.5}))
        # ---- status + heartbeats ----
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/status",
                envelope("PLANT_SIM_001", "status", 1798272065, 103, "simulation",
                         {"online": True}))
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/heartbeat",
                envelope("PLANT_SIM_001", "heartbeat", 1798272070, 104, "simulation",
                         {"uptime_s": 120}))
        publish(transcript, "plantcare/v1/device/PLANT_HW_001/heartbeat",
                envelope("PLANT_HW_001", "heartbeat", 1798272071, 102, "hardware",
                         {"uptime_s": 60}))
        # ---- stale seq (102 <= last accepted 104): parsed but ignored for state ----
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                envelope("PLANT_SIM_001", "telemetry", 1798272066, 102, "simulation",
                         {"temperature": 99.9, "air_humidity": 99.9}))
        # ---- invalid JSON ----
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                '{"device_id":"PLANT_SIM_001",')
        # ---- missing required field: seq ----
        missing_seq = json.loads(envelope("PLANT_SIM_001", "telemetry", 1798272080, 110,
                                          "simulation", {"temperature": 25.0, "air_humidity": 60.0}))
        missing_seq.pop("seq")
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                json.dumps(missing_seq, separators=(",", ":")))
        # ---- unknown msg_type ----
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                envelope("PLANT_SIM_001", "bogus", 1798272081, 111, "simulation",
                         {"temperature": 25.0, "air_humidity": 60.0}))
        # ---- topic device_id != payload device_id ----
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                envelope("OTHER_DEV_001", "telemetry", 1798272082, 112, "simulation",
                         {"temperature": 25.0, "air_humidity": 60.0}))
        # ---- topic suffix != msg_type ----
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                envelope("PLANT_SIM_001", "status", 1798272083, 113, "simulation",
                         {"online": True}))
        # ---- invalid source ----
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                envelope("PLANT_SIM_001", "telemetry", 1798272084, 114, "cloud",
                         {"temperature": 25.0}))
        # ---- P1-R sensor semantics: invalid types / deprecated field / hardware soil ----
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                envelope("PLANT_SIM_001", "telemetry", 1798272085, 115, "simulation",
                         {"temperature": 25.0, "air_humidity": "60.0", "light": 500,
                          "soil_moisture": 32.5}))
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                envelope("PLANT_SIM_001", "telemetry", 1798272086, 116, "simulation",
                         {"temperature": 25.0, "air_humidity": 60.0, "light": 500,
                          "soil_moisture": "32.5"}))
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/telemetry",
                envelope("PLANT_SIM_001", "telemetry", 1798272087, 117, "simulation",
                         {"temperature": 25.0, "humidity": 60.0, "light": 500,
                          "soil_moisture": 32.5}))
        publish(transcript, "plantcare/v1/device/PLANT_HW_001/telemetry",
                envelope("PLANT_HW_001", "telemetry", 1798272088, 118, "hardware",
                         {"temperature": 26.5, "air_humidity": 65.2, "light": 720,
                          "soil_moisture": 32.5}))
        # ---- valid ack + valid system alarm ----
        publish(transcript, "plantcare/v1/device/PLANT_SIM_001/ack",
                envelope("PLANT_SIM_001", "ack", 1798272089, 105, "simulation",
                         {"command_id": "cmd-0001", "result": "accepted"}))
        publish(transcript, "plantcare/v1/system/alarm",
                envelope("PLANT_SIM_001", "alarm", 1798272090, 106, "simulation",
                         {"level": "warning", "message": "soil moisture low"}))

        expected_markers = [
            "[接收] telemetry device=PLANT_HW_001 source=hardware seq=101 timestamp=1798272000",
            "[接收] telemetry device=PLANT_SIM_001 source=simulation seq=102 timestamp=1798272000",
            "[接收] status device=PLANT_SIM_001 source=simulation seq=103 timestamp=1798272065",
            "[接收] heartbeat device=PLANT_SIM_001 source=simulation seq=104 timestamp=1798272070",
            "[接收] heartbeat device=PLANT_HW_001 source=hardware seq=102 timestamp=1798272071",
            "[忽略] 旧序号消息 device=PLANT_SIM_001 seq=102 ≤ lastSeq=104",
            "[拒绝]",
            "JSON 格式非法",
            "缺少必需字段: seq",
            "不支持的消息类型: \"bogus\"",
            "Topic 设备 ID 与消息体 device_id 不一致",
            "Topic 消息类型与 msg_type 不一致",
            "source 必须为 hardware 或 simulation",
            "payload.air_humidity 必须为数值",
            "payload.soil_moisture 必须为数值",
            "字段 humidity 已弃用",
            "source=hardware 的遥测不允许包含 soil_moisture",
            "[接收] ack device=PLANT_SIM_001 source=simulation seq=105",
            "[接收] alarm device=PLANT_SIM_001 source=simulation seq=106",
            "[设备] PLANT_SIM_001 来源=simulation 状态=在线 序号=106",
            "[设备] PLANT_HW_001 来源=hardware 状态=在线 序号=102",
            "传感器[温度=26.5 ℃ 空气湿度=65.2 %RH 光照=720 lx 土壤湿度=暂无数据]",
            "传感器[温度=25.0 ℃ 空气湿度=60.0 %RH 光照=500 lx 土壤湿度=32.5 %]",
        ]
        text = wait_log(
            ui_log,
            lambda t: all(m in t for m in expected_markers),
            8.0,
            "all expected accept/reject/device log markers",
        )

        lines = text.splitlines()
        hw_rx = next(ln for ln in lines
                     if "[接收] telemetry device=PLANT_HW_001 source=hardware seq=101" in ln)
        sim_rx = next(ln for ln in lines
                      if "[接收] telemetry device=PLANT_SIM_001 source=simulation seq=102" in ln)
        hw_dev_lines = [ln for ln in lines if "[设备] PLANT_HW_001" in ln]
        sim_dev_lines = [ln for ln in lines if "[设备] PLANT_SIM_001" in ln]
        accepted_rx = [ln for ln in lines if "[接收]" in ln]

        # Per-requirement assertions on the UI log (from real broker messages).
        record('"temperature":26.5' in hw_rx and '"air_humidity":65.2' in hw_rx
               and '"light":720' in hw_rx and '"soil_moisture"' not in hw_rx
               and '"humidity"' not in hw_rx.replace('"air_humidity"', ""),
               "hardware_telemetry_received_without_soil_moisture",
               "PLANT_HW_001 hardware: temperature/air_humidity/light only")
        record('"temperature":25' in sim_rx and '"air_humidity":60' in sim_rx
               and '"light":500' in sim_rx and '"soil_moisture":32.5' in sim_rx,
               "simulation_telemetry_received_all_four_fields",
               "PLANT_SIM_001 simulation: temperature/air_humidity/light/soil_moisture")
        record("传感器[温度=26.5 ℃ 空气湿度=65.2 %RH 光照=720 lx 土壤湿度=暂无数据]" in "\n".join(hw_dev_lines)
               and not any("土壤湿度=32.5" in ln for ln in hw_dev_lines),
               "hardware_air_humidity_shown_and_no_soil_moisture",
               "hardware device log: air humidity 65.2 %RH, soil moisture 暂无数据 (never 0% / air humidity)")
        record("传感器[温度=25.0 ℃ 空气湿度=60.0 %RH 光照=500 lx 土壤湿度=32.5 %]" in "\n".join(sim_dev_lines),
               "simulation_air_humidity_and_soil_moisture_shown_separately",
               "simulation device log: air humidity 60.0 %RH, soil moisture 32.5 % (independent)")
        record(not any('"humidity":' in ln for ln in accepted_rx),
               "deprecated_humidity_never_accepted",
               "no accepted [接收] line contains the old humidity key")
        record("source=simulation" in text and "source=hardware" in text and "来源=simulation" in text
               and "来源=hardware" in text,
               "hardware_and_simulation_sources_recognized", "log source=... and device table source")
        record("JSON 格式非法" in text, "invalid_json_rejected", "reason=JSON 格式非法")
        record("缺少必需字段: seq" in text, "missing_required_field_rejected",
               "reason=缺少必需字段: seq")
        record("不支持的消息类型: \"bogus\"" in text, "unknown_msg_type_ignored",
               "reason=不支持的消息类型: bogus")
        record("Topic 设备 ID 与消息体 device_id 不一致" in text, "topic_device_mismatch_rejected",
               "topic=PLANT_SIM_001 payload=OTHER_DEV_001")
        record("Topic 消息类型与 msg_type 不一致" in text, "topic_type_mismatch_rejected",
               "topic=telemetry msg_type=status")
        record("source 必须为 hardware 或 simulation" in text, "invalid_source_rejected",
               "source=cloud")
        record("payload.air_humidity 必须为数值" in text, "invalid_air_humidity_type_rejected",
               "air_humidity=\"60.0\"")
        record("payload.soil_moisture 必须为数值" in text, "invalid_soil_moisture_type_rejected",
               "soil_moisture=\"32.5\"")
        record("字段 humidity 已弃用" in text, "deprecated_humidity_field_rejected",
               "old field humidity is not treated as soil moisture")
        record("source=hardware 的遥测不允许包含 soil_moisture" in text,
               "hardware_with_soil_moisture_rejected",
               "PLANT_HW_001 hardware telemetry carrying soil_moisture")
        record(text.count("[拒绝]") == 10, "exactly_ten_messages_rejected",
               f"reject lines={text.count('[拒绝]')}")
        record("[忽略] 旧序号消息 device=PLANT_SIM_001 seq=102 ≤ lastSeq=104" in text,
               "stale_seq_ignored", "seq=102 <= lastSeq=104")
        record("[设备] PLANT_SIM_001 来源=simulation 状态=在线 序号=106" in text
               and "[设备] PLANT_HW_001 来源=hardware 状态=在线 序号=102" in text,
               "device_state_source_and_online_updated",
               "PLANT_SIM_001 online seq=106; PLANT_HW_001 online seq=102")
        # The stale message (99.9 values) must not have changed device state.
        record(bool(sim_dev_lines)
               and not any("99.9" in ln for ln in sim_dev_lines)
               and "来源=simulation" in sim_dev_lines[-1]
               and "序号=106 " in sim_dev_lines[-1]
               and "原因=alarm" in sim_dev_lines[-1]
               and not any("来源=hardware" in ln for ln in sim_dev_lines),
               "stale_message_did_not_overwrite_state",
               "PLANT_SIM_001 stays simulation; final accepted seq=106 (alarm); stale seq=102 (99.9) not applied")

        # Wait for the screenshot timer and automatic quit.
        rc = proc.wait(timeout=25)
        record(rc == 0, "ui_process_exited_normally", f"exit_code={rc}")
        record(screenshot.exists() and screenshot.stat().st_size > 15000,
               "ui_screenshot_saved",
               f"path={screenshot.name} size={screenshot.stat().st_size if screenshot.exists() else 0}")

        app_out = read_text(app_stdout)
        record(True, "ui_stdout_captured", f"bytes={len(app_out)}")
    finally:
        stop_app(proc)
        transcript.close()


def session2_reconnect() -> None:
    print("\n=== Session 2: broker outage detection and reconnect ===", flush=True)
    ui_log = ART / "ui-reconnect.log"
    app_stdout = ART / "ui-reconnect.stdout.log"
    transcript = (ART / "publisher-reconnect-transcript.log").open("w", encoding="utf-8")
    for stale in (ui_log, app_stdout):
        if stale.exists():
            stale.unlink()

    proc = None
    try:
        proc = start_app(
            [
                "--host", HOST,
                "--port", str(BROKER_PORT),
                "--client-id", "plantcare-p1-ui-reconnect",
                "--autoconnect",
                "--log-file", str(ui_log),
                "--quit-after-ms", "60000",
            ],
            app_stdout,
        )
        text = wait_log(
            ui_log,
            lambda t: "[状态] 已连接" in t and t.count("[订阅] 成功") >= 5,
            10.0,
            "UI connected before outage",
        )
        record(True, "reconnect_initial_connect", "connected + 5 subscriptions")

        publish(transcript, "plantcare/v1/device/PLANT_RECONNECT_001/heartbeat",
                envelope("PLANT_RECONNECT_001", "heartbeat", 1798300000, 1, "simulation",
                         {"uptime_s": 5}))
        wait_log(ui_log, lambda t: "[接收] heartbeat device=PLANT_RECONNECT_001 source=simulation seq=1" in t,
                 5.0, "pre-outage heartbeat received")
        record(True, "reconnect_pre_outage_message_received", "PLANT_RECONNECT_001 heartbeat seq=1")

        print("  stopping temporary broker ...", flush=True)
        stop_broker()
        text = wait_log(
            ui_log,
            lambda t: "[状态] 连接异常，等待重连" in t,
            15.0,
            "UI detects broker outage and enters reconnect wait",
        )
        record(True, "broker_outage_detected_by_ui",
               "log: [状态] 连接异常，等待重连 — <reason>；<ms> ms 后重连")

        # Let at least one reconnect attempt fail while the broker is down.
        wait_log(ui_log, lambda t: ("正在重新连接" in t or "连接失败" in t) and "[状态] 连接异常，等待重连" in t,
                 8.0, "reconnect attempt while broker down")
        record(True, "reconnect_attempt_while_broker_down_logged", "log contains 正在重新连接 / 连接失败")

        print("  restarting temporary broker ...", flush=True)
        restart_broker()
        text = wait_log(
            ui_log,
            lambda t: "重新连接成功" in t and "[状态] 已连接" in t,
            25.0,
            "UI reconnects after broker restart",
        )
        record(True, "broker_recovery_reconnected", "log: [状态] 已连接 — 重新连接成功 · 127.0.0.1:18883")

        text = wait_log(
            ui_log,
            lambda t: count_after(t, "重新连接成功", "[订阅] 成功") >= 5,
            8.0,
            "5 subscriptions re-confirmed after reconnect",
        )
        record(True, "subscriptions_reestablished_after_reconnect",
               f"subscribe lines after reconnect={count_after(text, '重新连接成功', '[订阅] 成功')}")

        publish(transcript, "plantcare/v1/device/PLANT_AFTER_RECONNECT_001/telemetry",
                envelope("PLANT_AFTER_RECONNECT_001", "telemetry", 1798300100, 1, "simulation",
                         {"temperature": 26.1, "air_humidity": 58.0, "light": 420, "soil_moisture": 30.0}))
        wait_log(
            ui_log,
            lambda t: "[接收] telemetry device=PLANT_AFTER_RECONNECT_001 source=simulation seq=1" in t,
            5.0,
            "post-reconnect telemetry received",
        )
        record(True, "post_reconnect_telemetry_received",
               "PLANT_AFTER_RECONNECT_001 telemetry received after reconnect")
    finally:
        stop_app(proc)
        transcript.close()


def main() -> int:
    print(f"DOCKER={DOCKER}")
    print(f"APP_EXE={APP_EXE}")
    print(f"PUB_EXE={PUB_EXE}")
    print(f"ART={ART}")
    for exe in (APP_EXE, PUB_EXE):
        if not exe.exists():
            print(f"missing executable: {exe}", file=sys.stderr)
            return 2
    if not DOCKER.exists():
        print(f"missing docker cli: {DOCKER}", file=sys.stderr)
        return 2
    if wait_port(HOST, 18883, 0.2):
        print("port 18883 is already in use; refusing to interfere with an unknown service", file=sys.stderr)
        return 2

    conf = write_broker_config()
    data_dir = ART / "broker-test-data"
    if data_dir.exists():
        shutil.rmtree(data_dir)

    error = None
    try:
        cleanup_broker()  # only removes our own named test container if left over
        start_broker(conf, data_dir)
        session1_messaging()
        save_broker_log(ART / "broker-session1.log")
        session2_reconnect()
        save_broker_log(ART / "broker.log")
    except Exception as exc:  # noqa: BLE001
        error = f"{type(exc).__name__}: {exc}"
        print("\n*** integration test exception ***", file=sys.stderr)
        traceback.print_exc()
        try:
            save_broker_log(ART / "broker.log")
        except Exception:
            pass
    finally:
        cleanup_broker()
        if data_dir.exists():
            shutil.rmtree(data_dir, ignore_errors=True)

    failed = [r for r in RESULTS if not r[0]]
    summary_lines = [
        f"{'PASS' if ok else 'FAIL'} | {name} | {detail}" for ok, name, detail in RESULTS
    ]
    summary_lines.append(f"TOTAL={len(RESULTS)} PASS={len(RESULTS) - len(failed)} FAIL={len(failed)}")
    if error:
        summary_lines.append(f"ERROR={error}")
    (ART / "integration-summary.txt").write_text("\n".join(summary_lines) + "\n", encoding="utf-8")
    print("\n=== Integration summary ===")
    print("\n".join(summary_lines))
    return 0 if (error is None and not failed) else 1


if __name__ == "__main__":
    sys.exit(main())
