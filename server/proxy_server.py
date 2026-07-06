"""
karen_bridge.py — AIAvatarServer互換の軽量WebSocketプロキシ

FW(CoreS3) → Windows:8000/ws → karen_server(WSL):8000/ws

旧AIAvatarServer(run.py)の置き換え。LLM/TTS機能は持たず、
全てのメッセージをWSLのkaren_serverに転送する。
"""
import asyncio
import json
import logging
import os
import re
import subprocess
import time
from contextlib import asynccontextmanager

import httpx
import uvicorn
from fastapi import FastAPI, WebSocket, WebSocketDisconnect
import websockets

logging.basicConfig(
    level=logging.INFO,
    format="[KAREN-BRIDGE] %(asctime)s %(levelname)s: %(message)s",
)
logger = logging.getLogger("karen_bridge")

# ── WSL karen_server のアドレスを自動解決 ────────────────────────
KAREN_PORT = "8000"

def resolve_wsl_ip() -> str:
    """WSLのIPを動的に取得。失敗時は127.0.0.1"""
    try:
        result = subprocess.run(
            ["wsl", "hostname", "-I"],
            capture_output=True, text=True, timeout=10
        )
        ip = result.stdout.strip().split()[0] if result.stdout.strip() else ""
        if ip:
            logger.info(f"WSL IP resolved: {ip}")
            return ip
    except Exception as e:
        logger.warning(f"WSL IP resolution failed: {e}")
    
    # フォールバック: 環境変数または固定値
    return os.getenv("WSL_HOST_IP", "172.25.186.7")

def resolve_karen_url() -> str:
    ip = resolve_wsl_ip()
    return f"ws://{ip}:{KAREN_PORT}/ws"

# ── WebSocket Proxy ──────────────────────────────────────────────

async def proxy_websocket(win_ws: WebSocket):
    """FWのWebSocketをkaren_serverに双方向転送"""
    karen_url = resolve_karen_url()
    logger.info(f"FW connected, proxying to {karen_url}")
    
    try:
        async with websockets.connect(karen_url, max_size=2**20, ping_interval=30) as karen_ws:
            # 最初のメッセージを待ってから双方向転送開始
            # （karen_serverからの connected メッセージをFWに転送）
            
            async def forward_win_to_karen():
                try:
                    while True:
                        data = await win_ws.receive_text()
                        await karen_ws.send(data)
                except WebSocketDisconnect:
                    pass
                except websockets.exceptions.ConnectionClosed:
                    pass
            
            async def forward_karen_to_win():
                try:
                    while True:
                        data = await karen_ws.recv()
                        text = data if isinstance(data, str) else json.dumps(data, ensure_ascii=False)
                        await win_ws.send_text(text)
                except WebSocketDisconnect:
                    pass
                except websockets.exceptions.ConnectionClosed:
                    pass
            
            await asyncio.gather(
                forward_win_to_karen(),
                forward_karen_to_win(),
            )
    except websockets.exceptions.ConnectionClosedError:
        logger.info("FW WebSocket closed")
    except Exception as e:
        logger.error(f"Proxy error: {e}")
    finally:
        logger.info("FW disconnected")

# ── FastAPI App ─────────────────────────────────────────────────

@asynccontextmanager
async def lifespan(app: FastAPI):
    wsl_ip = resolve_wsl_ip()
    logger.info(f"🚀 karen_bridge starting on 0.0.0.0:8000")
    logger.info(f"   → karen_server: ws://{wsl_ip}:{KAREN_PORT}/ws")
    logger.info(f"   FW接続待機中...")
    yield
    logger.info("karen_bridge stopped")

app = FastAPI(lifespan=lifespan)

@app.websocket("/ws")
async def fw_websocket(ws: WebSocket):
    await ws.accept()
    await proxy_websocket(ws)

@app.get("/")
async def root():
    return {
        "service": "karen_bridge v1 (AIAvatarServer replacement)",
        "status": "running",
        "target": resolve_karen_url(),
    }

@app.get("/api/status")
async def api_status():
    """karen_serverの状態を透過的に返す"""
    ip = resolve_wsl_ip()
    try:
        async with httpx.AsyncClient(timeout=5) as client:
            r = await client.get(f"http://{ip}:{KAREN_PORT}/api/status")
            return r.json()
    except Exception as e:
        return {
            "server": "karen_bridge",
            "target": f"http://{ip}:{KAREN_PORT}",
            "error": str(e),
            "firmware_connected": False,
        }

@app.get("/api/vision/status")
async def vision_status():
    ip = resolve_wsl_ip()
    try:
        async with httpx.AsyncClient(timeout=5) as client:
            r = await client.get(f"http://{ip}:{KAREN_PORT}/api/vision/status")
            return r.json()
    except Exception:
        return {"error": "karen_server unreachable"}

@app.get("/api/speakers")
async def get_speakers():
    """VOICEVOX話者一覧（互換性用）"""
    try:
        async with httpx.AsyncClient(timeout=5) as client:
            r = await client.get("http://127.0.0.1:50021/speakers")
            return r.json()
    except Exception:
        return []

# ── Main ────────────────────────────────────────────────────────

if __name__ == "__main__":
    port = int(os.getenv("PORT", "8000"))
    uvicorn.run(app, host="0.0.0.0", port=port)
