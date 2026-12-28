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

Evidence is written to docs/experiments/alert-test-artifacts/ by default so the
original P1 (p1-test-artifacts/), P1-R (p1r-test-artifacts/), UI-stage
(ui-test-artifacts/), SQLite-stage (sqlite-test-artifacts/) and irrigation-stage
(irrigation-test-artifacts/) evidence is preserved unchanged. Environment variables
PLANTCARE_INTEGRATION_ART / _SHOT / _CONTAINER / _PORT override the output
directory, screenshot name and temporary broker settings.

Only resources created by this script are cleaned up (the temporary container
and its data directory). The existing purrwatch-mosquitto container on port
1883 is never touched. Stdlib only.
"""

from __future__ import annotations

import json
import os
import re
import shutil
import socket
import sqlite3
import subprocess
import sys
import tempfile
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
SIM_EXE = (DESKTOP / "tests" / "build" / "irrigation_simulator" / "release"
           / "plantcare-irrigation-simulator.exe")
# Defaults write to the current P6 alert-stage evidence directory and a
# dedicated temporary container name so preserved historical evidence
# (p1-test-artifacts/, p1r-test-artifacts/, ui-test-artifacts/,
# sqlite-test-artifacts/, irrigation-test-artifacts/) is never overwritten.
ART = Path(os.environ.get(
    "PLANTCARE_INTEGRATION_ART", str(ROOT / "docs" / "experiments" / "alert-test-artifacts")))
SHOT_NAME = os.environ.get("PLANTCARE_INTEGRATION_SHOT", "alert-ui-mainwindow.png")
QT_BIN = Path(r"A:\QT\5.15.2\mingw81_64\bin")
MINGW_BIN = Path(r"A:\QT\Tools\mingw810_64\bin")
DOCKER = Path(os.environ.get("DOCKER_EXE", r"C:\Program Files\Docker\Docker\resources\bin\docker.exe"))

HOST = "127.0.0.1"
BROKER_PORT = int(os.environ.get("PLANTCARE_INTEGRATION_PORT", "18883"))
BROKER_NAME = os.environ.get("PLANTCARE_INTEGRATION_CONTAINER", "plantcare-alert-mosquitto-test")
BROKER_IMAGE = "eclipse-mosquitto:2"

RESULTS: list[tuple[bool, str, str]] = []

# The desktop app is started with an explicit --database path inside a fresh
# temporary directory so the formal per-user database is never created or
# modified by this integration run. Session 1 and Session 2 share the same
# temporary database to prove real-process restart recovery.
DB_DIR: Path | None = None
DB_PATH: Path | None = None


def start_app(args: list[str], stdout_path: Path) -> subprocess.Popen:
    if DB_PATH is None:
        raise RuntimeError("temporary integration database path was not initialized")
    args = [*args, "--database", str(DB_PATH)]
    return _start_app(args, stdout_path)


def query_db(sql: str, params: tuple = ()) -> list[tuple]:
    if DB_PATH is None or not DB_PATH.exists():
        return []
    con = sqlite3.connect(str(DB_PATH))
    try:
        return con.execute(sql, params).fetchall()
    finally:
        con.close()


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


def _start_app(args: list[str], stdout_path: Path) -> subprocess.Popen:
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
    screenshot = ART / SHOT_NAME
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
            lambda t: ("[状态] 已连接" in t and t.count("[订阅] 成功") >= 5
                       and "数据库已就绪" in t),
            10.0,
            "UI connected, 5 subscriptions confirmed, SQLite ready",
        )
        record(True, "app_connects_local_broker", "log: [状态] 已连接 — 已连接 · 127.0.0.1:18883")
        record("数据库已就绪" in text and "schema v3" in text and "SQLite WAL" in text,
               "app_sqlite_database_ready_in_ui_log",
               "startup log replayed database path and init result")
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

        # ---- SQLite persistence checks against the temporary database ----
        # Only the two valid telemetry messages (hardware seq=101, simulation
        # seq=102) may be stored; the stale seq=102 replay and every rejected
        # message must be absent.
        rows = query_db(
            "SELECT device_id, source, timestamp, seq, temperature, air_humidity,"
            " light, soil_moisture, has_temperature, has_air_humidity, has_light,"
            " has_soil_moisture FROM telemetry_records ORDER BY id")
        record(len(rows) == 2, "sqlite_persisted_only_valid_telemetry",
               f"telemetry rows={len(rows)} expected=2")
        if len(rows) == 2:
            hw, sim = rows[0], rows[1]
            record(hw[0] == "PLANT_HW_001" and hw[1] == "hardware"
                   and hw[2] == 1798272000 and hw[3] == 101
                   and hw[4] == 26.5 and hw[5] == 65.2 and hw[6] == 720.0
                   and hw[7] is None and hw[8] == 1 and hw[9] == 1 and hw[10] == 1
                   and hw[11] == 0,
                   "sqlite_hardware_telemetry_soil_is_null",
                   "PLANT_HW_001 seq=101 stored, soil_moisture NULL / has_soil_moisture=0")
            record(sim[0] == "PLANT_SIM_001" and sim[1] == "simulation"
                   and sim[2] == 1798272000 and sim[3] == 102
                   and sim[4] == 25.0 and sim[5] == 60.0 and sim[6] == 500.0
                   and sim[7] == 32.5 and sim[8] == 1 and sim[9] == 1 and sim[10] == 1
                   and sim[11] == 1,
                   "sqlite_simulation_telemetry_persisted_with_source",
                   "PLANT_SIM_001 seq=102 stored with source=simulation and 4 fields")
        record(query_db("SELECT COUNT(*) FROM telemetry_records WHERE seq = 102 AND device_id = 'PLANT_SIM_001'")[0][0] == 1,
               "sqlite_stale_seq_not_duplicated",
               "stale PLANT_SIM_001 seq=102 replay did not add a row")
        record(query_db("SELECT COUNT(*) FROM telemetry_records WHERE device_id = 'PLANT_HW_001' AND soil_moisture IS NULL")[0][0] == 1,
               "sqlite_null_soil_checked_in_sql", "hardware soil_moisture IS NULL")
        schema_version = query_db("PRAGMA user_version")[0][0]
        record(schema_version == 3, "sqlite_schema_version_3", f"user_version={schema_version}")
        tables = [r[0] for r in query_db(
            "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name")]
        record(tables == ["alarm_records", "irrigation_records", "plants", "telemetry_records",
                          "threshold_config"],
               "sqlite_required_tables_present", f"tables={tables}")
        indexes = [r[0] for r in query_db(
            "SELECT name FROM sqlite_master WHERE type='index' AND name LIKE 'idx_%' ORDER BY name")]
        record(indexes == ["idx_alarm_device_timestamp", "idx_alarm_timestamp",
                           "idx_irrigation_command_id", "idx_irrigation_device_timestamp",
                           "idx_irrigation_timestamp", "idx_plants_name",
                           "idx_telemetry_device_timestamp", "idx_telemetry_source_timestamp",
                           "idx_telemetry_timestamp"],
               "sqlite_indexes_present", f"indexes={len(indexes)}")
        irrigation_columns = [r[0] for r in query_db(
            "SELECT name FROM pragma_table_info('irrigation_records')")]
        record(all(col in irrigation_columns for col in (
                   "device_id", "command_id", "mode", "ack_result", "failure_reason")),
               "sqlite_irrigation_v2_columns_present",
               "device_id/command_id/mode/ack_result/failure_reason exist in irrigation_records")
        alarm_columns = [r[0] for r in query_db(
            "SELECT name FROM pragma_table_info('alarm_records')")]
        record(all(col in alarm_columns for col in (
                   "device_id", "alarm_type", "event", "level", "source",
                   "soil_moisture", "threshold", "message")),
               "sqlite_alarm_v3_columns_present",
               "alarm_records has device/type/event/level/source/soil_moisture/threshold/message")
        record(query_db("SELECT COUNT(*) FROM threshold_config WHERE id = 1")[0][0] == 1,
               "sqlite_default_thresholds_written_on_first_run",
               "threshold_config row id=1 exists after first app launch")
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
            lambda t: ("[状态] 已连接" in t and t.count("[订阅] 成功") >= 5
                       and "已加载遥测历史总计 2 条" in t),
            10.0,
            "UI connected before outage and restored 2 telemetry rows from SQLite",
        )
        record(True, "reconnect_initial_connect", "connected + 5 subscriptions")
        record("已从本地数据库加载已保存的养护阈值" in text,
               "restart_session_loaded_persisted_thresholds",
               "fresh process loaded threshold_config written by session 1")
        record("已加载遥测历史总计 2 条" in text,
               "restart_session_loaded_persisted_telemetry",
               "fresh process restored both telemetry rows from SQLite")
        record("已加载灌溉记录 0 条" in text and "已加载植物档案 0 份" in text,
               "restart_session_loaded_irrigation_and_plants",
               "startup load logs present for irrigation and plants")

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
        rows = query_db(
            "SELECT device_id, source, seq, soil_moisture, has_soil_moisture"
            " FROM telemetry_records ORDER BY id")
        record(len(rows) == 3 and rows[2][0] == "PLANT_AFTER_RECONNECT_001"
               and rows[2][1] == "simulation" and rows[2][2] == 1
               and rows[2][3] == 30.0 and rows[2][4] == 1,
               "sqlite_history_appended_across_restart",
               f"telemetry rows after session 2={len(rows)}; newest device={rows[-1][0] if rows else 'n/a'}")
        heartbeat_rows = query_db(
            "SELECT COUNT(*) FROM telemetry_records WHERE device_id = 'PLANT_RECONNECT_001'")[0][0]
        record(heartbeat_rows == 0, "sqlite_heartbeat_not_saved_as_telemetry",
               "heartbeat-only device has no telemetry_records row")
    finally:
        stop_app(proc)
        transcript.close()



def start_sim(args: list[str], stdout_path: Path) -> subprocess.Popen:
    fh = stdout_path.open("w", encoding="utf-8", errors="replace")
    proc = subprocess.Popen(
        [str(SIM_EXE), *args],
        env=child_env(None),
        stdout=fh,
        stderr=subprocess.STDOUT,
    )
    proc._stdout_file = fh  # type: ignore[attr-defined]
    return proc


def sim_args(device: str, sim_log: Path, soil: float, quit_ms: int) -> list[str]:
    return [
        "--host", HOST,
        "--port", str(BROKER_PORT),
        "--device-id", device,
        "--soil-moisture", str(soil),
        "--heartbeat-interval-ms", "500",
        "--telemetry-interval-ms", "500",
        "--log-file", str(sim_log),
        "--quit-after-ms", str(quit_ms),
    ]


def wait_sim_ready(sim_log: Path) -> str:
    return wait_log(
        sim_log,
        lambda t: ("已连接 Broker" in t and "已订阅 command Topic" in t
                   and "发布模拟遥测" in t),
        10.0,
        "simulator connected, subscribed command topic and publishing telemetry",
    )


def latest_irrigation_row(device: str) -> tuple | None:
    rows = query_db(
        "SELECT id, device_id, command_id, timestamp, trigger_type, duration, result,"
        " source, mode, ack_result, failure_reason FROM irrigation_records"
        " WHERE device_id = ? ORDER BY id DESC LIMIT 1", (device,))
    return rows[0] if rows else None


def irrigation_control_sessions() -> None:
    print("\n=== Session 3: MQTT irrigation control closed loop (manual/auto/restart) ===",
          flush=True)
    device = "PLANT_SIM_IRR_001"

    # ---- 3a: manual start -> ACK -> simulated duration completes -> SQLite ----
    ui_log = ART / "ui-irrigation-manual.log"
    app_stdout = ART / "ui-irrigation-manual.stdout.log"
    sim_log = ART / "sim-irrigation-manual.log"
    sim_stdout = ART / "sim-irrigation-manual.stdout.log"
    screenshot = ART / "sqlite-irrigation-manual.png"
    for stale in (ui_log, app_stdout, sim_log, sim_stdout, screenshot):
        if stale.exists():
            stale.unlink()
    sim_proc = None
    app_proc = None
    try:
        sim_proc = start_sim(sim_args(device, sim_log, 35.0, 45000), sim_stdout)
        sim_text = wait_sim_ready(sim_log)
        record(True, "simulator_independent_process_ready",
               "standalone console process connected, subscribed command topic, published telemetry")
        record("source=simulation" in sim_text and "不代表真实硬件" in sim_text,
               "simulator_marked_as_simulation",
               "simulator log marks source=simulation and not real hardware")

        app_proc = start_app([
            "--host", HOST,
            "--port", str(BROKER_PORT),
            "--client-id", "plantcare-irrigation-manual",
            "--autoconnect",
            "--database", str(DB_PATH),
            "--log-file", str(ui_log),
            "--page", "irrigation",
            "--screenshot", str(screenshot),
            "--screenshot-delay-ms", "12000",
            "--quit-after-ms", "14500",
            "--irrigation-device", device,
            "--irrigation-duration", "2",
            "--irrigation-start-after-ms", "6000",
        ], app_stdout)
        ui_text = wait_log(
            ui_log,
            lambda t: ("[状态] 已连接" in t and "数据库已就绪" in t
                       and "已发布启动命令" in t and "收到匹配 ACK" in t
                       and "模拟灌溉时长完成" in t and "灌溉记录已写入 SQLite" in t),
            20.0,
            "manual irrigation command -> ACK -> duration complete -> SQLite",
        )
        sim_text = wait_log(
            sim_log,
            lambda t: ("收到合法命令" in t and "action=start" in t and "mode=manual" in t
                       and "duration=2s" in t and "已发布 ACK" in t and "result=success" in t),
            10.0,
            "simulator received manual start command and published success ACK",
        )
        command_match = re.search(
            r"已发布启动命令.*?command_id=(irr-[0-9A-Za-z-]+)", ui_text)
        command_id = command_match.group(1) if command_match else ""
        record(bool(command_id), "app_published_command_with_unique_command_id",
               f"command_id={command_id or 'missing'}")
        record(f"command_id={command_id}" in sim_text,
               "simulator_received_matching_command_id",
               "simulator log contains the same command_id published by the app")
        record("收到匹配 ACK" in ui_text and "result=success" in ui_text,
               "app_correlated_matching_ack_success",
               "app matched ACK by command_id/device and recorded result=success")
        record("模拟灌溉执行中" in ui_text and "模拟灌溉时长完成" in ui_text,
               "app_state_transitions_waiting_executing_succeeded",
               "log shows waiting ACK -> executing -> simulated duration complete")
        record("已发布 ACK" in sim_text and "topic=plantcare/v1/device/"
               f"{device}/ack" in sim_text,
               "simulator_published_ack_on_ack_topic",
               "simulator ACK published on plantcare/v1/device/{device_id}/ack")
        row = latest_irrigation_row(device)
        record(row is not None, "sqlite_manual_irrigation_record_written",
               "irrigation_records row persisted for simulated device")
        if row is not None:
            (_id, dev, cmd, ts, trigger, duration, result, source,
             mode, ack_result, failure_reason) = row
            record(dev == device and cmd == command_id and mode == "manual"
                   and duration == 2 and ack_result == "success"
                   and source == "simulation" and failure_reason == ""
                   and "模拟" in trigger and "执行成功" in result and "模拟" in result,
                   "sqlite_manual_irrigation_record_fields",
                   f"device={dev} command_id={cmd} mode={mode} duration={duration} "
                   f"ack={ack_result} source={source}")
        rc = app_proc.wait(timeout=25)
        record(rc == 0, "manual_irrigation_app_exited_normally", f"exit_code={rc}")
        record(screenshot.exists() and screenshot.stat().st_size > 15000,
               "manual_irrigation_ui_screenshot_saved",
               f"path={screenshot.name} size={screenshot.stat().st_size if screenshot.exists() else 0}")
    finally:
        stop_app(app_proc)
        stop_app(sim_proc)

    # ---- 3b: manual start + manual stop through MQTT command + ACK ----
    ui_log = ART / "ui-irrigation-stop.log"
    app_stdout = ART / "ui-irrigation-stop.stdout.log"
    sim_log = ART / "sim-irrigation-stop.log"
    sim_stdout = ART / "sim-irrigation-stop.stdout.log"
    screenshot = ART / "sqlite-irrigation-stop.png"
    for stale in (ui_log, app_stdout, sim_log, sim_stdout, screenshot):
        if stale.exists():
            stale.unlink()
    sim_proc = None
    app_proc = None
    try:
        sim_proc = start_sim(sim_args(device, sim_log, 35.0, 45000), sim_stdout)
        wait_sim_ready(sim_log)
        app_proc = start_app([
            "--host", HOST,
            "--port", str(BROKER_PORT),
            "--client-id", "plantcare-irrigation-stop",
            "--autoconnect",
            "--database", str(DB_PATH),
            "--log-file", str(ui_log),
            "--page", "irrigation",
            "--screenshot", str(screenshot),
            "--screenshot-delay-ms", "11500",
            "--quit-after-ms", "14000",
            "--irrigation-device", device,
            "--irrigation-duration", "8",
            "--irrigation-start-after-ms", "6000",
            "--irrigation-stop-after-ms", "8000",
        ], app_stdout)
        ui_text = wait_log(
            ui_log,
            lambda t: ("已发布启动命令" in t and "收到匹配 ACK" in t
                       and "模拟灌溉执行中" in t and "已发布停止命令" in t
                       and "action=stop result=success" in t
                       and "灌溉记录已写入 SQLite" in t),
            20.0,
            "manual start -> executing -> stop command -> stop ACK -> record",
        )
        sim_text = wait_log(
            sim_log,
            lambda t: ("收到有效 stop 命令" in t and "模拟水泵已停止" in t
                       and "已发布 ACK" in t and "action=stop" in t
                       and "result=success" in t),
            10.0,
            "simulator received stop command and ACKed success",
        )
        stop_match = re.search(
            r"已发布停止命令.*?command_id=(irr-[0-9A-Za-z-]+)", ui_text)
        stop_id = stop_match.group(1) if stop_match else ""
        record(bool(stop_id), "app_published_stop_command_via_mqtt",
               f"stop command_id={stop_id or 'missing'}")
        record(bool(stop_id) and f"command_id={stop_id}" in sim_text,
               "simulator_stopped_simulated_pump_and_acked",
               "simulator received the stop command, stopped the simulated pump and ACKed success")
        record("已停止（停止命令 ACK 成功，仅模拟）" in ui_text,
               "app_recorded_stop_success_after_ack",
               "app only recorded stop success after matching stop ACK")
        row = latest_irrigation_row(device)
        record(row is not None and row[2] == stop_id and row[8] == "manual"
               and row[9] == "success" and "已停止" in row[6] and "模拟" in row[6]
               and row[7] == "simulation" and row[5] == 8,
               "sqlite_manual_stop_record_persisted",
               f"latest row command_id={row[2] if row else 'none'} "
               f"ack={row[9] if row else 'none'} result={row[6] if row else 'none'}")
        rc = app_proc.wait(timeout=25)
        record(rc == 0, "manual_stop_app_exited_normally", f"exit_code={rc}")
        record(screenshot.exists() and screenshot.stat().st_size > 15000,
               "manual_stop_ui_screenshot_saved",
               f"path={screenshot.name} size={screenshot.stat().st_size if screenshot.exists() else 0}")
    finally:
        stop_app(app_proc)
        stop_app(sim_proc)

    # ---- 3c: automatic irrigation triggered by low simulated soil_moisture ----
    ui_log = ART / "ui-irrigation-auto.log"
    app_stdout = ART / "ui-irrigation-auto.stdout.log"
    sim_log = ART / "sim-irrigation-auto.log"
    sim_stdout = ART / "sim-irrigation-auto.stdout.log"
    screenshot = ART / "sqlite-irrigation-auto.png"
    for stale in (ui_log, app_stdout, sim_log, sim_stdout, screenshot):
        if stale.exists():
            stale.unlink()
    sim_proc = None
    app_proc = None
    try:
        sim_proc = start_sim(sim_args(device, sim_log, 20.0, 45000), sim_stdout)
        wait_sim_ready(sim_log)
        app_proc = start_app([
            "--host", HOST,
            "--port", str(BROKER_PORT),
            "--client-id", "plantcare-irrigation-auto",
            "--autoconnect",
            "--database", str(DB_PATH),
            "--log-file", str(ui_log),
            "--page", "irrigation",
            "--screenshot", str(screenshot),
            "--screenshot-delay-ms", "11000",
            "--quit-after-ms", "13500",
            "--auto-irrigation", "on",
            "--auto-duration", "2",
            "--auto-cooldown", "30",
            "--auto-max-duration", "30",
            "--auto-soil-max-age", "15",
        ], app_stdout)
        ui_text = wait_log(
            ui_log,
            lambda t: ("触发自动灌溉" in t and "soil_moisture=20.0%" in t
                       and "mode=automatic" in t and "已发布启动命令" in t
                       and "收到匹配 ACK" in t and "模拟灌溉时长完成" in t
                       and "灌溉记录已写入 SQLite" in t),
            20.0,
            "automatic irrigation triggered by soil_moisture below lower threshold",
        )
        sim_text = wait_log(
            sim_log,
            lambda t: ("收到合法命令" in t and "action=start" in t
                       and "mode=automatic" in t and "duration=2s" in t
                       and "已发布 ACK" in t and "result=success" in t),
            10.0,
            "simulator received automatic start command and ACKed success",
        )
        record("触发自动灌溉" in ui_text and "soil_moisture=20.0%" in ui_text,
               "auto_policy_triggered_by_soil_moisture_below_min",
               "automatic policy triggered from fresh soil_moisture below lower limit")
        record("action=start" in sim_text and "mode=automatic" in sim_text
               and "duration=2s" in sim_text,
               "auto_command_published_with_mode_automatic",
               "simulator received start command mode=automatic duration=2")
        record("已发布启动命令" in ui_text and ui_text.count("已发布启动命令") == 1,
               "auto_policy_no_repeat_trigger_after_success",
               f"start commands issued={ui_text.count('已发布启动命令')} (expected 1 within run)")
        # The low simulated soil moisture (20% < 25%) also raises the local
        # drought alarm, persisted to alarm_records and shown in the UI log.
        alarm_text = wait_log(
            ui_log,
            lambda t: ("缺水告警" in t and "仅模拟土壤湿度" in t
                       and "低于下限 25.0%" in t
                       and "告警记录已写入 SQLite" in t
                       and "type=water_shortage" in t and "event=triggered" in t),
            10.0,
            "drought alarm triggered from simulated soil_moisture below lower limit",
        )
        record("缺水告警" in alarm_text and "仅模拟土壤湿度" in alarm_text,
               "drought_alarm_triggered_by_soil_moisture",
               "water shortage alarm raised from simulated soil_moisture 20.0% < lower limit 25.0%")
        alarm_rows = query_db(
            "SELECT id, device_id, alarm_type, event, level, source, soil_moisture,"
            " threshold, message FROM alarm_records ORDER BY id DESC LIMIT 1")
        alarm_row = alarm_rows[0] if alarm_rows else None
        record(alarm_row is not None and alarm_row[1] == device
               and alarm_row[2] == "water_shortage" and alarm_row[3] == "triggered"
               and alarm_row[4] == "warning" and alarm_row[5] == "simulation"
               and alarm_row[6] == 20.0 and alarm_row[7] == 25.0
               and "缺水告警" in alarm_row[8] and "模拟" in alarm_row[8],
               "sqlite_drought_alarm_record_persisted",
               f"alarm row device={alarm_row[1] if alarm_row else 'none'} "
               f"type={alarm_row[2] if alarm_row else 'none'} "
               f"soil={alarm_row[6] if alarm_row else 'none'} threshold={alarm_row[7] if alarm_row else 'none'}")
        row = latest_irrigation_row(device)
        record(row is not None and row[8] == "automatic" and row[9] == "success"
               and row[5] == 2 and row[7] == "simulation"
               and "自动" in row[4] and "执行成功" in row[6] and "模拟" in row[6],
               "sqlite_auto_irrigation_record_persisted",
               f"latest row mode={row[8] if row else 'none'} "
               f"ack={row[9] if row else 'none'} duration={row[5] if row else 'none'}")
        auto_count = query_db(
            "SELECT COUNT(*) FROM irrigation_records WHERE device_id = ? AND mode = 'automatic'",
            (device,))[0][0]
        record(auto_count == 1, "sqlite_auto_record_count_is_one",
               f"automatic records for {device}={auto_count}")
        rc = app_proc.wait(timeout=25)
        record(rc == 0, "auto_irrigation_app_exited_normally", f"exit_code={rc}")
        record(screenshot.exists() and screenshot.stat().st_size > 15000,
               "auto_irrigation_ui_screenshot_saved",
               f"path={screenshot.name} size={screenshot.stat().st_size if screenshot.exists() else 0}")
    finally:
        stop_app(app_proc)
        stop_app(sim_proc)

    # ---- 3d: fresh process restores persisted irrigation history ----
    before_count = query_db("SELECT COUNT(*) FROM irrigation_records")[0][0]
    alarm_count = query_db("SELECT COUNT(*) FROM alarm_records")[0][0]
    ui_log = ART / "ui-irrigation-restart.log"
    app_stdout = ART / "ui-irrigation-restart.stdout.log"
    screenshot = ART / "sqlite-irrigation-restart.png"
    for stale in (ui_log, app_stdout, screenshot):
        if stale.exists():
            stale.unlink()
    app_proc = None
    try:
        app_proc = start_app([
            "--database", str(DB_PATH),
            "--log-file", str(ui_log),
            "--page", "irrigation",
            "--screenshot", str(screenshot),
            "--screenshot-delay-ms", "1500",
            "--quit-after-ms", "3000",
        ], app_stdout)
        ui_text = wait_log(
            ui_log,
            lambda t: ("数据库已就绪" in t
                       and f"已加载灌溉记录 {before_count} 条" in t
                       and f"已加载告警记录 {alarm_count} 条" in t
                       and "已从本地数据库加载已保存的养护阈值" in t),
            10.0,
            "fresh process restored persisted irrigation and alarm history",
        )
        record(f"已加载灌溉记录 {before_count} 条" in ui_text and before_count >= 3,
               "restart_session_restored_irrigation_history",
               f"loaded irrigation records={before_count} (manual success + stop + automatic)")
        record(f"已加载告警记录 {alarm_count} 条" in ui_text and alarm_count >= 2,
               "restart_session_restored_alarm_history",
               f"loaded alarm records={alarm_count} (external MQTT alarm + drought trigger persisted)")
        rc = app_proc.wait(timeout=15)
        record(rc == 0, "irrigation_restart_app_exited_normally", f"exit_code={rc}")
        after_count = query_db("SELECT COUNT(*) FROM irrigation_records")[0][0]
        record(after_count == before_count, "restart_did_not_clear_irrigation_history",
               f"rows before={before_count} after={after_count}")
        after_alarm_count = query_db("SELECT COUNT(*) FROM alarm_records")[0][0]
        record(after_alarm_count == alarm_count, "restart_did_not_clear_alarm_history",
               f"alarm rows before={alarm_count} after={after_alarm_count}")
        record(screenshot.exists() and screenshot.stat().st_size > 15000,
               "irrigation_restart_ui_screenshot_saved",
               f"path={screenshot.name} size={screenshot.stat().st_size if screenshot.exists() else 0}")
    finally:
        stop_app(app_proc)


def main() -> int:
    global DB_DIR, DB_PATH
    print(f"DOCKER={DOCKER}")
    print(f"APP_EXE={APP_EXE}")
    print(f"PUB_EXE={PUB_EXE}")
    print(f"SIM_EXE={SIM_EXE}")
    print(f"ART={ART}")
    for exe in (APP_EXE, PUB_EXE, SIM_EXE):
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

    # Isolated per-run database; removed in finally so no state leaks between runs.
    DB_DIR = Path(tempfile.mkdtemp(prefix="plantcare-sqlite-integration-"))
    DB_PATH = DB_DIR / "plantcare-integration.db"
    print(f"TEMP_DB={DB_PATH}")

    error = None
    try:
        cleanup_broker()  # only removes our own named test container if left over
        start_broker(conf, data_dir)
        session1_messaging()
        save_broker_log(ART / "broker-session1.log")
        session2_reconnect()
        save_broker_log(ART / "broker.log")
        irrigation_control_sessions()
        save_broker_log(ART / "broker-irrigation.log")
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
        if DB_DIR is not None:
            shutil.rmtree(DB_DIR, ignore_errors=True)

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
