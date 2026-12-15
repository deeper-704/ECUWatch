"""Run measured acceptance scenarios against a fresh local monitor or an SSH tunnel."""
import argparse
import json
import platform
import socket
import os
import sys
import subprocess
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def request(port, command="snapshot"):
    with socket.create_connection(("127.0.0.1", port), timeout=2) as sock:
        sock.sendall((command + "\n").encode())
        with sock.makefile("rb") as stream:
            return json.loads(stream.readline())


def await_state(port, predicate, description):
    until = time.monotonic() + 6
    last = {}
    while time.monotonic() < until:
        try:
            last = request(port)
            if predicate(last):
                return last
        except ConnectionRefusedError:
            pass
        time.sleep(.02)
    raise AssertionError(f"{description}: {[(e['id'], e['status'], e['fault']) for e in last.get('ecus', [])]}")


def run(port, soak, local, require_qnx=False):
    def units(s):
        return {e["id"]: e for e in s["ecus"]}

    def healthy(s):
        return len(s["ecus"]) == 4 and all(e["status"] == "Healthy" for e in s["ecus"])

    def cmd(id_, action):
        result = request(port, f"control {id_} {action}")
        assert result.get("ok"), result

    first = await_state(port, healthy, "Initial registration")
    if require_qnx and (first["platform"], first["transport"]) != ("QNX 8.0", "Native message passing"):
        raise RuntimeError(f"Expected the native QNX monitor, received {first['platform']} / {first['transport']}")
    assert len({e["pid"] for e in first["ecus"]}) == 4
    assert "error" in request(port, "control arbitrary crash")
    assert "error" in request(port, "control brake unknown")
    baseline = len(first["reports"])
    heartbeat_trials = []
    for id_, action, reason in [
        ("engine", "crash", "Heartbeat timeout"), ("brake", "delay", "Deadline missed"),
        ("battery", "anomaly", "Sensor range"), ("steering", "loss", "Sequence gap"),
        ("brake", "freeze", "Heartbeat timeout"),
    ]:
        before = units(request(port))[id_]
        cmd(id_, action)
        bad = await_state(port, lambda s: units(s)[id_]["fault"] == reason, reason)
        ecu = units(bad)[id_]
        if action == "crash":
            assert ecu["pid"] == 0
        if action == "delay":
            assert ecu["misses"] > before["misses"]
        if action == "loss":
            assert ecu["gaps"] > before["gaps"]
        cmd(id_, "reset")
        ok = await_state(port, lambda s: healthy(s) and s["reports"][-1]["complete"], "Recovery")
        if action == "crash":
            assert units(ok)[id_]["pid"] != before["pid"]
        if action == "freeze":
            assert units(ok)[id_]["pid"] == before["pid"]
        if action in ("crash", "freeze"):
            assert ecu["status"] == "Offline"
            recovered = units(ok)[id_]
            heartbeat_trials.append({
                "ecu": id_, "action": action, "fault": ecu["fault"],
                "before_pid": before["pid"], "offline_pid": ecu["pid"], "recovered_pid": recovered["pid"],
                "offline_status": ecu["status"], "recovered_status": recovered["status"],
            })
        report = ok["reports"][-1]
        assert report["detection_ms"] is not None and report["recovery_ms"] > 0
        print(f"{id_:8} {action:8} detected {report['detection_ms']:8.2f} ms   recovered {report['recovery_ms']:8.2f} ms", flush=True)

    cmd("engine", "crash")
    cmd("battery", "anomaly")
    await_state(port, lambda s: units(s)["engine"]["status"] == "Offline" and
                units(s)["battery"]["fault"] == "Sensor range", "Concurrent faults")
    cmd("engine", "reset")
    cmd("battery", "reset")
    stable = await_state(port, healthy, "Concurrent recovery")
    load_measurement = None
    if local:
        load_start = request(port)
        workload = "import time\nend = time.monotonic() + 2\nwhile time.monotonic() < end: pass"
        subprocess.run([sys.executable, "-c", workload], check=True)
        load_end = request(port)
        load_measurement = {e["id"]: {"samples": e["samples"] - units(load_start)[e["id"]]["samples"],
                                      "deadline_misses": e["misses"] - units(load_start)[e["id"]]["misses"]}
                            for e in load_end["ecus"]}
        assert all(x["samples"] > 0 for x in load_measurement.values())
        stable = await_state(port, healthy, "Recovery after host load")
    start = time.monotonic()
    time.sleep(soak or .5)  # No dashboard or client connected during this interval.
    end = request(port)
    for e in end["ecus"]:
        assert e["samples"] > units(stable)[e["id"]]["samples"]
    faults = [e for e in end["events"] if e["id"] > stable["events"][-1]["id"] and e["level"] == "FAULT"]
    measurements = {}
    for e in end["ecus"]:
        window = sorted(e["latency"])
        def percentile(q):
            from math import ceil
            return window[ceil(q * len(window)) - 1]
        measurements[e["id"]] = {"samples_in_window": len(window), "rtt_p95_ms": percentile(.95),
                                  "rtt_p99_ms": percentile(.99), "deadline_misses_during_idle":
                                  e["misses"] - units(stable)[e["id"]]["misses"]}
    return {"runtime": first["platform"], "transport": first["transport"],
            "test_client_platform": platform.system() + "/" + platform.machine(),
            "dashboard_disconnected_seconds": round(time.monotonic()-start, 2),
            "fault_events_during_idle": len(faults), "idle_events_window_complete":
            end["events"][0]["id"] <= stable["events"][-1]["id"] + 1,
            "one_busy_host_process_2s": load_measurement, "telemetry": measurements,
            "heartbeat_trials": heartbeat_trials, "reports": end["reports"][baseline:]}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--target-port", type=int, help="test an existing monitor over loopback")
    parser.add_argument("--require-qnx", action="store_true", help="verify the native transport before injecting any fault")
    parser.add_argument("--soak", type=float, default=0)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.require_qnx and not args.target_port:
        parser.error("--require-qnx needs --target-port for the guest monitor")
    with tempfile.TemporaryDirectory() as tmp:
        child = None
        if args.target_port:
            port = args.target_port
        else:
            with socket.socket() as sock:
                sock.bind(("127.0.0.1", 0))
                port = sock.getsockname()[1]
            child = subprocess.Popen([ROOT / "build/host/ecu_monitor", str(port), Path(tmp)/"events.jsonl"])
        try:
            if child:
                # A stalled peer reads the heartbeat and withholds the reply.
                peer, client = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
                with peer, client:
                    with subprocess.Popen([ROOT / "build/host/virtual_ecu", "--type", "brake",
                                           str(os.getpid()), "-1"], stdin=client) as stalled:
                        peer.settimeout(2)
                        assert peer.recv(1024)
                        assert stalled.wait(timeout=2) == 1
            data = run(port, args.soak, child is not None, args.require_qnx)
        finally:
            if child:
                child.terminate()
                child.wait(timeout=5)
        if child:
            events = [json.loads(s) for s in (Path(tmp)/"events.jsonl").read_text().splitlines()]
            assert any(e["message"] == "Heartbeat timeout" for e in events)
        if args.output:
            args.output.write_text(json.dumps(data, indent=2) + "\n")
        print("Passed process isolation, five fault modes, recovery, simultaneous faults and disconnected monitoring.")


if __name__ == "__main__":
    main()
