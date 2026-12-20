"""Independent single-administrator console for DeepSuki QQNT."""
from __future__ import annotations

import asyncio
from collections import deque
import os
from pathlib import Path
import secrets
from types import SimpleNamespace

from aiohttp import ClientSession, ClientTimeout, web

import auth
import console_log
import conversations
import media
from media import MEDIA_TIMEOUT, fetch_avatar_bytes, media_request, media_worker, message_image
import qzone
from qsign_install import Installer
import storage
from storage import persist_event, remember_account, save_event
import upstream
from upstream import events_worker, qqnt_sign_health

ROOT = Path(__file__).parent
DATA = Path(os.environ.get("DEEPSUKI_WEBUI_DATA", ROOT / "data"))
ONEBOT = os.environ.get("DEEPSUKI_ONEBOT_URL", "http://127.0.0.1:5700").rstrip("/")
ONEBOT_WS_URL = os.environ.get("DEEPSUKI_ONEBOT_WS_URL", "")
ONEBOT_TOKEN = os.environ.get("DEEPSUKI_ONEBOT_TOKEN", "")
MANAGEMENT_URL = os.environ.get("DEEPSUKI_QQNT_MANAGEMENT_URL", "").rstrip("/")
MANAGEMENT_TOKEN = os.environ.get("DEEPSUKI_QQNT_MANAGEMENT_TOKEN", "")
QSIGN_URL = os.environ.get("DEEPSUKI_QSIGN_URL", "http://127.0.0.1:18080").rstrip("/")
QSIGN_MANAGEMENT_TOKEN = os.environ.get("DEEPSUKI_QSIGN_MANAGEMENT_TOKEN", "")
QR_FILE = os.environ.get("DEEPSUKI_QQNT_QR_FILE", "")
MEDIA_PROXY = os.environ.get("DEEPSUKI_MEDIA_PROXY", "").strip()
ADMIN_PASSWORD = os.environ.get("DEEPSUKI_WEBUI_PASSWORD", "")
SECURE_COOKIE = os.environ.get("DEEPSUKI_WEBUI_SECURE_COOKIE", "0") == "1"


def current_config():
    return SimpleNamespace(
        data_dir=DATA,
        onebot_url=ONEBOT.rstrip("/"),
        onebot_ws_url=ONEBOT_WS_URL,
        onebot_token=ONEBOT_TOKEN,
        management_url=MANAGEMENT_URL.rstrip("/"),
        management_token=MANAGEMENT_TOKEN,
        qsign_url=QSIGN_URL.rstrip("/"),
        qsign_management_token=QSIGN_MANAGEMENT_TOKEN,
        qr_file=QR_FILE,
        media_proxy=MEDIA_PROXY.strip(),
        admin_password=ADMIN_PASSWORD,
        secure_cookie=SECURE_COOKIE,
    )


def database():
    return storage.database(DATA)


async def avatar_handler(request):
    return await media.avatar(request, fetcher=fetch_avatar_bytes)


async def start(app):
    app["db"] = storage.database(app["cfg"].data_dir)
    row = app["db"].execute("SELECT value FROM metadata WHERE key='account'").fetchone()
    app["account"] = row[0] if row else ""
    app["http"] = ClientSession(timeout=ClientTimeout(total=12))
    await app["qsign_installer"].ensure_running()
    app["media_queue"] = asyncio.Queue(maxsize=128)
    app["media_worker"] = asyncio.create_task(media_worker(app))
    app["worker"] = asyncio.create_task(events_worker(app))


async def cleanup(app):
    app["worker"].cancel()
    app["media_worker"].cancel()
    await asyncio.gather(app["worker"], app["media_worker"], return_exceptions=True)
    if app["qsign_installer"].task and not app["qsign_installer"].task.done():
        app["qsign_installer"].task.cancel()
        await asyncio.gather(app["qsign_installer"].task, return_exceptions=True)
    await app["http"].close()
    app["db"].close()


def create_app():
    cfg = current_config()
    app = web.Application(middlewares=[auth.guard], client_max_size=6 * 1024 * 1024)
    app["cfg"] = cfg
    app["sessions"], app["attempts"], app["connected"] = {}, {}, False
    app["source_scope"] = secrets.token_hex(12)
    app["qzone_photos"] = {}
    app["avatars"] = {}
    app["avatar_lock"] = asyncio.Semaphore(4)
    app["logs"] = deque(maxlen=200)
    app["qsign_installer"] = Installer(
        cfg.data_dir,
        cfg.qsign_url,
        cfg.qsign_management_token,
        lambda level, message: upstream.record_log(app, level, "qsign", message, "signing"),
    )
    app.router.add_get("/api/session", auth.session_info)
    app.router.add_post("/api/login", auth.login)
    app.router.add_post("/api/logout", auth.logout)
    app.router.add_get("/api/login/qr", upstream.qr_image)
    app.router.add_route("*", "/api/management/{operation:.+}", upstream.management_proxy)
    app.router.add_get("/api/qsign/install", upstream.qsign_install_status)
    app.router.add_post("/api/qsign/install", upstream.qsign_install_start)
    app.router.add_route("*", "/api/qsign/{operation}", upstream.qsign_management_proxy)
    app.router.add_get("/api/status", upstream.status)
    app.router.add_get("/api/logs", upstream.logs)
    app.router.add_get("/api/settings", upstream.console_settings)
    app.router.add_get("/api/avatars/{kind}/{peer}", avatar_handler)
    app.router.add_get("/api/contacts", conversations.contacts)
    app.router.add_get("/api/conversations", conversations.conversations)
    app.router.add_get("/api/conversations/{kind}/{peer}", conversations.messages)
    app.router.add_get("/api/conversations/group/{peer}/members", conversations.group_members)
    app.router.add_get("/api/messages/{id}/images/{index}", message_image)
    app.router.add_post("/api/conversations/{kind}/{peer}", conversations.send_message)
    app.router.add_post("/api/conversations/{kind}/{peer}/history", conversations.sync_history)
    app.router.add_get("/api/qzone/feeds", qzone.qzone_feeds)
    app.router.add_get("/api/qzone/albums", qzone.qzone_albums)
    app.router.add_get("/api/qzone/albums/{album_id}/photos", qzone.qzone_photos)
    app.router.add_get("/api/qzone/thumbnails/{handle}", qzone.qzone_thumbnail)
    app.router.add_post("/api/qzone/publish", qzone.qzone_publish)
    app.router.add_post("/api/qzone/actions/{operation}", qzone.qzone_modify)
    app.router.add_get("/", lambda _: web.FileResponse(ROOT / "dist" / "index.html"))
    app.router.add_static("/assets/", ROOT / "dist" / "assets")
    app.on_startup.append(start)
    app.on_cleanup.append(cleanup)
    return app


if __name__ == "__main__":
    console_log.init_console()
    logger = console_log.get_logger("deepsuki.webui", tag="webui")
    cfg = current_config()
    if len(cfg.admin_password) < 12:
        logger.error("DEEPSUKI_WEBUI_PASSWORD must contain at least 12 characters")
        raise SystemExit(1)
    auth.validate_upstream_url(cfg.onebot_url, {"http", "https"})
    auth.validate_upstream_url(cfg.qsign_url, {"http", "https"})
    if cfg.management_url:
        auth.validate_upstream_url(cfg.management_url, {"http", "https"})
    if cfg.onebot_ws_url:
        auth.validate_upstream_url(cfg.onebot_ws_url, {"ws", "wss"})
    if cfg.media_proxy:
        auth.validate_upstream_url(cfg.media_proxy, {"http", "https"})
    listen_host = os.environ.get("DEEPSUKI_WEBUI_HOST", "127.0.0.1")
    listen_port = int(os.environ.get("DEEPSUKI_WEBUI_PORT", "6099"))
    display_host = "127.0.0.1" if listen_host in {"0.0.0.0", "::", ""} else listen_host
    display_url = f"http://{display_host}:{listen_port}"
    logger.success(f"WebUI listening on http://{listen_host}:{listen_port}")
    if os.environ.get("DEEPSUKI_WEBUI_QUIET_BANNER") != "1":
        console_log.print_webui_login_card(
            url=display_url,
            password=cfg.admin_password,
            footer="凭据来源：环境变量 DEEPSUKI_WEBUI_PASSWORD（Docker 部署保存在 .env.stack）。",
        )
    web.run_app(create_app(), host=listen_host, port=listen_port, access_log=None, print=None)
