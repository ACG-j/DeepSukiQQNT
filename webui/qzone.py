"""QZone feeds, albums, photo proxy, publishing, and moderation actions."""
from __future__ import annotations

import asyncio
import base64
import html
import json
import re
import secrets
import time
from urllib.parse import urlsplit, urlunsplit

from aiohttp import ClientError, web

from media import media_request
from segments import MAX_IMAGE_BYTES, decode_image, image_type
from upstream import action

ZONE_TID = re.compile(r"[0-9A-Za-z_-]{1,64}$")
FEED_IMAGE_HOSTS = ("photo.store.qq.com", "qpic.cn")

def parse_qzone_object(result):
    body = (result or {}).get("body", "")
    if not isinstance(body, str):
        raise web.HTTPBadGateway(text="空间响应格式无效")
    try:
        parsed = json.loads(body)
    except ValueError:
        start, end = body.find("("), body.rfind(")")
        if start < 0 or end <= start:
            raise web.HTTPBadGateway(text="空间响应格式无效")
        try:
            parsed = json.loads(body[start + 1:end])
        except ValueError:
            raise web.HTTPBadGateway(text="空间响应格式无效")
    if not isinstance(parsed, dict) or parsed.get("code") != 0:
        raise web.HTTPBadGateway(text="空间接口返回错误")
    return parsed



def parse_qzone_page(result):
    return parse_qzone_object(result).get("data")



def zone_text(value, limit):
    if not isinstance(value, str):
        return ""
    text = value.replace("\r\n", "\n").replace("\r", "\n")
    text = re.sub(r"(?i)<br\s*/?>", "\n", text)
    text = re.sub(r"<[^>]*>", "", text)
    text = html.unescape(text)
    text = "".join(ch for ch in text if ch in "\n\t" or ord(ch) >= 32)
    return text.strip()[:limit]



def zone_time(value):
    if isinstance(value, bool):
        return None
    if isinstance(value, (int, float)):
        number = int(value)
    elif isinstance(value, str) and value.isdigit():
        number = int(value)
    else:
        return None
    if number > 10_000_000_000:
        number //= 1000
    if number < 1_000_000_000 or number > 4_000_000_000:
        return None
    return number



def zone_user_id(value):
    text = str(value) if isinstance(value, int) and not isinstance(value, bool) else value if isinstance(value, str) else ""
    return text if text.isdigit() and text != "0" and len(text) <= 12 else ""



def remember_feed_image(app, raw, now):
    if not isinstance(raw, str) or not raw or len(raw) > 2000:
        return None
    try:
        url = urlsplit(raw.strip())
    except ValueError:
        return None
    host = (url.hostname or "").lower().rstrip(".")
    if (url.scheme not in ("http", "https") or not host or url.username or url.password or
            url.port not in (None, 80, 443)):
        return None
    if not any(host == suffix or host.endswith("." + suffix) for suffix in FEED_IMAGE_HOSTS):
        return None
    cache = app["qzone_photos"]
    for key in list(cache):
        if cache[key]["expires"] < now:
            del cache[key]
    while len(cache) > 400:
        del cache[next(iter(cache))]
    handle = secrets.token_urlsafe(18)
    cache[handle] = {"url": urlunsplit(("https", host, url.path, url.query, "")),
                     "account": app["account"], "expires": now + 300}
    return handle



def normalize_feeds(app, parsed, pos):
    msglist = parsed.get("msglist") or []
    if not isinstance(msglist, list):
        raise web.HTTPBadGateway(text="说说列表格式无效")
    now = time.time()
    items = []
    for item in msglist[:20]:
        if not isinstance(item, dict):
            continue
        tid = item.get("tid")
        if not isinstance(tid, str) or not ZONE_TID.fullmatch(tid):
            continue
        images = []
        pics = item.get("pic") if isinstance(item.get("pic"), list) else []
        for pic in pics[:9]:
            if not isinstance(pic, dict):
                continue
            handle = None
            for key in ("url2", "url3", "url1", "url", "smallurl"):
                handle = remember_feed_image(app, pic.get(key), now)
                if handle:
                    break
            if handle:
                images.append(handle)
        content = zone_text(item.get("content"), 4000)
        if not content and not images:
            continue
        comments = []
        raw_comments = item.get("commentlist") if isinstance(item.get("commentlist"), list) else []
        for comment in raw_comments[:30]:
            if not isinstance(comment, dict):
                continue
            comment_text = zone_text(comment.get("content"), 1000)
            if not comment_text:
                continue
            comment_id = comment.get("tid")
            comments.append({
                "id": comment_id if isinstance(comment_id, str) and ZONE_TID.fullmatch(comment_id) else "",
                "content": comment_text,
                "name": zone_text(comment.get("name") or comment.get("nick"), 40),
                "user_id": zone_user_id(comment.get("uin")),
                "time": zone_time(comment.get("createTime")),
            })
        items.append({
            "tid": tid,
            "content": content,
            "time": zone_time(item.get("createTime")),
            "name": zone_text(item.get("name") or item.get("nickname"), 40),
            "user_id": zone_user_id(item.get("uin")),
            "source": zone_text(item.get("source_name"), 24),
            "images": images,
            "comments": comments,
        })
    shown = msglist[:20]
    return {"items": items, "next_pos": pos + len(shown), "has_more": len(shown) >= 20}



async def qzone_feeds(request):
    raw_pos = request.rel_url.query.get("pos", "0")
    if not raw_pos.isdigit() or int(raw_pos) > 500:
        raise web.HTTPBadRequest(text="分页位置无效")
    pos = int(raw_pos)
    await action(request.app, "get_login_info")
    parsed = parse_qzone_object(await action(request.app, "qzone_list_feeds", {"pos": pos}))
    return web.json_response(normalize_feeds(request.app, parsed, pos))



async def qzone_albums(request):
    await action(request.app, "get_login_info")
    return web.json_response({"data": parse_qzone_page(await action(request.app, "qzone_list_albums"))})



async def qzone_photos(request):
    album_id = request.match_info["album_id"]
    if not album_id or len(album_id) > 200:
        raise web.HTTPBadRequest(text="相册标识无效")
    await action(request.app, "get_login_info")
    data = parse_qzone_page(await action(request.app, "qzone_list_photos", {"album_id": album_id}))
    if not isinstance(data, dict) or not isinstance(data.get("photoList"), list):
        raise web.HTTPBadGateway(text="空间照片列表格式无效")
    now = time.time()
    cache = request.app["qzone_photos"]
    for key in list(cache):
        if cache[key]["expires"] < now:
            del cache[key]
    while len(cache) > 400:
        del cache[next(iter(cache))]
    photos = []
    for item in data["photoList"][:100]:
        if not isinstance(item, dict):
            continue
        raw_url = item.get("pre") or item.get("url") or ""
        thumbnail = None
        if isinstance(raw_url, str):
            try:
                url = urlsplit(raw_url)
                if (url.scheme in ("http", "https") and url.hostname and
                    url.hostname.endswith(".photo.store.qq.com") and
                    not url.username and not url.password and url.port in (None, 80, 443)):
                    thumbnail = secrets.token_urlsafe(18)
                    cache[thumbnail] = {"url": urlunsplit(("https", url.hostname, url.path, url.query, "")),
                                        "account": request.app["account"], "expires": now + 300}
            except ValueError:
                pass
        photos.append({"id": str(item.get("lloc") or ""), "name": str(item.get("name") or ""),
                       "thumbnail": thumbnail})
    return web.json_response({"photos": photos, "total": data.get("totalInAlbum")})



async def qzone_thumbnail(request):
    entry = request.app["qzone_photos"].get(request.match_info["handle"])
    if not entry or entry["expires"] < time.time() or entry["account"] != request.app["account"]:
        raise web.HTTPNotFound()
    try:
        async with media_request(request.app, entry["url"],
                                 headers={"Referer": "https://user.qzone.qq.com/"}) as response:
            if response.status != 200 or (response.content_length or 0) > MAX_IMAGE_BYTES:
                raise web.HTTPBadGateway(text="照片加载失败")
            data = bytearray()
            async for chunk in response.content.iter_chunked(65536):
                data.extend(chunk)
                if len(data) > MAX_IMAGE_BYTES:
                    raise web.HTTPBadGateway(text="照片过大")
    except (ClientError, asyncio.TimeoutError, OSError):
        raise web.HTTPBadGateway(text="照片加载失败")
    content_type = image_type(data)
    if not content_type:
        raise web.HTTPBadGateway(text="照片内容无效")
    return web.Response(body=bytes(data), content_type=content_type, headers={"Cache-Control": "private, no-store"})



async def qzone_modify(request):
    operation = request.match_info["operation"]
    names = {"create_album": ("qzone_create_album", ("name", "description")),
             "delete_album": ("qzone_delete_album", ("album_id",)),
             "delete_photo": ("qzone_delete_photo", ("album_id", "photo_id")),
             "delete_post": ("qzone_delete", ("tid",)),
             "comment": ("qzone_comment", ("tid", "content", "user_id"))}
    if operation not in names:
        raise web.HTTPNotFound()
    body = await request.json()
    if not isinstance(body, dict):
        raise web.HTTPBadRequest(text="请求格式无效")
    name, keys = names[operation]
    params = {key: body[key] for key in keys if key in body}
    for key, value in params.items():
        if key == "user_id":
            if not isinstance(value, int) or isinstance(value, bool) or value <= 0:
                raise web.HTTPBadRequest(text="QQ 号无效")
        elif not isinstance(value, str) or len(value) > 4000:
            raise web.HTTPBadRequest(text="参数格式无效")
    return web.json_response({"ok": True, "data": await action(request.app, name, params)})



async def qzone_publish(request):
    body = await request.json()
    text = body.get("text", "") if isinstance(body, dict) else ""
    images = body.get("images", []) if isinstance(body, dict) else []
    visibility = body.get("visibility", "public") if isinstance(body, dict) else "public"
    if visibility not in ("public", "friends", "private"):
        raise web.HTTPBadRequest(text="可见范围无效")
    if not isinstance(images, list) or len(images) > 9:
        raise web.HTTPBadRequest(text="最多选择 9 张图片")
    if not isinstance(text, str) or len(text) > 4000 or (not text.strip() and not images):
        raise web.HTTPBadRequest(text="请输入不超过 4000 字的说说或选择图片")
    encoded = []
    total = 0
    for value in images:
        raw = decode_image(value)
        total += len(raw)
        if total > 4 * 1024 * 1024:
            raise web.HTTPBadRequest(text="图片总大小不能超过 4 MB")
        encoded.append("base64://" + base64.b64encode(raw).decode("ascii"))
    result = await action(request.app, "qzone_publish", {"content": text, "images": encoded, "visibility": visibility})
    return web.json_response({"ok": True, "data": result})

