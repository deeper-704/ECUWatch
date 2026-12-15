"""Host bridge. The monitor owns health, timestamps, trial results and child processes."""
import asyncio
import json
import os
from pathlib import Path
from typing import Literal

from fastapi import FastAPI, HTTPException, Request, WebSocket, WebSocketDisconnect
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel
from starlette.middleware.trustedhost import TrustedHostMiddleware

app = FastAPI(title="ECUWatch")
app.add_middleware(TrustedHostMiddleware, allowed_hosts=["127.0.0.1", "localhost", "[::1]"])
port = int(os.getenv("ECUWATCH_TARGET_PORT", "8765"))
Unit = Literal["engine", "brake", "battery", "steering"]
Fault = Literal["crash", "delay", "anomaly", "loss", "freeze"]


async def exchange(line: str):
    async def run():
        reader, writer = await asyncio.open_connection("127.0.0.1", port, limit=512 * 1024)
        try:
            writer.write((line + "\n").encode())
            await writer.drain()
            data = json.loads(await reader.readline())
            if "error" in data:
                raise HTTPException(409, data["error"])
            return data
        finally:
            writer.close()
            await writer.wait_closed()

    try:
        return await asyncio.wait_for(run(), 2)
    except (OSError, ValueError, TimeoutError) as exc:
        raise HTTPException(503, "Monitor disconnected") from exc


@app.get("/api/system")
async def system():
    return await exchange("snapshot")


@app.get("/api/ecus")
async def ecus():
    return (await system())["ecus"]


@app.get("/api/ecus/{unit}")
async def unit_details(unit: Unit):
    return next(e for e in await ecus() if e["id"] == unit)


@app.get("/api/events")
async def events():
    return (await system())["events"]


@app.get("/api/reports")
async def reports():
    return (await system())["reports"]


class Target(BaseModel):
    ecu: Unit


class Injection(Target):
    fault: Fault


def same_origin(request: Request):
    origin = request.headers.get("origin")
    if origin and origin != str(request.base_url).rstrip("/"):
        raise HTTPException(403, "Use the local ECUWatch console")


@app.post("/api/faults/inject")
async def inject(body: Injection, request: Request):
    same_origin(request)
    return await exchange(f"control {body.ecu} {body.fault}")


@app.post("/api/faults/reset")
async def reset(body: Target, request: Request):
    same_origin(request)
    return await exchange(f"control {body.ecu} reset")


@app.websocket("/ws/telemetry")
async def telemetry(ws: WebSocket):
    origin = ws.headers.get("origin")
    if origin and origin != f"http://{ws.headers['host']}":
        await ws.close(code=1008)
        return
    await ws.accept()
    try:
        while True:
            try:
                await ws.send_json(await system())
            except HTTPException:
                await ws.send_json({"error": "Monitor disconnected"})
            await asyncio.sleep(0.4)
    except (WebSocketDisconnect, OSError):
        pass


dist = Path(__file__).resolve().parents[1] / "frontend" / "dist"
if dist.is_dir():
    app.mount("/", StaticFiles(directory=dist, html=True), name="console")
