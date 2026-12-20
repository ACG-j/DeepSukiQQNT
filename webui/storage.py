"""SQLite persistence, event deduplication, and message lookup helpers."""
from __future__ import annotations

import json
from pathlib import Path
import sqlite3
import time
from typing import NamedTuple

from aiohttp import web

from segments import (
    clean_name,
    face_id_of,
    mention_display,
    preview_text,
    segment_preview,
    sequence_of,
)

DB_LOCK_WAIT_MS = 50
_DEFAULT_SOURCE_SCOPE = "legacy"


def backfill_sequences(db):
    rows = db.execute(
        "SELECT id, event_key FROM messages WHERE sequence IS NULL AND event_key LIKE '%:seq:%'").fetchall()
    for row_id, key in rows:
        marker = ":seq:"
        index = key.rfind(marker)
        if index < 0:
            continue
        number = sequence_of(key[index + len(marker):])
        if number:
            db.execute("UPDATE messages SET sequence=? WHERE id=? AND sequence IS NULL", (number, row_id))



def lookup_quote(db, account, kind, peer, reply_id, cache):
    if isinstance(reply_id, bool) or not isinstance(reply_id, (str, int)):
        return None
    reply_id = str(reply_id).strip()
    if not reply_id.isdigit() or len(reply_id) > 20:
        return None
    key = ("quote", account, kind, peer, reply_id)
    if key in cache:
        return cache[key]
    matches = db.execute("""SELECT id, display_name, segments, timestamp FROM messages
        WHERE account=? AND kind=? AND peer=? AND source_message_id=?
        ORDER BY id DESC LIMIT 2""", (account, kind, peer, reply_id)).fetchall()
    row = matches[0] if len(matches) == 1 else None
    # With multiple local cache addresses, showing no preview is safer than
    # arbitrarily attributing the quote to the most recently saved message.
    if not matches:
        sequence = sequence_of(reply_id)
        if sequence:
            row = db.execute("""SELECT id, display_name, segments, timestamp FROM messages
                WHERE account=? AND kind=? AND peer=? AND sequence=?
                ORDER BY id DESC LIMIT 1""", (account, kind, peer, sequence)).fetchone()
    quote = None
    if row:
        try:
            stored = json.loads(row[2])
        except (TypeError, ValueError):
            stored = []
        quote = {"local_id": row[0], "name": row[1] or "", "text": preview_text(stored) or "空消息", "time": row[3]}
    cache[key] = quote
    return quote



def sender_name(db, account, kind, peer, qq, cache):
    key = ("name", account, kind, peer, str(qq))
    if key in cache:
        return cache[key]
    row = db.execute("""SELECT display_name FROM messages
        WHERE account=? AND kind=? AND peer=? AND sender=? AND display_name!=''
        ORDER BY timestamp DESC, id DESC LIMIT 1""", (account, kind, peer, str(qq))).fetchone()
    name = clean_name(row[0]) if row and row[0] and row[0] != str(qq) else ""
    cache[key] = name
    return name



def public_segment(segment):
    # The browser fetches image bytes by authenticated message ID, not raw QQ URLs.
    if not isinstance(segment, dict) or not isinstance(segment.get("type"), str):
        return None
    kind = segment["type"]
    data = segment.get("data") if isinstance(segment.get("data"), dict) else {}
    if kind == "image":
        return {"type": "image", "data": {}}
    copied = {}
    if kind == "text":
        value = data.get("text")
        copied = {"text": value if isinstance(value, str) else ""}
    elif kind == "face":
        face_id = data.get("id")
        if face_id is not None and not isinstance(face_id, bool):
            copied["id"] = str(face_id)
        if data.get("raw_type") in ("small_emoji", "big_emoji"):
            copied["raw_type"] = data["raw_type"]
    elif kind == "at":
        qq = data.get("qq")
        if qq == "all":
            copied["qq"] = "all"
        elif isinstance(qq, (str, int)) and not isinstance(qq, bool) and str(qq).isdigit() and len(str(qq)) <= 20:
            copied["qq"] = str(qq)
        name = clean_name(data["name"]) if isinstance(data.get("name"), str) else ""
        if name:
            copied["name"] = name
    elif kind == "reply":
        reply_id = data.get("id")
        if isinstance(reply_id, (str, int)) and not isinstance(reply_id, bool):
            copied["id"] = str(reply_id)
    elif kind == "mface":
        summary = data.get("summary")
        if isinstance(summary, str) and summary.strip():
            copied["summary"] = clean_name(summary) or "[商城表情]"
    elif kind not in ("record", "video", "file", "dice", "rps", "poke"):
        return None
    return {"type": kind, "data": copied}



def present_segments(db, account, kind, peer, segments, cache=None):
    if cache is None:
        cache = {}
    if not isinstance(segments, list):
        return []
    output = []
    for segment in segments:
        copied = public_segment(segment)
        if not copied:
            continue
        data = copied["data"]
        if copied["type"] == "reply" and data.get("id"):
            quote = lookup_quote(db, account, kind, peer, data["id"], cache)
            if quote:
                data["quote"] = quote
        elif copied["type"] == "at" and data.get("qq") not in (None, "all") and not data.get("name"):
            name = sender_name(db, account, kind, peer, data["qq"], cache)
            if name:
                data["name"] = name
        output.append(copied)
    return output



def reply_segment(db, account, kind, peer, reply_to):
    if isinstance(reply_to, bool) or not isinstance(reply_to, (str, int)):
        raise web.HTTPBadRequest(text="回复目标无效")
    reply_to = str(reply_to).strip()
    if not reply_to.isdigit() or reply_to == "0" or len(reply_to) > 20:
        raise web.HTTPBadRequest(text="回复目标无效")
    matches = db.execute("""SELECT sender, timestamp, segments FROM messages
        WHERE account=? AND kind=? AND peer=? AND source_message_id=?
        ORDER BY id DESC LIMIT 2""", (account, kind, peer, reply_to)).fetchall()
    if not matches:
        raise web.HTTPBadRequest(text="只能回复本会话里已保存的消息")
    if len(matches) > 1:
        raise web.HTTPConflict(text="该消息编号已被复用，无法确认要回复的消息")
    row = matches[0]
    payload = {"id": reply_to}
    if isinstance(row[0], str) and row[0].isdigit():
        payload["qq"] = row[0]
    if isinstance(row[1], int) and row[1] > 0:
        payload["time"] = row[1]
    try:
        stored = json.loads(row[2])
    except (TypeError, ValueError):
        stored = []
    preview = preview_text(stored)
    if preview:
        payload["text"] = preview
    return {"type": "reply", "data": payload}



def database(data_dir: Path):
    data_dir.mkdir(parents=True, exist_ok=True, mode=0o700)
    db = sqlite3.connect(data_dir / "messages.sqlite3", timeout=DB_LOCK_WAIT_MS / 1000)
    db.execute("PRAGMA journal_mode=WAL")
    db.execute("""CREATE TABLE IF NOT EXISTS messages (
        id INTEGER PRIMARY KEY, event_key TEXT UNIQUE, account TEXT NOT NULL,
        kind TEXT NOT NULL, peer TEXT NOT NULL, sender TEXT NOT NULL,
        display_name TEXT NOT NULL, timestamp INTEGER NOT NULL,
        segments TEXT NOT NULL, direction TEXT NOT NULL,
        delivery TEXT NOT NULL DEFAULT 'received', source_message_id TEXT,
        sequence INTEGER, source_scope TEXT
    )""")
    columns = {row[1] for row in db.execute("PRAGMA table_info(messages)")}
    if "source_message_id" not in columns:
        db.execute("ALTER TABLE messages ADD COLUMN source_message_id TEXT")
    if "sequence" not in columns:
        db.execute("ALTER TABLE messages ADD COLUMN sequence INTEGER")
    if "source_scope" not in columns:
        db.execute("ALTER TABLE messages ADD COLUMN source_scope TEXT")
    db.execute("""CREATE INDEX IF NOT EXISTS messages_conversation_time
        ON messages(account, kind, peer, timestamp DESC, id DESC)""")
    db.execute("CREATE INDEX IF NOT EXISTS messages_source ON messages(account, kind, peer, source_message_id)")
    db.execute("CREATE INDEX IF NOT EXISTS messages_sequence ON messages(account, kind, peer, sequence)")
    db.execute("""CREATE INDEX IF NOT EXISTS messages_scoped_source
        ON messages(account, kind, peer, source_scope, source_message_id)""")
    backfill_sequences(db)
    db.execute("CREATE TABLE IF NOT EXISTS metadata (key TEXT PRIMARY KEY, value TEXT NOT NULL)")
    db.execute("""CREATE TABLE IF NOT EXISTS contacts (
        account TEXT NOT NULL, kind TEXT NOT NULL, peer TEXT NOT NULL, name TEXT NOT NULL,
        PRIMARY KEY(account, kind, peer))""")
    db.execute("""CREATE TABLE IF NOT EXISTS message_media (
        message_id INTEGER NOT NULL, segment_index INTEGER NOT NULL, content_type TEXT NOT NULL,
        data BLOB NOT NULL, PRIMARY KEY(message_id, segment_index))""")
    db.commit()
    return db



class StoredMessage(NamedTuple):
    account: str
    kind: str
    peer: str
    sender: str
    name: str
    timestamp: int
    segments: str
    direction: str
    source_id: str | None
    sequence: int | None



def message_parts(event, *, context=None):
    if not isinstance(event, dict):
        return None
    if context is None:
        kind = event.get("message_type")
        account_id = sequence_of(event.get("self_id"))
        sender_id = sequence_of(event.get("user_id"))
        if kind not in ("private", "group") or account_id is None or sender_id is None:
            return None
        if kind == "private" and sender_id == account_id:
            # QQNT self events do not currently include the private peer.
            return None
        peer_id = sequence_of(event.get("group_id")) if kind == "group" else sender_id
        if peer_id is None:
            return None
        account, peer = str(account_id), str(peer_id)
    else:
        account, kind, peer = context
        sender = event.get("sender")
        sender_id = sequence_of(sender.get("user_id")) if isinstance(sender, dict) else None
        sender_id = sender_id or sequence_of(event.get("user_id"))
        if sender_id is None:
            return None
    sender = str(sender_id)
    sender_info = event.get("sender")
    if not isinstance(sender_info, dict):
        sender_info = {}
    segments = event.get("message", [])
    if isinstance(segments, str):
        segments = [{"type": "text", "data": {"text": segments}}]
    if not isinstance(segments, list):
        return None
    msgid = sequence_of(event.get("message_id"))
    return StoredMessage(account, kind, peer, sender,
                         str(sender_info.get("card") or sender_info.get("nickname") or sender),
                         sequence_of(event.get("time")) or (0 if context else int(time.time())),
                         json.dumps(segments, ensure_ascii=False), "out" if sender == account else "in",
                         str(msgid) if msgid else None, sequence_of(event.get("real_id")))



def store_message(db, message, source_scope, delivery="received"):
    """Store one message inside the caller's transaction; return only a new row ID."""
    prefix = f"{message.account}:{message.kind}:{message.peer}"
    seq_key = f"{prefix}:seq:{message.sequence}" if message.sequence else None
    provisional = None
    if message.source_id:
        scoped = db.execute("""SELECT id,sequence FROM messages
            WHERE account=? AND kind=? AND peer=? AND source_scope=? AND source_message_id=?
              AND sender=? AND direction=?
            ORDER BY id DESC LIMIT 1""",
            (message.account, message.kind, message.peer, source_scope, message.source_id,
             message.sender, message.direction)).fetchone()
        if scoped:
            if not message.sequence or scoped[1] == message.sequence:
                return None
            if scoped[1] is None:
                provisional = scoped[0]
    if seq_key:
        known = db.execute("SELECT id FROM messages WHERE event_key=?", (seq_key,)).fetchone()
        if known:
            return None
        if provisional is not None:
            # Preserve an existing row (and its cached media) written before real_id was known.
            db.execute("UPDATE messages SET event_key=?,sequence=? WHERE id=?",
                       (seq_key, message.sequence, provisional))
            return None
    cursor = db.execute("""INSERT INTO messages
        (event_key,account,kind,peer,sender,display_name,timestamp,segments,direction,
         source_message_id,sequence,source_scope,delivery) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)""",
        (seq_key, *message, source_scope, delivery))
    return cursor.lastrowid



def save_event(db, event, source_scope=_DEFAULT_SOURCE_SCOPE):
    message = message_parts(event)
    if not message:
        return False
    with db:
        return store_message(db, message, source_scope) is not None



def persist_event(app, message, source_scope):
    db = app["db"]
    change_account = app["account"] != message.account
    with db:
        if change_account:
            write_account(db, message.account)
        row = store_message(db, message, source_scope)
    if change_account:
        app["account"] = message.account
    return row



def write_account(db, account):
    db.execute("INSERT OR REPLACE INTO metadata(key,value) VALUES('account',?)", (account,))



def remember_account(app, account):
    if app["account"] != account:
        with app["db"] as db:
            write_account(db, account)
        app["account"] = account

