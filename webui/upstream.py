"""OneBot HTTP/WS client, management proxies, status probes, and event worker."""
from __future__ import annotations

import asyncio
import base64
import binascii
from collections import deque
import json
import os
from pathlib import Path
import secrets
import sqlite3
import time
from urllib.parse import urlsplit, urlunsplit

from aiohttp import ClientError, ClientTimeout, WSMsgType, web

from media import queue_media
from storage import message_parts, persist_event, remember_account

EVENT_DB_RETRY_DELAYS = (0.05, 0.15, 0.45)


async def qr_image(request):
    if request.app["cfg"].management_url and request.app["cfg"].management_token:
        result = await management_action(request.app, "qr")
        try:
            image = base64.b64decode(result.get("png_base64", ""), validate=True)
        except (ValueError, binascii.Error):
            raise web.HTTPBadGateway(text="二维码响应无效")
        if len(image) > 2 * 1024 * 1024 or not image.startswith(b"\x89PNG\r\n\x1a\n"):
            raise web.HTTPBadGateway(text="二维码响应无效")
        return web.Response(body=image, content_type="image/png", headers={"Cache-Control": "no-store"})
    if not request.app["cfg"].qr_file:
        raise web.HTTPNotFound(text="未配置 QQNT 管理接口或二维码文件")
    try:
        path = Path(request.app["cfg"].qr_file)
        image = path.read_bytes()
        if len(image) > 2 * 1024 * 1024 or not image.startswith(b"\x89PNG\r\n\x1a\n"):
            raise ValueError("invalid PNG")
    except (OSError, ValueError):
        raise web.HTTPNotFound(text="暂无登录二维码")
    return web.Response(body=image, content_type="image/png", headers={"Cache-Control": "no-store"})



async def action(app, name, params=None):
    token = app["cfg"].onebot_token
    headers = {"Authorization": f"Bearer {token}"} if token else {}
    try:
        async with app["http"].post(f"{app['cfg'].onebot_url}/{name}", json=params or {}, headers=headers) as response:
            data = await response.json(content_type=None)
            if response.status != 200 or data.get("status") != "ok":
                message = data.get("message", "") if isinstance(data, dict) else ""
                if name == "qzone_list_feeds" and message == "QZone rejected the request (code -10000)":
                    raise web.HTTPBadGateway(text="QQ 空间动态接口暂时受限（-10000），请稍后重试")
                raise web.HTTPBadGateway(text="OneBot 请求失败")
            result = data.get("data")
            if name == "get_login_info" and isinstance(result, dict) and result.get("user_id"):
                remember_account(app, str(result["user_id"]))
            return result
    except (asyncio.TimeoutError, ClientError, OSError, ValueError):
        raise web.HTTPBadGateway(text="OneBot 无法连接或响应无效")



async def management_action(app, name, params=None):
    if not app["cfg"].management_url or not app["cfg"].management_token:
        raise web.HTTPServiceUnavailable(text="未配置 QQNT 管理接口")
    headers = {"Authorization": f"Bearer {app['cfg'].management_token}"}
    try:
        method = app["http"].get if params is None else app["http"].post
        kwargs = {"headers": headers}
        if params is not None:
            kwargs["json"] = params
        async with method(f"{app['cfg'].management_url}/management/{name}", **kwargs) as response:
            data = await response.json(content_type=None)
            if response.status != 200:
                raise web.HTTPBadGateway(text="QQNT 管理接口鉴权或连接失败")
            if data.get("status") != "ok":
                # Error text is produced by QQNT's management service and contains no config contents.
                raise web.HTTPBadRequest(text=str(data.get("message") or "管理请求失败")[:240])
            return data.get("data")
    except (asyncio.TimeoutError, ClientError, OSError, ValueError):
        raise web.HTTPBadGateway(text="QQNT 管理接口不可达")



async def management_proxy(request):
    name = request.match_info["operation"]
    allowed_get = {"status", "capabilities", "config", "logs", "suki"}
    allowed_post = {"validate", "save", "login/start", "logout", "suki/save"}
    if request.method == "GET" and name in allowed_get:
        return web.json_response(await management_action(request.app, name))
    if request.method == "POST" and name in allowed_post:
        payload = await request.json()
        if not isinstance(payload, dict):
            raise web.HTTPBadRequest(text="请求格式无效")
        if name == "login/start" and await qqnt_sign_health(request.app) in ("unavailable", "unhealthy"):
            raise web.HTTPServiceUnavailable(text="QQNT 使用的签名服务不可用，请先设置或部署签名服务")
        return web.json_response(await management_action(request.app, name, payload))
    raise web.HTTPNotFound()



async def qsign_management_proxy(request):
    management_token = request.app["qsign_installer"].management_token
    if not management_token:
        raise web.HTTPServiceUnavailable(text="未配置签名服务管理令牌")
    operation = request.match_info["operation"]
    get_allowed = {"config", "capabilities", "status"}
    post_allowed = {"validate", "save"}
    if request.method == "GET" and operation in get_allowed:
        method, kwargs = request.app["http"].get, {}
    elif request.method == "POST" and operation in post_allowed:
        payload = await request.json()
        if not isinstance(payload, dict):
            raise web.HTTPBadRequest(text="请求格式无效")
        method, kwargs = request.app["http"].post, {"json": payload}
    else:
        raise web.HTTPNotFound()
    try:
        async with method(f"{request.app['cfg'].qsign_url}/management/v1/{operation}",
                          headers={"Authorization": f"Bearer {management_token}"}, **kwargs) as response:
            data = await response.json(content_type=None)
            if response.status == 409:
                raise web.HTTPConflict(text="签名服务配置已被修改，请重新加载")
            if response.status != 200:
                raise web.HTTPBadGateway(text="签名服务管理请求失败")
            return web.json_response(data)
    except (asyncio.TimeoutError, ClientError, OSError, ValueError):
        raise web.HTTPBadGateway(text="签名服务管理接口不可达")



async def qsign_install_status(request):
    return web.json_response(request.app["qsign_installer"].snapshot())



async def qsign_install_start(request):
    try:
        await request.app["qsign_installer"].begin()
    except ValueError as exc:
        raise web.HTTPBadRequest(text=str(exc))
    return web.json_response(request.app["qsign_installer"].snapshot(), status=202)



async def qqnt_sign_health(app):
    """Check the effective QQNT signer, when the WebUI can address it reliably."""
    try:
        managed = await management_action(app, "status")
    except web.HTTPException:
        return "unknown"
    try:
        sign_url = managed.get("sign_url") if isinstance(managed, dict) else None
        if not isinstance(sign_url, str) or not sign_url or managed.get("sign_url_hidden"):
            return "unknown"
        signer = urlsplit(sign_url)
        manager = urlsplit(app["cfg"].management_url)
        if signer.scheme not in ("http", "https") or not signer.hostname or signer.username or signer.password:
            return "unknown"
        if signer.hostname in ("127.0.0.1", "localhost", "::1") and manager.hostname not in ("127.0.0.1", "localhost", "::1"):
            return "unknown"
        path = signer.path.rstrip("/")
        path = (path[:-5] if path.endswith("/sign") else "") + "/healthz"
        health_url = urlunsplit((signer.scheme, signer.netloc, path, "", ""))
        async with app["http"].get(health_url, timeout=ClientTimeout(total=3), allow_redirects=False) as response:
            if response.status == 200:
                return "healthy"
            return "unhealthy" if response.status >= 500 else "unknown"
    except (asyncio.TimeoutError, ClientError, OSError, ValueError):
        return "unavailable"



async def status(request):
    result = {"qq": "unknown", "onebot": "unavailable", "qsign": "unavailable",
              "event_stream": request.app["connected"]}
    try:
        qq_status = await action(request.app, "get_status")
        result.update(onebot="available", qq="online" if qq_status and qq_status.get("online") else "offline",
                      account=None, version=None)
        try:
            result["account"] = await action(request.app, "get_login_info")
        except web.HTTPException:
            pass
        try:
            result["version"] = await action(request.app, "get_version_info")
        except web.HTTPException:
            pass
    except web.HTTPException:
        pass
    try:
        async with request.app["http"].get(f"{request.app['cfg'].qsign_url}/healthz") as response:
            result["qsign"] = "healthy" if response.status == 200 else "unhealthy"
        management_token = request.app["qsign_installer"].management_token
        if management_token:
            async with request.app["http"].get(
                f"{request.app['cfg'].qsign_url}/management/v1/status",
                headers={"Authorization": f"Bearer {management_token}"},
            ) as response:
                if response.status == 200:
                    result["qsign_management"] = await response.json()
                else:
                    result["qsign_management_error"] = "管理接口不可用或鉴权失败"
    except (asyncio.TimeoutError, ClientError, OSError):
        pass
    result["login_sign"] = await qqnt_sign_health(request.app)
    return web.json_response(result)



def record_log(app, level, source, message, category="service"):
    timestamp_ms = time.time_ns() // 1_000_000
    app["logs"].append({"time": timestamp_ms // 1000, "time_ms": timestamp_ms, "level": level,
                        "source": source, "category": category, "message": message})



async def logs(request):
    items = list(request.app["logs"])
    qqnt_available = False
    qqnt_dropped = None
    if request.app["cfg"].management_url and request.app["cfg"].management_token:
        try:
            result = await management_action(request.app, "logs")
            if isinstance(result, dict) and isinstance(result.get("items"), list):
                items.extend(result["items"])
                qqnt_available = True
                if isinstance(result.get("dropped"), int) and result["dropped"] >= 0:
                    qqnt_dropped = result["dropped"]
        except web.HTTPException:
            pass
    def event_time(item):
        value = item.get("time_ms")
        if isinstance(value, (int, float)):
            return value
        value = item.get("time", 0)
        return value * 1000 if isinstance(value, (int, float)) else 0
    ordered = sorted(enumerate(items), key=lambda pair: (event_time(pair[1]), pair[0]), reverse=True)
    return web.json_response({"items": [item for _, item in ordered[:1200]], "qqnt_available": qqnt_available, "qqnt_dropped": qqnt_dropped})



async def console_settings(request):
    # Presence only. Addresses and credentials stay on the server.
    return web.json_response({
        "onebot_token_set": bool(request.app["cfg"].onebot_token),
        "management_configured": bool(request.app["cfg"].management_url and request.app["cfg"].management_token),
        "qsign_url_overridden": "DEEPSUKI_QSIGN_URL" in os.environ,
        "qsign_management_configured": bool(request.app["qsign_installer"].management_token),
        "secure_cookie": request.app["cfg"].secure_cookie,
        "qr_file_configured": bool(request.app["cfg"].qr_file),
        "onebot_ws_override": bool(request.app["cfg"].onebot_ws_url),
    })



async def persist_event_with_retry(app, message, source_scope):
    for delay in (*EVENT_DB_RETRY_DELAYS, None):
        try:
            return persist_event(app, message, source_scope)
        except sqlite3.OperationalError as error:
            code = getattr(error, "sqlite_errorcode", 0) or 0
            if delay is None or (code & 0xFF) not in (sqlite3.SQLITE_BUSY, sqlite3.SQLITE_LOCKED):
                raise
            await asyncio.sleep(delay)



async def events_worker(app):
    parts = urlsplit(app["cfg"].onebot_url)
    ws_scheme = "wss" if parts.scheme == "https" else "ws"
    url = app["cfg"].onebot_ws_url or f"{ws_scheme}://{parts.netloc}/event"
    token = app["cfg"].onebot_token
    headers = {"Authorization": f"Bearer {token}"} if token else {}
    db_warning = False
    while True:
        try:
            async with app["http"].ws_connect(url, headers=headers, heartbeat=25) as ws:
                source_scope = secrets.token_hex(12)
                app["source_scope"] = source_scope
                app["connected"] = True
                record_log(app, "info", "onebot", "事件连接已建立")
                async for msg in ws:
                    if msg.type != WSMsgType.TEXT:
                        continue
                    try:
                        event = json.loads(msg.data)
                        if not isinstance(event, dict) or event.get("post_type") != "message":
                            continue
                        message = message_parts(event)
                    except (ValueError, TypeError, RecursionError):
                        continue
                    if message is None:
                        continue
                    try:
                        row = await persist_event_with_retry(app, message, source_scope)
                    except sqlite3.Error:
                        if not db_warning:
                            record_log(app, "warn", "webui", "本地消息写入失败，事件接收仍在运行；可能存在记录缺口")
                        db_warning = True
                        continue
                    if db_warning:
                        record_log(app, "info", "webui", "本地消息写入已恢复")
                        db_warning = False
                    if row is not None:
                        queue_media(app, row)
        except (ClientError, OSError, asyncio.TimeoutError):
            pass
        finally:
            if app["connected"]:
                record_log(app, "warn", "onebot", "事件连接已断开，可能存在消息缺口")
                app["source_scope"] = secrets.token_hex(12)
            app["connected"] = False
        await asyncio.sleep(5)

