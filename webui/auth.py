"""Session authentication, CSRF enforcement, CSP headers, and URL checks."""
from __future__ import annotations

import hashlib
import hmac
import json
import secrets
import time
from urllib.parse import urlsplit

from aiohttp import web

SESSION_SECONDS = 12 * 60 * 60


def authorized(request):
    token = request.cookies.get("ds_session", "")
    session = request.app["sessions"].get(token)
    if not session or session["expires"] < time.time():
        request.app["sessions"].pop(token, None)
        return False
    return True



@web.middleware
async def guard(request, handler):
    if request.path.startswith("/api/") and request.path not in ("/api/login", "/api/session"):
        if not authorized(request):
            raise web.HTTPUnauthorized(text="需要登录")
        if request.method not in ("GET", "HEAD"):
            session = request.app["sessions"][request.cookies["ds_session"]]
            if not hmac.compare_digest(request.headers.get("X-CSRF-Token", ""), session["csrf"]):
                raise web.HTTPForbidden(text="请求验证失败")
    response = await handler(request)
    response.headers["X-Content-Type-Options"] = "nosniff"
    response.headers["Referrer-Policy"] = "no-referrer"
    response.headers["Content-Security-Policy"] = "default-src 'self'; connect-src 'self'; img-src 'self' data:; style-src 'self'; script-src 'self'; frame-ancestors 'none'; base-uri 'none'"
    if request.path.startswith("/api/avatars/"):
        response.headers["Cache-Control"] = "private, max-age=3600"
    elif request.path.startswith("/api/"):
        response.headers["Cache-Control"] = "no-store"
    return response



async def session_info(request):
    if not authorized(request):
        return web.json_response({"authenticated": False})
    session = request.app["sessions"][request.cookies["ds_session"]]
    return web.json_response({"authenticated": True, "csrf": session["csrf"]})



async def login(request):
    ip = request.remote or "unknown"
    now = time.monotonic()
    attempts = [t for t in request.app["attempts"].get(ip, []) if now - t < 60]
    if len(attempts) >= 5:
        raise web.HTTPTooManyRequests(text="登录尝试过多，请稍后再试")
    request.app["attempts"][ip] = attempts + [now]
    try:
        payload = await request.json()
    except (ValueError, json.JSONDecodeError):
        raise web.HTTPBadRequest(text="请求格式无效")
    if not isinstance(payload, dict):
        raise web.HTTPBadRequest(text="请求格式无效")
    password = payload.get("password", "")
    if not isinstance(password, str) or not hmac.compare_digest(
        hashlib.sha256(password.encode()).digest(), hashlib.sha256(request.app["cfg"].admin_password.encode()).digest()
    ):
        raise web.HTTPUnauthorized(text="密码错误")
    request.app["attempts"].pop(ip, None)
    token, csrf = secrets.token_urlsafe(32), secrets.token_urlsafe(32)
    request.app["sessions"][token] = {"csrf": csrf, "expires": time.time() + SESSION_SECONDS}
    response = web.json_response({"authenticated": True, "csrf": csrf})
    response.set_cookie("ds_session", token, httponly=True, secure=request.app["cfg"].secure_cookie,
                        samesite="Strict", max_age=SESSION_SECONDS, path="/")
    return response



async def logout(request):
    request.app["sessions"].pop(request.cookies.get("ds_session", ""), None)
    response = web.json_response({"ok": True})
    response.del_cookie("ds_session", path="/")
    return response



def validate_upstream_url(value, allowed_schemes):
    try:
        parts = urlsplit(value)
        if (parts.scheme not in allowed_schemes or not parts.hostname or parts.username or
                parts.password or parts.fragment or "access_token" in parts.query.lower()):
            raise ValueError()
        _ = parts.port
    except ValueError as exc:
        raise SystemExit("Invalid upstream URL; use a supported URL without credentials") from exc

