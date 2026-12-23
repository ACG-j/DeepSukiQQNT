"""Outbound media proxy, message image caching, and avatar proxy with negative cache."""
from __future__ import annotations

import asyncio
import json
import sqlite3
import time
from pathlib import Path
from urllib.parse import urljoin, urlsplit, urlunsplit

from aiohttp import ClientError, ClientSession, ClientTimeout, web

from segments import MAX_IMAGE_BYTES, decode_image, image_type

MEDIA_HOSTS = {"multimedia.nt.qq.com.cn", "gchat.qpic.cn", "c2cpicdw.qpic.cn"}
AVATAR_HOSTS = {"q1.qlogo.cn", "q.qlogo.cn", "thirdqq.qlogo.cn", "p.qlogo.cn"}
AVATAR_BYTES = 512 * 1024
AVATAR_FAILURE_TTL = 60
MEDIA_TIMEOUT = ClientTimeout(total=6)
MEDIA_PROXY = ""


def media_request(app, url, **kwargs):
    client = app["http"]
    if isinstance(client, ClientSession):
        kwargs["timeout"] = MEDIA_TIMEOUT
        cfg = app.get("cfg")
        proxy = cfg.media_proxy if cfg is not None else MEDIA_PROXY
        if proxy:
            kwargs["proxy"] = proxy
    return client.get(url, allow_redirects=False, **kwargs)



async def fetch_image(app, ref):
    if not isinstance(ref, str):
        raise web.HTTPNotFound()
    if ref.startswith("base64://"):
        raw = decode_image(ref.removeprefix("base64://"))
    else:
        try:
            parsed = urlsplit(ref)
            port = parsed.port
        except ValueError:
            raise web.HTTPNotFound(text="图片来源不受支持")
        # Only QQNT-resolved HTTPS media hosts are accepted; no redirects.
        if (parsed.scheme != "https" or parsed.hostname not in MEDIA_HOSTS
                or parsed.username or parsed.password or port not in (None, 443)):
            raise web.HTTPNotFound(text="图片来源不受支持")
        try:
            async with media_request(app, ref) as response:
                if response.status != 200 or (response.content_length or 0) > MAX_IMAGE_BYTES:
                    raise web.HTTPBadGateway(text="图片获取失败")
                chunks = bytearray()
                async for chunk in response.content.iter_chunked(65536):
                    chunks.extend(chunk)
                    if len(chunks) > MAX_IMAGE_BYTES:
                        raise web.HTTPBadGateway(text="图片内容过大")
                raw = bytes(chunks)
        except (ClientError, asyncio.TimeoutError, OSError):
            raise web.HTTPBadGateway(text="图片获取失败")
        if len(raw) > MAX_IMAGE_BYTES or not image_type(raw):
            raise web.HTTPBadGateway(text="图片内容无效或过大")
    return raw



def cache_image_bytes(db, message_id, index, raw):
    db.execute("""INSERT OR IGNORE INTO message_media(message_id,segment_index,content_type,data)
        VALUES(?,?,?,?)""", (message_id, index, image_type(raw), raw))



_EXT_MAP = {
    "image/png": "png",
    "image/jpeg": "jpg",
    "image/gif": "gif",
    "image/webp": "webp",
}


def save_flash_image_file(app, message_id, index, raw):
    ext = _EXT_MAP.get(image_type(raw))
    if not ext:
        return None
    cfg = app.get("cfg")
    base_dir = cfg.data_dir if cfg is not None and hasattr(cfg, "data_dir") else Path("data")
    flash_dir = Path(base_dir) / "flash_images"
    flash_dir.mkdir(parents=True, exist_ok=True)
    target = flash_dir / f"msg_{message_id}_{index}.{ext}"
    if not target.exists():
        tmp = flash_dir / f"msg_{message_id}_{index}.{ext}.tmp"
        tmp.write_bytes(raw)
        tmp.replace(target)
    return target


async def cache_message_images(app, message_id):
    row = app["db"].execute("SELECT segments FROM messages WHERE id=?", (message_id,)).fetchone()
    if not row:
        return
    for index, segment in enumerate(json.loads(row[0])):
        if not isinstance(segment, dict) or segment.get("type") != "image":
            continue
        if app["db"].execute("SELECT 1 FROM message_media WHERE message_id=? AND segment_index=?",
                             (message_id, index)).fetchone():
            continue
        data = segment.get("data") or {}
        if not isinstance(data, dict):
            continue
        try:
            raw = await fetch_image(app, data.get("url") or data.get("file") or "")
        except web.HTTPException:
            continue
        with app["db"] as db:
            cache_image_bytes(db, message_id, index, raw)
        if bool(data.get("is_flash")) or data.get("sub_type") == "flash" or data.get("type") == "flash":
            try:
                save_flash_image_file(app, message_id, index, raw)
            except OSError:
                pass



def queue_media(app, message_id):
    try:
        app["media_queue"].put_nowait(message_id)
    except asyncio.QueueFull:
        # The image can still be requested on demand while the upstream URL remains valid.
        pass



async def media_worker(app):
    while True:
        message_id = await app["media_queue"].get()
        try:
            await cache_message_images(app, message_id)
        except (TypeError, ValueError, sqlite3.Error):
            pass
        finally:
            app["media_queue"].task_done()



async def message_image(request):
    try:
        message_id, index = int(request.match_info["id"]), int(request.match_info["index"])
        if index < 0:
            raise ValueError()
    except ValueError:
        raise web.HTTPBadRequest(text="图片标识无效")
    row = request.app["db"].execute("SELECT segments FROM messages WHERE id=? AND account=?",
                                   (message_id, request.app["account"])).fetchone()
    if not row:
        raise web.HTTPNotFound()
    segments = json.loads(row[0])
    if index >= len(segments) or not isinstance(segments[index], dict) or segments[index].get("type") != "image":
        raise web.HTTPNotFound()
    cached = request.app["db"].execute("SELECT data FROM message_media WHERE message_id=? AND segment_index=?",
                                       (message_id, index)).fetchone()
    if cached:
        raw = cached[0]
    else:
        data = segments[index].get("data") or {}
        if not isinstance(data, dict):
            raise web.HTTPNotFound()
        raw = await fetch_image(request.app, data.get("url") or data.get("file") or "")
        with request.app["db"] as db:
            cache_image_bytes(db, message_id, index, raw)
    return web.Response(body=raw, content_type=image_type(raw), headers={"Cache-Control": "private, no-store"})



def avatar_url(kind, peer):
    if kind == "user":
        return f"https://q1.qlogo.cn/g?b=qq&nk={peer}&s=100"
    if kind == "group":
        return f"https://p.qlogo.cn/gh/{peer}/{peer}/100"
    raise web.HTTPNotFound(text="暂无头像")



def avatar_allowed(app, kind, peer):
    account = app.get("account") or ""
    if not account:
        return False
    if kind == "user" and peer == account:
        return True
    db = app["db"]
    if kind == "group":
        query = """SELECT 1 FROM contacts WHERE account=? AND kind='group' AND peer=?
            UNION ALL SELECT 1 FROM messages WHERE account=? AND kind='group' AND peer=? LIMIT 1"""
        args = (account, peer, account, peer)
    else:
        query = """SELECT 1 FROM contacts WHERE account=? AND kind='private' AND peer=?
            UNION ALL SELECT 1 FROM messages WHERE account=? AND (peer=? OR sender=?) LIMIT 1"""
        args = (account, peer, account, peer, peer)
    return db.execute(query, args).fetchone() is not None



def next_avatar_url(current, location):
    try:
        target = urlsplit(urljoin(current, location))
        port = target.port
    except ValueError:
        raise web.HTTPBadGateway(text="头像获取失败")
    host = (target.hostname or "").lower()
    if (target.scheme != "https" or host not in AVATAR_HOSTS or target.username or target.password
            or port not in (None, 443)):
        raise web.HTTPBadGateway(text="头像获取失败")
    return urlunsplit((target.scheme, target.netloc, target.path, target.query, ""))



async def _download_avatar(app, url):
    for _ in range(4):
        try:
            async with media_request(app, url) as response:
                if response.status in (301, 302, 303, 307, 308):
                    url = next_avatar_url(url, response.headers.get("Location", ""))
                    continue
                if response.status != 200 or (response.content_length or 0) > AVATAR_BYTES:
                    raise web.HTTPBadGateway(text="头像获取失败")
                chunks = bytearray()
                async for chunk in response.content.iter_chunked(16384):
                    chunks.extend(chunk)
                    if len(chunks) > AVATAR_BYTES:
                        raise web.HTTPBadGateway(text="头像获取失败")
                raw = bytes(chunks)
        except (ClientError, asyncio.TimeoutError, OSError):
            raise web.HTTPBadGateway(text="头像获取失败")
        content_type = image_type(raw)
        if not content_type:
            raise web.HTTPBadGateway(text="头像获取失败")
        return content_type, raw
    raise web.HTTPBadGateway(text="头像获取失败")



async def fetch_avatar_bytes(app, kind, peer):
    cache = app.setdefault("avatars", {})
    key = kind + ":" + peer
    cached = cache.get(key)
    if cached and cached[0] > time.time():
        if cached[1] is None:
            raise web.HTTPBadGateway(text="头像获取失败")
        return cached[1], cached[2]
    lock = app.setdefault("avatar_lock", asyncio.Semaphore(4))
    async with lock:
        cached = cache.get(key)
        if cached and cached[0] > time.time():
            if cached[1] is None:
                raise web.HTTPBadGateway(text="头像获取失败")
            return cached[1], cached[2]
        try:
            content_type, raw = await _download_avatar(app, avatar_url(kind, peer))
        except web.HTTPBadGateway:
            if len(cache) > 300:
                cache.clear()
            cache[key] = (time.time() + AVATAR_FAILURE_TTL, None, b"")
            raise
        if len(cache) > 300:
            cache.clear()
        cache[key] = (time.time() + 6 * 3600, content_type, raw)
        return content_type, raw



async def avatar(request, fetcher=None):
    kind, peer = request.match_info["kind"], request.match_info["peer"]
    if kind not in ("user", "group") or not peer.isdigit() or not 5 <= len(peer) <= 12:
        raise web.HTTPBadRequest(text="头像标识无效")
    if not avatar_allowed(request.app, kind, peer):
        raise web.HTTPNotFound(text="暂无头像")
    content_type, raw = await (fetcher or fetch_avatar_bytes)(request.app, kind, peer)
    return web.Response(body=raw, content_type=content_type, headers={"Cache-Control": "private, max-age=3600"})

