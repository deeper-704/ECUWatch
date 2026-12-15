# ECUWatch

## Devpost entry

| Field | Entry |
| --- | --- |
| Project name | ECUWatch |
| Elevator pitch | Stop a virtual ECU, watch its heartbeat expire, and measure its recovery. ECUWatch tests five automotive fault scenarios on a bench designed for QNX 8.0. |
| Category | Automotive & Mobility |
| Built with | C++17, QNX Neutrino IPC, Python, FastAPI, WebSockets, React, TypeScript |
| Gallery image | Upload [the dashboard capture](dashboard-host.png). Caption it “macOS host simulation. All four ECUs are online, while the battery is degraded at 85 °C.” |

### Project story

An automotive developer sees a warning on the dashboard. Did a control unit crash? Did it miss a deadline? Or is it still responding with a bad sensor value? ECUWatch gives each failure a repeatable test before vehicle hardware is available.

The engine, brake, battery and steering simulators each run in their own C++ process. From the browser, a developer can stop the engine or push the battery temperature past its configured limit. An engine crash eventually produces a heartbeat timeout. An overheated battery can keep sending messages while the monitor flags the sensor reading. Resetting a unit starts a separate recovery measurement. The monitor waits for three consecutive valid heartbeats before marking it healthy again.

The project targets QNX 8.0 on x86-64 QEMU. In the native code, the monitor creates a kernel channel and the workers attach to it. Each worker sends a heartbeat and receives its next operating mode in the reply. Bounding the receive wait lets the watchdog check for silent workers even if every sender stops. Reviewers can trace this exchange through `client_connect` and `exchange` in `core/transport.hpp`, then `Monitor::receive` in `core/monitor.cpp`. The `qnx` target in the Makefile selects the SDP 8.0 C++ toolchain. The README includes the cross-build, guest deployment and dashboard connection instructions.

The measured trials used the macOS host implementation with Unix socket pairs. In the first recorded engine crash, detection took 114.5 ms from injection. After reset, the replacement process reached healthy status in 107.9 ms. The suite also exercised a delayed brake job, a battery sensor anomaly, missing steering messages and a frozen brake process. The checked-in report includes per-trial timings and a five-minute interval with the dashboard disconnected. Native QNX execution remains to be verified.

## Video and gallery

[Play the narrated host walkthrough](ecuwatch-host-walkthrough.mp4) · [Download the gallery image](dashboard-host.png) · [Inspect the host measurements](host-validation.json)

**YouTube title** — ECUWatch | Diagnosing virtual automotive ECU faults

**YouTube description** — Four virtual control units can all have a heartbeat while one is already reporting bad data. This walkthrough uses a saved macOS dashboard capture, an event-log replay and measured fault trials to show how ECUWatch detects a battery anomaly and measures engine crash recovery. It also walks through the native message-passing implementation for the QNX 8.0 target. The measurements shown here come from the host simulation.

### Target footage for the final cut

The host walkthrough leaves room within the three-minute limit for the following guest footage. Keep the macOS labels on the host segments. The QNX source explanation in the walkthrough describes the implementation.

| Guest clip | Capture during the QNX run | Suggested voiceover once observed |
| --- | --- | --- |
| 10 seconds | Show `uname -a` and the monitor and worker processes in `pidin ar`. | “This is our QNX 8.0 guest in QEMU. Each virtual ECU runs in its own process.” |
| 15 seconds | Show the dashboard runtime and transport, then inject an engine crash and show the timeout. | “The dashboard is connected to the guest monitor. When the engine stops, its heartbeat expires. Watch the other three ECUs continue reporting.” |
| 15 seconds | Recover the engine. Show its new PID and the completed fault trial. | “The replacement engine has a new process ID. Its recovery time ends on the third valid heartbeat.” |

After recording, use the guest report for any QNX performance numbers. Update the last paragraph of the project story and the video description to identify which scenes ran on each platform.

## Entry handoff

1. **Devpost account.** Join the event with the submitting account and confirm eligibility. For a team entry, identify the authorized representative. Use the entry fields and project story above.
2. **Target evidence.** The [QNX walkthrough](../README.md#build-for-qnx-80-and-run-in-qemu) covers the SDP 8.0 toolchain and QEMU target. Save the successful build output, guest OS version, process listing and `qnx-results.json` from the target run. The scenario command in the README uses `--require-qnx` to check the reported runtime and transport before injecting a fault.
3. **Public links.** Supply the public GitHub, GitLab or Bitbucket repository URL and the public YouTube URL. Verify that a signed-out reviewer can open both. Keep source, assets, the root MIT license and reproducible build instructions available through January 29, 2027.
4. **Submit.** Enter both URLs in the Devpost form, select Automotive & Mobility, and submit before **December 16, 2026 at 12:30 a.m. IST** (December 15 at 2:00 p.m. US Eastern). [Hackathon entry](https://qnx.devpost.com/) · [Official rules](https://qnx.devpost.com/rules)
