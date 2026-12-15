"""Exercise the installed browser bridge against a disposable local bench."""
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]


def unused_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def check():
    target_port = unused_port()
    web_port = unused_port()
    base = f"http://127.0.0.1:{web_port}"

    def get(path):
        with urlopen(base + path, timeout=3) as response:
            return json.load(response)

    def wait_for(predicate):
        end = time.monotonic() + 6
        while time.monotonic() < end:
            try:
                if predicate():
                    return
            except (OSError, URLError):
                pass
            time.sleep(.05)
        raise AssertionError("Bridge did not reach expected state")

    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "events.jsonl"
        with subprocess.Popen([sys.executable, "-m", "uvicorn", "backend.main:app", "--port",
                               str(web_port), "--log-level", "warning"], cwd=ROOT,
                              env=dict(os.environ, ECUWATCH_TARGET_PORT=str(target_port))) as bridge:
            try:
                wait_for(lambda: get("/openapi.json")["info"]["title"] == "ECUWatch")
                try:
                    get("/api/system")
                    raise AssertionError("Missing monitor returned success")
                except HTTPError as exc:
                    assert exc.code == 503
                with subprocess.Popen([ROOT/"build/host/ecu_monitor", str(target_port), log]) as monitor:
                    try:
                        wait_for(lambda: all(e["status"] == "Healthy" for e in get("/api/ecus")))
                        assert get("/api/ecus/brake")["period_ms"] == 20
                        req = Request(base+"/api/faults/inject", method="POST",
                                      data=b'{"ecu":"invalid","fault":"crash"}',
                                      headers={"Content-Type":"application/json"})
                        try:
                            urlopen(req, timeout=3)
                            raise AssertionError("Invalid target accepted")
                        except HTTPError as exc:
                            assert exc.code == 422
                        with urlopen(base, timeout=3) as page:
                            assert b"ECUWatch" in page.read()
                        assert len(get("/api/events")) >= 5
                        assert get("/api/reports") == []
                    finally:
                        monitor.terminate()
            finally:
                bridge.terminate()
    print("Passed bridge startup, missing target, reconnection, REST validation and dashboard serving.")


if __name__ == "__main__":
    check()
