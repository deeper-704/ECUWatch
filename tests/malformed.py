"""Send truncated/oversized frames on a disposable host bench and verify recovery."""
import os
import socket
import subprocess
import sys
import tempfile
from pathlib import Path

from scenarios import ROOT, await_state


def probe():
    # Each wrapper is a real child of the test monitor and owns its assigned IPC fd.
    with socket.socket(fileno=os.dup(0)) as peer:
        peer.settimeout(1)
        for frame in (b"?", bytes(128)):
            peer.send(frame)
            reply = peer.recv(64)
            assert len(reply) == 8 and int.from_bytes(reply[:4], sys.byteorder) == 0
    binary = str(ROOT / "build/host/virtual_ecu")
    os.execv(binary, [binary, *sys.argv[1:]])


def main():
    import shlex
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory)
        (path / "ecu_monitor").symlink_to(ROOT / "build/host/ecu_monitor")
        worker = path / "virtual_ecu"
        worker.write_text("#!/bin/sh\nexec " + shlex.quote(sys.executable) + " " +
                          shlex.quote(str(Path(__file__).resolve())) + ' "$@"\n')
        worker.chmod(0o755)
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        log = path / "events.jsonl"
        with subprocess.Popen([path / "ecu_monitor", str(port), log]) as monitor:
            try:
                state = await_state(port, lambda s: all(e["status"] == "Healthy" for e in s["ecus"]),
                                    "Valid heartbeats following rejected frames")
                assert len(state["ecus"]) == 4
            finally:
                monitor.terminate()
        print("Passed truncated and oversized heartbeat rejection on all four host IPC links.")


if __name__ == "__main__":
    if len(sys.argv) > 1:
        probe()
    else:
        main()
