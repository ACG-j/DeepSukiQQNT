"""Conversation listing, history sync, sending, contacts, and group member routes."""
from __future__ import annotations

import base64
import json
import secrets
import sqlite3
import time

from aiohttp import web

from media import cache_image_bytes, queue_media
from segments import (
    clean_name,
    decode_image,
    has_outgoing_content,
    normalize_parts,
    preview_text,
    sequence_of,
)
from storage import StoredMessage, message_parts, present_segments, reply_segment, store_message
from upstream import action, record_log

async def conversations(request):
    db = request.app["db"]
    rows = db.execute("""SELECT m.kind, m.peer,
        COALESCE(c.name, CASE WHEN m.kind='private' AND m.direction='in' THEN m.display_name ELSE m.peer END),
        m.timestamp, m.segments, m.direction
        FROM (
            SELECT kind, peer, display_name, timestamp, segments, direction, id, account,
                   ROW_NUMBER() OVER (PARTITION BY kind, peer ORDER BY timestamp DESC, id DESC) AS rn
            FROM messages WHERE account=?
        ) m
        LEFT JOIN contacts c ON c.account=m.account AND c.kind=m.kind AND c.peer=m.peer
        WHERE m.rn=1
        ORDER BY m.timestamp DESC, m.id DESC
        LIMIT 200""",
        (request.app["account"],)).fetchall()
    cache = {}
    account = request.app["account"]
    return web.json_response({"items": [{"kind": r[0], "peer": r[1], "name": r[2],
        "time": r[3], "message": present_segments(db, account, r[0], r[1], json.loads(r[4]), cache),
        "direction": r[5]} for r in rows]})



async def messages(request):
    kind, peer = request.match_info["kind"], request.match_info["peer"]
    if kind not in ("private", "group") or not peer.isdigit():
        raise web.HTTPBadRequest(text="会话无效")
    args = [request.app["account"], kind, peer]
    where = ""
    if "before_time" in request.query or "before_id" in request.query:
        try:
            before_time, before_id = int(request.query["before_time"]), int(request.query["before_id"])
            if before_time < 0 or before_id <= 0:
                raise ValueError()
        except (KeyError, ValueError):
            raise web.HTTPBadRequest(text="历史游标无效")
        where = " AND (timestamp < ? OR (timestamp = ? AND id < ?))"
        args.extend([before_time, before_time, before_id])
    rows = request.app["db"].execute("""SELECT id,sender,display_name,timestamp,segments,direction,delivery,source_message_id
        FROM messages WHERE account=? AND kind=? AND peer=?""" + where +
        " ORDER BY timestamp DESC,id DESC LIMIT 101", args).fetchall()
    has_more = len(rows) > 100
    rows = rows[:100]
    cache = {}
    account = request.app["account"]
    items = [{"id": r[0], "sender": r[1], "name": r[2], "time": r[3],
              "message": present_segments(request.app["db"], account, kind, peer, json.loads(r[4]), cache),
              "direction": r[5], "delivery": r[6], "source_id": r[7]} for r in reversed(rows)]
    cursor = {"time": items[0]["time"], "id": items[0]["id"]} if has_more and items else None
    return web.json_response({"items": items, "next_cursor": cursor})



async def group_history_sequence(app, account, peer):
    db = app["db"]
    stable = db.execute("""SELECT sequence FROM messages
        WHERE account=? AND kind='group' AND peer=? AND sequence > 0
        ORDER BY timestamp DESC,id DESC LIMIT 1""", (account, peer)).fetchone()
    if stable:
        return stable[0]
    latest = db.execute("""SELECT source_message_id,sender,timestamp FROM messages
        WHERE account=? AND kind='group' AND peer=? AND source_message_id IS NOT NULL
        ORDER BY timestamp DESC,id DESC LIMIT 1""", (account, peer)).fetchone()
    if not latest:
        raise web.HTTPConflict(text="尚无可定位的群消息，无法确定历史序号")
    invalid = "群消息序号不可用；收到新消息后可重试"
    msgid = sequence_of(latest[0])
    if msgid is None:
        raise web.HTTPConflict(text=invalid)
    try:
        detail = await action(app, "get_msg", {"message_id": msgid})
    except web.HTTPException:
        raise web.HTTPConflict(text=invalid) from None
    if not isinstance(detail, dict) or detail.get("message_type") != "group" \
            or sequence_of(detail.get("group_id")) != sequence_of(peer) \
            or sequence_of(detail.get("message_id")) != msgid:
        raise web.HTTPConflict(text=invalid)
    sender = detail.get("sender")
    sequence = sequence_of(detail.get("real_id"))
    if not sequence or not isinstance(sender, dict) or sequence_of(sender.get("user_id")) != sequence_of(latest[1]) \
            or sequence_of(detail.get("time")) != sequence_of(latest[2]):
        raise web.HTTPConflict(text=invalid)
    return sequence



async def sync_history(request):
    kind, peer = request.match_info["kind"], request.match_info["peer"]
    if kind not in ("private", "group") or not peer.isdigit():
        raise web.HTTPBadRequest(text="会话无效")
    app = request.app
    login_data = await action(app, "get_login_info")
    if not login_data or not login_data.get("user_id"):
        raise web.HTTPConflict(text="QQ 未在线")
    account = str(login_data["user_id"])
    params = {"user_id" if kind == "private" else "group_id": int(peer), "count": 20}
    if kind == "group":
        params["message_seq"] = await group_history_sequence(app, account, peer)
    source_scope = app["source_scope"]
    result = await action(app, "get_friend_msg_history" if kind == "private" else "get_group_msg_history", params)
    if source_scope != app["source_scope"]:
        # A response spanning a reconnect must not share transient IDs with either endpoint epoch.
        source_scope = secrets.token_hex(12)
    rows = []
    with app["db"] as db:
        for item in (result or {}).get("messages", []):
            message = message_parts(item, context=(account, kind, peer))
            if message and (message.source_id or message.sequence):
                row = store_message(db, message, source_scope)
                if row is not None:
                    rows.append(row)
    for row in rows:
        queue_media(app, row)
    return web.json_response({"added": len(rows)})



async def send_message(request):
    kind, peer = request.match_info["kind"], request.match_info["peer"]
    if kind not in ("private", "group") or not peer.isdigit():
        raise web.HTTPBadRequest(text="会话无效")
    data = await request.json()
    if not isinstance(data, dict):
        raise web.HTTPBadRequest(text="请求格式无效")
    image = data.get("image")
    segments = normalize_parts(data, kind)
    raw_image = decode_image(image) if image else None
    if not has_outgoing_content(segments) and raw_image is None:
        raise web.HTTPBadRequest(text="请输入不超过 4000 字的消息、表情或图片")
    login_data = await action(request.app, "get_login_info")
    if not login_data or not login_data.get("user_id"):
        raise web.HTTPConflict(text="QQ 未在线")
    account = str(login_data["user_id"])
    reply_to = data.get("reply_to")
    if reply_to not in (None, ""):
        segments.insert(0, reply_segment(request.app["db"], account, kind, peer, reply_to))
    if raw_image is not None:
        segments.append({"type": "image", "data": {"file": "base64://" + base64.b64encode(raw_image).decode("ascii")}})
    params = {"user_id" if kind == "private" else "group_id": int(peer),
              "message": segments}
    app = request.app
    source_scope = app["source_scope"]
    result = await action(app, "send_private_msg" if kind == "private" else "send_group_msg", params)
    if source_scope != app["source_scope"]:
        source_scope = secrets.token_hex(12)
    raw_id = sequence_of((result or {}).get("message_id"))
    stored_segments = segments if raw_image is None else [*segments[:-1], {"type": "image", "data": {}}]
    message = StoredMessage(account, kind, peer, account, "我", int(time.time()),
                            json.dumps(stored_segments, ensure_ascii=False), "out",
                            str(raw_id) if raw_id else None, sequence_of((result or {}).get("real_id")))
    try:
        with app["db"] as db:
            row = store_message(db, message, source_scope, "sent")
            if row is not None and raw_image is not None:
                cache_image_bytes(db, row, len(stored_segments) - 1, raw_image)
    except sqlite3.Error:
        # OneBot has already sent it. Do not report a send failure that invites a duplicate.
        record_log(app, "warn", "webui", "消息已发送，但未能保存到本地记录")
        return web.json_response({"ok": True, "saved": False})
    return web.json_response({"ok": True})



async def contacts(request):
    result = {}
    for key, name in (("friends", "get_friend_list"), ("groups", "get_group_list")):
        try:
            result[key] = await action(request.app, name) or []
        except web.HTTPException:
            result[key] = []
    if request.app["account"]:
        rows = []
        for item in result["friends"]:
            if isinstance(item, dict) and item.get("user_id"):
                rows.append((request.app["account"], "private", str(item["user_id"]),
                             str(item.get("remark") or item.get("nickname") or item["user_id"])))
        for item in result["groups"]:
            if isinstance(item, dict) and item.get("group_id"):
                rows.append((request.app["account"], "group", str(item["group_id"]),
                             str(item.get("group_name") or item["group_id"])))
        request.app["db"].executemany("INSERT OR REPLACE INTO contacts(account,kind,peer,name) VALUES(?,?,?,?)", rows)
        request.app["db"].commit()
    return web.json_response(result)



async def group_members(request):
    peer = request.match_info["peer"]
    if not peer.isdigit():
        raise web.HTTPBadRequest(text="会话无效")
    result = await action(request.app, "get_group_member_list", {"group_id": int(peer)})
    if not isinstance(result, list):
        raise web.HTTPBadGateway(text="群成员列表无效")
    members = []
    for item in result[:3000]:
        if not isinstance(item, dict) or item.get("user_id") in (None, ""):
            continue
        user_id = str(item["user_id"])
        if not user_id.isdigit() or user_id == "0":
            continue
        card = item.get("card")
        nickname = item.get("nickname")
        name = clean_name(card) if isinstance(card, str) else ""
        if not name and isinstance(nickname, str):
            name = clean_name(nickname)
        members.append({"user_id": user_id, "name": name or user_id})
    return web.json_response({"members": members})

