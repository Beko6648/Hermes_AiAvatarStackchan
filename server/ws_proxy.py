"""
WS Proxy: Windows:8000/ws → WSL karen_server:8000/ws
"""
import asyncio
import json
import logging
import httpx
from fastapi import FastAPI, WebSocket, WebSocketDisconnect

logging.basicConfig(level=logging.INFO, format="[PROXY] %(asctime)s %(message)s")
logger = logging.getLogger("ws_proxy")

app = FastAPI()

KAREN_WS = "ws://172.25.186.7:8000/ws"

@app.websocket("/ws")
async def proxy_ws(win_ws: WebSocket):
    await win_ws.accept()
    logger.info("FW WS connected on Windows side")

    import websockets
    
    try:
        async with websockets.connect(KAREN_WS, max_size=2**20) as karen_ws:
            logger.info("Connected to karen_server")
            
            async def win_to_karen():
                try:
                    while True:
                        data = await win_ws.receive_text()
                        await karen_ws.send(data)
                except (WebSocketDisconnect, websockets.exceptions.ConnectionClosed):
                    pass

            async def karen_to_win():
                try:
                    while True:
                        data = await karen_ws.recv()
                        text = data if isinstance(data, str) else json.dumps(data)
                        await win_ws.send_text(text)
                        if len(text) < 300:
                            logger.debug(f"← {text[:200]}")
                except (WebSocketDisconnect, websockets.exceptions.ConnectionClosed):
                    pass
            
            await asyncio.gather(win_to_karen(), karen_to_win())
    except Exception as e:
        logger.error(f"Proxy error: {e}")
    finally:
        logger.info("FW disconnected")

@app.get("/")
async def root():
    return {"status": "ws_proxy running → karen_server"}

@app.get("/api/status")
async def status():
    async with httpx.AsyncClient() as client:
        r = await client.get("http://localhost:8000/api/status")
        return r.json()
