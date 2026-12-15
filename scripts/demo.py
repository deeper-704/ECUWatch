"""Run the monitor and dashboard together. Ctrl-C cleans up the whole session."""
import argparse
import os
import signal
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--remote", action="store_true", help="use an already-running monitor through a loopback tunnel")
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--target-port", type=int, default=8765)
    args = parser.parse_args()
    python = ROOT / ".venv/bin/python"
    if not python.exists() or not (ROOT / "frontend/dist/index.html").exists():
        sys.exit("Install backend/requirements.txt in .venv and run make dashboard first (see README).")
    children = []
    def interrupt(*_):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, interrupt)
    try:
        if not args.remote:
            logs = ROOT / "runs"
            logs.mkdir(exist_ok=True)
            name = datetime.now().strftime("%Y%m%d-%H%M%S-%f")
            children.append(subprocess.Popen([ROOT / "build/host/ecu_monitor", str(args.target_port),
                                              logs / f"{name}.jsonl"], cwd=ROOT))
            time.sleep(.2)
            if children[0].poll() is not None:
                return children[0].returncode
        env = dict(os.environ, ECUWATCH_TARGET_PORT=str(args.target_port))
        children.append(subprocess.Popen([python, "-m", "uvicorn", "backend.main:app", "--host",
                                          "127.0.0.1", "--port", str(args.port)], cwd=ROOT, env=env))
        while all(p.poll() is None for p in children):
            time.sleep(.25)
        return next(p.returncode for p in children if p.poll() is not None)
    except KeyboardInterrupt:
        return 0
    finally:
        for child in reversed(children):
            if child.poll() is None:
                child.terminate()
        for child in children:
            child.wait()


if __name__ == "__main__":
    sys.exit(main())
