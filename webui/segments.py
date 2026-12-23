"""Pure message-segment normalization, preview, and face helpers."""
from __future__ import annotations

import base64
import binascii
import json
from pathlib import Path

from aiohttp import web

ROOT = Path(__file__).parent
MAX_IMAGE_BYTES = 4 * 1024 * 1024
MAX_PARTS = 40
MAX_TEXT = 4000


def sequence_of(value):
    if type(value) is int:
        number = value
    elif isinstance(value, str) and value.isascii() and value.isdecimal() and len(value) <= 19:
        number = int(value)
    else:
        return None
    return number if 0 < number <= 2**63 - 1 else None



def load_faces():
    path = ROOT / "faces.json"
    if not path.exists():
        path = ROOT / "src" / "data" / "faces.json"
    if not path.exists():
        raise SystemExit("Missing faces.json")
    faces = {}
    for row in json.loads(path.read_text(encoding="utf-8")):
        if isinstance(row, dict) and isinstance(row.get("id"), int) and isinstance(row.get("name"), str) and row["name"]:
            faces[row["id"]] = row["name"]
    if not faces:
        raise SystemExit("faces.json is empty")
    return faces



FACES = load_faces()


def clean_name(value):
    if not isinstance(value, str):
        return ""
    cleaned = "".join(ch for ch in value if ch.isprintable() and ch not in "\r\n\t")
    return " ".join(cleaned.split())[:32]



def mention_display(value):
    name = clean_name(value) if isinstance(value, str) else ""
    if not name or name.startswith("@"):
        return name
    return f"@{name}"



def face_id_of(value):
    if isinstance(value, bool):
        return None
    if isinstance(value, int):
        number = value
    elif isinstance(value, str) and value.isdigit() and len(value) <= 6:
        number = int(value)
    else:
        return None
    return number if number in FACES else None



def image_type(data):
    if data.startswith(b"\x89PNG\r\n\x1a\n"):
        return "image/png"
    if data.startswith(b"\xff\xd8\xff"):
        return "image/jpeg"
    if data.startswith((b"GIF87a", b"GIF89a")):
        return "image/gif"
    if data.startswith(b"RIFF") and data[8:12] == b"WEBP":
        return "image/webp"
    return None



def segment_preview(segment):
    if not isinstance(segment, dict):
        return ""
    kind = segment.get("type")
    data = segment.get("data") if isinstance(segment.get("data"), dict) else {}
    if kind == "text":
        value = data.get("text")
        return value if isinstance(value, str) else ""
    if kind == "image":
        is_flash = bool(data.get("is_flash")) or data.get("sub_type") == "flash" or data.get("type") == "flash"
        return "[闪照]" if is_flash else "[图片]"
    if kind == "face":
        face_id = face_id_of(data.get("id"))
        name = FACES.get(face_id) if face_id is not None else None
        if name:
            return f"[{name}]"
        number = data.get("id")
        if isinstance(number, int) and not isinstance(number, bool) and 0 <= number <= 100000:
            return f"[表情 {number}]"
        if isinstance(number, str) and number.isdigit() and len(number) <= 6:
            return f"[表情 {number}]"
        return "[表情]"
    if kind == "at":
        if data.get("qq") == "all":
            return "@全体成员"
        name = clean_name(data.get("name")) if isinstance(data.get("name"), str) else ""
        if name:
            return f"@{name}"
        qq = data.get("qq")
        if isinstance(qq, (str, int)) and not isinstance(qq, bool) and str(qq).isdigit():
            return f"@{qq}"
        return "@"
    if kind == "mface":
        summary = data.get("summary")
        if isinstance(summary, str) and summary.strip():
            return clean_name(summary) or "[商城表情]"
        return "[商城表情]"
    if kind == "reply":
        return ""
    return {"record": "[语音]", "video": "[视频]", "file": "[文件]", "dice": "[骰子]", "rps": "[猜拳]", "poke": "[戳一戳]"}.get(
        kind, "[消息]")



def preview_text(segments):
    if not isinstance(segments, list):
        return ""
    text = "".join(segment_preview(segment) for segment in segments)
    return " ".join(text.split())[:80]



def normalize_parts(data, kind):
    parts = data.get("parts")
    if parts is None:
        text = data.get("text", "")
        if not isinstance(text, str) or len(text) > MAX_TEXT:
            raise web.HTTPBadRequest(text="请输入不超过 4000 字的消息或选择图片")
        parts = [{"type": "text", "text": text}] if text.strip() else []
    if not isinstance(parts, list) or len(parts) > MAX_PARTS:
        raise web.HTTPBadRequest(text="消息段过多")
    segments = []
    total = 0
    for part in parts:
        if not isinstance(part, dict):
            raise web.HTTPBadRequest(text="消息段无效")
        part_type = part.get("type")
        if part_type == "text":
            value = part.get("text", "")
            if not isinstance(value, str):
                raise web.HTTPBadRequest(text="消息段无效")
            total += len(value)
            if total > MAX_TEXT:
                raise web.HTTPBadRequest(text="请输入不超过 4000 字的消息或选择图片")
            if value:
                segments.append({"type": "text", "data": {"text": value}})
        elif part_type == "at":
            if kind != "group":
                raise web.HTTPBadRequest(text="只有群聊可以@")
            qq = part.get("qq")
            if qq == "all":
                segments.append({"type": "at", "data": {"qq": "all"}})
            elif isinstance(qq, str) and qq.isdigit() and qq != "0" and len(qq) <= 20:
                payload = {"qq": qq}
                name = mention_display(part.get("name"))
                if name:
                    payload["name"] = name
                segments.append({"type": "at", "data": payload})
            else:
                raise web.HTTPBadRequest(text="@对象无效")
        elif part_type == "face":
            face_id = face_id_of(part.get("id"))
            if face_id is None:
                raise web.HTTPBadRequest(text="表情无效")
            segments.append({"type": "face", "data": {"id": str(face_id)}})
        else:
            raise web.HTTPBadRequest(text="不支持的消息段")
    return segments



def has_outgoing_content(segments):
    for segment in segments:
        if segment["type"] == "reply":
            continue
        if segment["type"] == "text" and not segment["data"]["text"].strip():
            continue
        return True
    return False



def decode_image(value):
    if not isinstance(value, str) or len(value) > ((MAX_IMAGE_BYTES + 2) // 3) * 4:
        raise web.HTTPBadRequest(text="图片过大或格式无效")
    try:
        raw = base64.b64decode(value, validate=True)
    except (ValueError, binascii.Error):
        raise web.HTTPBadRequest(text="图片编码无效")
    if not raw or len(raw) > MAX_IMAGE_BYTES or not image_type(raw):
        raise web.HTTPBadRequest(text="只支持不超过 4 MB 的 PNG、JPEG、GIF 或 WebP 图片")
    return raw

