# ECUWatch

ECUWatch lets an automotive software developer stop a simulated ECU, watch its heartbeat expire, restart it and measure how long recovery takes. Four C++17 processes generate engine, brake, battery and steering signals. A fifth process monitors them while a browser console shows the measurements and sends fault commands. The bench uses synthetic signals and has no vehicle interfaces.

**Verification status** — The host build, fault scenarios and browser workflow have run on Apple Silicon macOS. The QNX 8.0 build and QEMU runtime still need verification on a licensed SDP installation. The console identifies the running transport, and every exported test report records the runtime.

![Live host console showing an injected battery temperature anomaly](docs/dashboard-host.png)

## Run the local bench

Use macOS or Linux with a C++17 compiler, Make, Python 3.10 or newer, Node.js 20.19+ and npm. Run these commands from the project directory.

```sh
python3 -m venv .venv
.venv/bin/pip install -r backend/requirements.txt
make dashboard
make demo
```

Open **http://127.0.0.1:8000**. The launcher starts the monitor, four child processes and the dashboard bridge. Ctrl-C stops the session. A new launch starts a fresh session and writes diagnostic transitions to a timestamped file under `runs/`. For alternate ports, run `python3 scripts/demo.py --port 8010 --target-port 8766` after `make`.

### Try a fault

1. Wait until all four units show **Healthy**. Select **Battery ECU** and **Sensor anomaly**, then choose **Inject fault**.
2. Inspect the temperature. The simulated reading reaches 85 °C, beyond the configured 55 °C limit. The battery remains online while its health changes to **Degraded**.
3. Choose **Recover ECU**. After three consecutive valid heartbeats, open **Fault trials** for measured detection and recovery times.
4. Select **Engine ECU** and **Process crash**. Its heartbeats stop while the other units continue. Recover it and expand **Process and timing details** to see the new PID.
5. Use **Export session** to save the current signals, round-trip samples, diagnostic history and trial measurements as JSON.

## How the bench works

| Component | Responsibility |
| --- | --- |
| `core/virtual_ecu.cpp` | One simulator per OS process. Generates three signals, numbers releases, measures completed exchanges and applies the mode returned in each acknowledgement. |
| `core/transport.hpp` and `core/monitor.cpp` | On QNX, the supervisor creates a public kernel channel with `ChannelCreate`. Each child receives its parent PID and channel ID at launch, calls `ConnectAttach`, then exchanges `MsgSend` / `MsgReceive` / `MsgReply` messages. The receiver checks sender identity, message size, version and sequence. `TimerTimeout` bounds send and reply waits. A receive timeout lets the watchdog run even if every sender goes silent. On macOS/Linux, each managed child gets a Unix datagram socket pair. |
| `core/health.hpp` | Classifies observed heartbeat loss, sensor violations, sequence gaps and missed deadlines. Tracks each ECU independently and timestamps detection and recovery on the target. |
| `core/export.hpp` and monitor network thread | A bounded in-memory snapshot is copied under a mutex. Serialization, log writes and socket I/O run outside the measurement path. The control protocol accepts predefined ECU names and actions. |
| `backend/main.py` | FastAPI translates loopback TCP snapshots into a REST API and a WebSocket stream updated every 400 ms. It also serves the compiled React/TypeScript console. |
| `frontend/src/` | Shows ECU health, selected-unit signals and measured IPC traces. A disconnected browser retains the last snapshot with an explicit connection warning. |

### Timing and classification

| ECU | Period | Silent timeout after last heartbeat | Signals |
| --- | ---: | ---: | --- |
| Engine | 50 ms | 150 ms | Speed, coolant temperature, load |
| Brake | 20 ms | 60 ms | Pressure, pedal position, disc temperature |
| Battery | 100 ms | 300 ms | Voltage, temperature, charge |
| Steering | 20 ms | 60 ms | Angle, assist, torque |

All durations use a monotonic clock. A process gets a two-second startup window for its first heartbeat. Thereafter the watchdog checks for three missed periods, with a nominal 5 ms maximum receive wait. Scheduling affects actual detection time. Signal ranges are demonstration settings in `core/protocol.hpp`.

- **IPC round trip** is the interval from the worker starting its send to receiving its reply. The worker reports the completed measurement on its next heartbeat.
- **Inter-arrival** measures the gap between successive heartbeat receipts at the monitor.
- **Deadline miss** counts a completed job whose reply arrived later than its scheduled release plus its period. This includes release jitter, simulated work and IPC.
- **Detection** runs from the monitor accepting an injection to observing the matching fault. **Recovery** runs from accepting reset through three consecutive valid heartbeats. A trial reset before detection retains a null detection time.
- **Crash** terminates a managed child. **Freeze** stops and resumes that same child. **Delay** adds work beyond one period. **Anomaly** exceeds a signal threshold. **Loss** skips alternate sequence numbers. Different ECUs can have active trials at the same time.

The dashboard retains up to 256 events, 100 trials, and 240 latency samples per ECU. On-target JSON Lines logs preserve diagnostic transitions between browser connections. The compact live event buffer can overwrite events during long exporter stalls. Save a session or scenario report before stopping the monitor to preserve trial measurements.

## Build for QNX 8.0 and run in QEMU

The target build needs a licensed QNX SDP 8.0 installation on a supported development host. The intended target is x86-64 QNX 8.0 in QEMU. Install the SDP and Quick Start Target Image for QEMU with QNX Software Center. Follow the image-specific unpacking and QEMU startup instructions, and enable SSH access to the guest. [QNX Everywhere](https://qnx.software/en/developers/get-started/qnx-everywhere) · [QEMU image setup](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti_qemu/getting_started.html)

1. On the SDP host, source your installation and cross-compile both executables. The Make target selects the x86-64 QNX compiler variant. Set `QNX_VARIANT=gcc_ntoaarch64le` only for an AArch64 target.

   ```sh
   source ~/qnx800/qnxsdp-env.sh
   make qnx
   file build/qnx/ecu_monitor build/qnx/virtual_ecu
   ```

2. Configure an SSH alias named `qnx-guest` with your QEMU address, forwarded SSH port and guest account. Copy both executables to the same writable guest directory. The guest account needs permission to create a public channel, spawn and signal its own children, and open a loopback listener. The image must include the matching C++ runtime and socket library.

   ```sh
   ssh qnx-guest 'mkdir -p /tmp/ecuwatch'
   scp -O build/qnx/ecu_monitor build/qnx/virtual_ecu qnx-guest:/tmp/ecuwatch/
   ssh -t qnx-guest 'cd /tmp/ecuwatch && chmod +x ecu_monitor virtual_ecu && uname -a && ./ecu_monitor 8765 events.jsonl'
   ```

3. From the dashboard machine, open an SSH tunnel in a second terminal. Using local port 9765 allows the host bench to keep using 8765. Use the same SSH alias or configure the appropriate jump host when the VM is on another machine.

   ```sh
   ssh -N -o ExitOnForwardFailure=yes -L 127.0.0.1:9765:127.0.0.1:8765 qnx-guest
   ```

4. On the dashboard machine, install the Python and frontend dependencies from the local setup above. Connect the bridge to the forwarded port.

   ```sh
   python3 scripts/demo.py --remote --target-port 9765 --port 8010
   ```

   Open **http://127.0.0.1:8010**. The runtime should show **QNX 8.0** and the transport should read **Native message passing**. Run `pidin ar` in a second guest shell to inspect the four processes. Collect the actual build output, guest OS version, process listing and test results before describing target performance.

## Repeat the tests

```sh
make test
.venv/bin/python tests/bridge_smoke.py
mkdir -p runs
python3 tests/scenarios.py --soak 300 --output runs/host-results.json
```

The first command includes deterministic checks of protocol fields, startup grace, heartbeat expiry, recovery hysteresis and nonfinite sensor values. The process suite runs a fresh private monitor, rejects oversized and truncated heartbeat frames, checks a stalled peer, exercises all five fault modes, verifies simultaneous faults and compares progress under a two-second single-process CPU load. The longer run measures a five-minute interval without a dashboard connection. The bridge smoke test also checks API validation and reconnection when the monitor starts after the web server.

For a QNX target, start a fresh guest bench, leave the dashboard disconnected during the measurement, and run the same scenario driver against the tunnel. This intentionally injects faults into the selected bench.

```sh
python3 tests/scenarios.py --require-qnx --target-port 9765 --soak 300 --output qnx-results.json
```

In the recorded macOS run, the first engine crash was detected in 114.5 ms. After reset the replacement process reached healthy status in 107.9 ms. All four ECUs continued reporting during the five-minute disconnected interval. There were three idle fault events, with one missed brake deadline and two missed steering deadlines. The report includes per-ECU p95/p99 round-trip latency over the last 240 samples. QNX target measurements are pending. [Measured host results](docs/host-validation.json)

## API

| Method | Path | Result |
| --- | --- | --- |
| GET | `/api/system` | Full live snapshot including runtime |
| GET | `/api/ecus`, `/api/ecus/{id}` | Unit status, signals and timing |
| GET | `/api/events`, `/api/reports` | Recent diagnostics or fault trials |
| POST | `/api/faults/inject` | JSON body such as `{"ecu":"brake","fault":"delay"}` |
| POST | `/api/faults/reset` | JSON body such as `{"ecu":"brake"}` |
| WebSocket | `/ws/telemetry` | Live snapshots and monitor-disconnect notifications |

Interactive API documentation is at `/docs`. The local bench assumes trusted users on the same host. Both services bind to loopback.

## Hackathon entry

The intended category is **Automotive & Mobility**. The submission notes include the Devpost project story, a narrated walkthrough of the saved host results and a shot list for the QNX guest. [Submission notes](docs/submission.md) · [Official rules](https://qnx.devpost.com/rules)

ECUWatch source and original dashboard assets are MIT licensed. Third-party packages retain their respective licenses. QNX tools and images are obtained separately under QNX terms. [License](LICENSE)
