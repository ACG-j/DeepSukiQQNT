import importlib.util
import asyncio
import base64
import json
import sqlite3
from pathlib import Path
import tempfile
import unittest
from unittest import mock

from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

spec = importlib.util.spec_from_file_location("webui_server", Path(__file__).with_name("server.py"))
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class WebUITests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.temp = tempfile.TemporaryDirectory()
        module.DATA = Path(self.temp.name)
        module.ADMIN_PASSWORD = "correct horse battery"
        self.mock = web.Application()
        self.mock.router.add_post("/get_login_info", self.login_info)
        self.mock.router.add_post("/get_status", lambda _: web.json_response(
            {"status": "ok", "data": {"online": False}}))
        self.mock.router.add_post("/get_version_info", lambda _: web.json_response(
            {"status": "ok", "data": {"app_version": "0.2.3", "protocol_version": "v11"}}))
        self.mock.router.add_post("/send_private_msg", self.send_private)
        self.mock.router.add_post("/send_group_msg", self.send_group)
        self.mock.router.add_post("/get_group_member_list", self.group_members)
        self.mock.router.add_post("/get_friend_msg_history", lambda _: web.json_response(
            {"status": "ok", "data": {"messages": [
                {"message_id": 1, "real_id": 7, "time": 20, "sender": {"user_id": 200, "nickname": "Friend"},
                 "message": [{"type": "text", "data": {"text": "older"}}]}]}}))
        self.mock.router.add_post("/get_msg", self.message_detail)
        self.mock.router.add_post("/get_group_msg_history", self.group_history)
        self.mock.router.add_post("/qzone_list_albums", lambda _: web.json_response(
            {"status": "ok", "data": {"body": '_Callback({"code":0,"data":{"albumList":[]}});'}}))
        self.mock.router.add_post("/qzone_list_photos", lambda _: web.json_response(
            {"status": "ok", "data": {"body": json.dumps({"code": 0, "data": {
                "photoList": [{"lloc": "photo1", "name": "image", "pre": "http://img.photo.store.qq.com/a?token=fixture"}],
                "totalInAlbum": 1}})}}))
        self.mock.router.add_post("/qzone_publish", self.zone_publish)
        self.mock.router.add_post("/qzone_list_feeds", self.zone_feeds)
        self.mock.router.add_get("/management/config", lambda _: web.json_response(
            {"status": "ok", "data": {"revision": "v1", "endpoints": []}}))
        self.mock.router.add_get("/management/status", self.management_status)
        self.mock.router.add_get("/healthz", self.sign_health)
        self.mock.router.add_post("/management/validate", lambda _: web.json_response(
            {"status": "ok", "data": {"valid": True, "restart_required": True}}))
        self.mock.router.add_get("/management/suki", lambda _: web.json_response(
            {"status": "ok", "data": {"revision": "v1", "enabled": True, "active": True, "forced_off": False}}))
        self.mock.router.add_post("/management/suki/save", self.save_suki)
        self.mock.router.add_post("/management/login/start", lambda _: web.json_response(
            {"status": "ok", "data": {"started": True}}))
        self.mock.router.add_get("/management/v1/config", lambda _: web.json_response(
            {"revision": "fixture", "settings": {"max_workers": 16, "worker_idle_seconds": 1800}}))
        self.mock.router.add_post("/management/v1/save", lambda _: web.json_response(
            {"revision": "next", "settings": {"max_workers": 8, "worker_idle_seconds": 1800}, "restart_required": True}))
        self.mock.router.add_get("/event", self.event_stream)
        self.mock_server = TestServer(self.mock)
        await self.mock_server.start_server()
        module.ONEBOT = str(self.mock_server.make_url("/")).rstrip("/")
        module.MANAGEMENT_URL = module.ONEBOT
        module.MANAGEMENT_TOKEN = "fixture-management-token"
        module.QSIGN_URL = module.ONEBOT
        module.QSIGN_MANAGEMENT_TOKEN = "fixture-qsign-management"
        self.client = TestClient(TestServer(module.create_app()))
        await self.client.start_server()

    async def login_info(self, _request):
        if self._testMethodName == "test_status_keeps_version_when_login_info_fails":
            return web.Response(status=503)
        return web.json_response({"status": "ok", "data": {"user_id": 100, "nickname": "Bot"}})

    async def test_status_keeps_version_when_login_info_fails(self):
        await self.authenticate()
        response = await self.client.get("/api/status")
        self.assertEqual(response.status, 200)
        status = await response.json()
        self.assertEqual(status["qq"], "offline")
        self.assertIsNone(status["account"])
        self.assertEqual(status["version"]["app_version"], "0.2.3")

    async def send_private(self, request):
        self.sent_private = await request.json()
        return web.json_response({"status": "ok", "data": {"message_id": 99}})

    async def save_suki(self, request):
        self.suki_request = await request.json()
        return web.json_response({"status": "ok", "data": {"revision": "v2", "enabled": False, "active": False, "forced_off": False}})

    async def management_status(self, _request):
        url = getattr(self, "sign_url", module.ONEBOT + "/sign")
        return web.json_response({"status": "ok", "data": {"state": "idle", "sign_url": url,
                                  "sign_url_hidden": getattr(self, "sign_url_hidden", False)}})

    async def sign_health(self, _request):
        return web.json_response({"ok": True}, status=getattr(self, "sign_health_code", 200))

    async def send_group(self, request):
        self.sent_group = await request.json()
        return web.json_response({"status": "ok", "data": {"message_id": 100}})

    async def group_members(self, _request):
        return web.json_response({"status": "ok", "data": [
            {"user_id": 200, "nickname": "Nick", "card": "群名片", "title": "secret-title"},
            {"user_id": 201, "nickname": "OnlyNick", "card": ""},
        ]})

    async def message_detail(self, request):
        self.get_msg_request = await request.json()
        return web.json_response({"status": "ok", "data": getattr(self, "detail", {
            "message_type": "group", "group_id": 300, "message_id": 42,
            "sender": {"user_id": 200}, "time": 123, "real_id": 987})})

    async def event_stream(self, request):
        ws = web.WebSocketResponse()
        await ws.prepare(request)
        if self._testMethodName == "test_websocket_event_is_saved_and_survives_reopen":
            await ws.send_json({"post_type": "message", "self_id": 100, "user_id": 201,
                                "message_type": "private", "message_id": 42, "time": 123,
                                "message": [{"type": "text", "data": {"text": "from websocket"}}]})
        self.event_ws = ws
        async for _ in ws:
            pass
        return ws

    async def zone_publish(self, request):
        self.zone_request = await request.json()
        return web.json_response({"status": "ok", "data": {"code": 0, "tid": "fixture"}})

    async def group_history(self, request):
        self.group_history_request = await request.json()
        return web.json_response({"status": "ok", "data": {"messages": []}})

    async def asyncTearDown(self):
        await self.client.close()
        await self.mock_server.close()
        self.temp.cleanup()

    async def authenticate(self):
        response = await self.client.post("/api/login", json={"password": module.ADMIN_PASSWORD})
        self.assertEqual(response.status, 200)
        return (await response.json())["csrf"]

    async def test_logs_merge_millisecond_events_and_legacy_entries(self):
        await self.authenticate()
        app = self.client.server.app
        app["logs"].clear()
        app["logs"].append({"time": 100, "time_ms": 100500, "level": "info", "source": "qsign", "message": "new"})
        mock_entries = {"items": [{"time": 100, "level": "info", "source": "qqnt", "message": "old"}]}
        with mock.patch.object(module.upstream, "management_action", new_callable=mock.AsyncMock, return_value=mock_entries):
            response = await self.client.get("/api/logs")
            payload = await response.json()
        self.assertTrue(payload["qqnt_available"])
        self.assertEqual([item["message"] for item in payload["items"]], ["new", "old"])

    async def test_auth_and_csrf_are_required(self):
        self.assertEqual((await self.client.get("/api/conversations")).status, 401)
        csrf = await self.authenticate()
        self.assertEqual((await self.client.post("/api/conversations/private/200", json={"text": "hello"})).status, 403)
        sent = await self.client.post("/api/conversations/private/200",
                                      headers={"X-CSRF-Token": csrf}, json={"text": "hello"})
        self.assertEqual(sent.status, 200)
        self.assertEqual(len((await (await self.client.get("/api/conversations/private/200")).json())["items"]), 1)

    async def test_persistence_deduplication_and_account_isolation(self):
        await self.authenticate()
        app = self.client.server.app
        module.remember_account(app, "100")
        event = {"post_type": "message", "self_id": 100, "user_id": 200,
                 "message_type": "private", "message_id": 7, "time": 123,
                 "message": [{"type": "text", "data": {"text": "persist me"}}]}
        self.assertTrue(module.save_event(app["db"], event))
        self.assertFalse(module.save_event(app["db"], event))
        module.remember_account(app, "101")
        self.assertEqual((await (await self.client.get("/api/conversations")).json())["items"], [])
        app["db"].close()
        app["db"] = module.database()
        module.remember_account(app, "100")
        messages = (await (await self.client.get("/api/conversations/private/200")).json())["items"]
        self.assertEqual(messages[0]["message"][0]["data"]["text"], "persist me")

    async def wait_for(self, condition):
        async with asyncio.timeout(3):
            while not condition():
                await asyncio.sleep(.01)

    @staticmethod
    def message_fixture(source_id=1, sequence=100, *, account=100, sender=200, group=None):
        message = {"post_type": "message", "self_id": account, "user_id": sender,
                   "message_type": "group" if group else "private", "message_id": source_id,
                   "real_id": sequence, "time": 123,
                   "message": [{"type": "text", "data": {"text": "fixture"}}]}
        if group:
            message["group_id"] = group
        return message

    async def test_reused_local_id_has_distinct_sequences_after_reopen(self):
        app = self.client.server.app
        db = app["db"]
        self.assertTrue(module.save_event(db, self.message_fixture(), "before"))
        db.close()
        app["db"] = db = module.database()
        self.assertTrue(module.save_event(db, self.message_fixture(sequence=101), "after"))
        self.assertFalse(module.save_event(db, self.message_fixture(2, 100), "after"))
        self.assertFalse(module.save_event(db, self.message_fixture(3, 101), "after"))
        self.assertEqual(db.execute("SELECT sequence FROM messages ORDER BY id").fetchall(), [(100,), (101,)])

    async def test_messages_without_upstream_sequence_are_scoped_and_promoted(self):
        db = self.client.server.app["db"]
        draft = self.message_fixture(sequence=None)
        self.assertTrue(module.save_event(db, draft, "before"))
        self.assertFalse(module.save_event(db, draft, "before"))
        self.assertTrue(module.save_event(db, draft, "after"))
        self.assertFalse(module.save_event(db, self.message_fixture(sequence=101), "after"))
        self.assertFalse(module.save_event(db, draft, "after"))
        self.assertEqual(db.execute("SELECT source_scope,sequence FROM messages ORDER BY id").fetchall(),
                         [("before", None), ("after", 101)])

    async def test_websocket_retries_busy_store_and_saves_following_message(self):
        app = self.client.server.app
        await self.wait_for(lambda: hasattr(self, "event_ws") and app["connected"])
        await self.event_ws.send_json(["invalid event schema"])
        await self.event_ws.send_json({**self.message_fixture(), "sender": []})
        await self.wait_for(lambda: app["account"] == "100")
        db = app["db"]
        initial_wait = db.execute("PRAGMA busy_timeout").fetchone()[0]
        db.execute("PRAGMA busy_timeout=0")
        lock = sqlite3.connect(module.DATA / "messages.sqlite3")
        attempts = 0
        active = asyncio.Event()
        original = module.persist_event

        def watched(*args):
            nonlocal attempts
            attempts += 1
            try:
                return original(*args)
            except sqlite3.OperationalError:
                active.set()
                raise

        try:
            lock.execute("BEGIN IMMEDIATE")
            with mock.patch.object(module.upstream, "persist_event", watched):
                await self.event_ws.send_json(self.message_fixture(2, 101))
                await asyncio.wait_for(active.wait(), timeout=2)
                self.assertIsNone(db.execute("SELECT id FROM messages WHERE sequence=101").fetchone())
                lock.rollback()
                await self.wait_for(lambda: db.execute("SELECT id FROM messages WHERE sequence=101").fetchone())
                self.assertGreaterEqual(attempts, 2)
        finally:
            lock.close()
            db.execute(f"PRAGMA busy_timeout={initial_wait}")
        await self.event_ws.send_json(self.message_fixture(3, 102))
        await self.wait_for(lambda: db.execute("SELECT id FROM messages WHERE sequence=102").fetchone())
        self.assertFalse(app["worker"].done())
        self.assertTrue(app["connected"])

    async def test_failed_event_leaves_account_unchanged_and_worker_alive(self):
        app = self.client.server.app
        db = app["db"]
        module.remember_account(app, "100")
        db.execute("""CREATE TEMP TRIGGER broken_message BEFORE INSERT ON messages
            WHEN NEW.account='101' BEGIN SELECT RAISE(ABORT, 'fixture failure'); END""")
        await self.wait_for(lambda: hasattr(self, "event_ws") and app["connected"])
        await self.event_ws.send_json(self.message_fixture(account=101))
        await self.wait_for(lambda: any("写入失败" in item["message"] for item in app["logs"]))
        self.assertEqual(app["account"], "100")
        self.assertEqual(db.execute("SELECT value FROM metadata WHERE key='account'").fetchone(), ("100",))
        self.assertEqual(db.execute("SELECT COUNT(*) FROM messages").fetchone(), (0,))
        self.assertFalse(db.in_transaction)
        await self.event_ws.send_json(self.message_fixture(account=102))
        await self.wait_for(lambda: app["account"] == "102")
        self.assertTrue(any("写入已恢复" in item["message"] for item in app["logs"]))
        self.assertFalse(app["worker"].done())

    async def test_legacy_rows_survive_event_scope_schema_upgrade(self):
        app = self.client.server.app
        app["db"].close()
        with sqlite3.connect(module.DATA / "messages.sqlite3") as old:
            old.execute("DROP INDEX messages_scoped_source")
            old.execute("ALTER TABLE messages DROP COLUMN source_scope")
            old.execute("""INSERT INTO messages
                (event_key,account,kind,peer,sender,display_name,timestamp,segments,
                 direction,source_message_id) VALUES(?,?,?,?,?,?,?,?,?,?)""",
                ("100:private:200:seq:100", "100", "private", "200", "200", "Fixture", 123, "[]", "in", "1"))
        app["db"] = db = module.database()
        self.assertFalse(module.save_event(db, self.message_fixture(), "new"))
        self.assertTrue(module.save_event(db, self.message_fixture(sequence=101), "new"))
        self.assertEqual(db.execute("SELECT sequence,source_scope FROM messages ORDER BY id").fetchall(),
                         [(100, None), (101, "new")])

    async def test_reused_reply_id_refuses_ambiguous_target(self):
        headers = {"X-CSRF-Token": await self.authenticate()}
        db = self.client.server.app["db"]
        self.assertTrue(module.save_event(db, self.message_fixture(42, 654, group=300), "earlier"))
        self.assertTrue(module.save_event(db, self.message_fixture(42, 655, group=300), "later"))
        response = await self.client.post("/api/conversations/group/300", headers=headers,
                                          json={"reply_to": "42", "text": "test"})
        self.assertEqual(response.status, 409)
        self.assertFalse(hasattr(self, "sent_group"))

    async def test_sent_message_is_not_reported_unsent_after_storage_failure(self):
        headers = {"X-CSRF-Token": await self.authenticate()}
        db = self.client.server.app["db"]
        db.execute("""CREATE TEMP TRIGGER broken_message BEFORE INSERT ON messages
            BEGIN SELECT RAISE(ABORT, 'fixture failure'); END""")
        response = await self.client.post("/api/conversations/private/200", headers=headers, json={"text": "test"})
        self.assertEqual(response.status, 200)
        self.assertEqual(await response.json(), {"ok": True, "saved": False})
        self.assertTrue(hasattr(self, "sent_private"))
        self.assertFalse(db.in_transaction)
        self.assertEqual(db.execute("SELECT COUNT(*) FROM messages").fetchone(), (0,))

    async def test_websocket_event_is_saved_and_survives_reopen(self):
        await self.authenticate()
        app = self.client.server.app
        for _ in range(30):
            row = app["db"].execute("SELECT segments FROM messages WHERE peer='201'").fetchone()
            if row:
                break
            await asyncio.sleep(.05)
        self.assertIsNotNone(row)
        self.assertEqual(json.loads(row[0])[0]["data"]["text"], "from websocket")
        app["db"].close()
        app["db"] = module.database()
        self.assertIsNotNone(app["db"].execute("SELECT id FROM messages WHERE peer='201'").fetchone())

    async def test_history_sync_is_persistent_and_deduplicated(self):
        csrf = await self.authenticate()
        headers = {"X-CSRF-Token": csrf}
        first = await self.client.post("/api/conversations/private/200/history", headers=headers)
        self.assertEqual((await first.json())["added"], 1)
        second = await self.client.post("/api/conversations/private/200/history", headers=headers)
        self.assertEqual((await second.json())["added"], 0)
        items = (await (await self.client.get("/api/conversations/private/200")).json())["items"]
        self.assertEqual(items[0]["message"][0]["data"]["text"], "older")

    async def test_group_history_requires_and_uses_a_real_sequence(self):
        csrf = await self.authenticate()
        headers = {"X-CSRF-Token": csrf}
        missing = await self.client.post("/api/conversations/group/300/history", headers=headers)
        self.assertEqual(missing.status, 409)
        module.save_event(self.client.server.app["db"], {"self_id": 100, "user_id": 200,
            "group_id": 300, "message_type": "group", "message_id": 42, "time": 123,
            "message": [{"type": "text", "data": {"text": "recent"}}]})
        response = await self.client.post("/api/conversations/group/300/history", headers=headers)
        self.assertEqual(response.status, 200)
        self.assertEqual(self.group_history_request["message_seq"], 987)

    async def test_group_history_prefers_durable_sequence_and_rejects_other_group(self):
        headers = {"X-CSRF-Token": await self.authenticate()}
        db = self.client.server.app["db"]
        previous = {**self.message_fixture(42, 654, group=300), "time": 120}
        self.assertTrue(module.save_event(db, previous, "old"))
        self.assertTrue(module.save_event(db, self.message_fixture(2, None, group=300), "new"))
        response = await self.client.post("/api/conversations/group/300/history", headers=headers)
        self.assertEqual(response.status, 200)
        self.assertEqual(self.group_history_request["message_seq"], 654)
        self.assertFalse(hasattr(self, "get_msg_request"))
        self.assertTrue(module.save_event(db, self.message_fixture(42, None, group=301), "new"))
        response = await self.client.post("/api/conversations/group/301/history", headers=headers)
        self.assertEqual(response.status, 409)
        self.assertEqual(self.get_msg_request, {"message_id": 42})

    async def test_history_ignores_cached_id_collision_with_different_sequence(self):
        headers = {"X-CSRF-Token": await self.authenticate()}
        db = self.client.server.app["db"]
        self.assertTrue(module.save_event(db, self.message_fixture(1, 999)))
        response = await self.client.post("/api/conversations/private/200/history", headers=headers)
        self.assertEqual((await response.json())["added"], 1)
        self.assertEqual(db.execute("SELECT sequence FROM messages ORDER BY id").fetchall(), [(999,), (7,)])

    async def test_live_and_history_messages_deduplicate_by_sequence(self):
        csrf = await self.authenticate()
        app = self.client.server.app
        module.remember_account(app, "100")
        self.assertTrue(module.save_event(app["db"], {"self_id": 100, "user_id": 200,
            "message_type": "private", "message_id": 99, "real_id": 7, "time": 20,
            "message": [{"type": "text", "data": {"text": "older"}}]}))
        response = await self.client.post("/api/conversations/private/200/history",
                                          headers={"X-CSRF-Token": csrf})
        self.assertEqual((await response.json())["added"], 0)
        result = await (await self.client.get("/api/conversations/private/200")).json()
        self.assertEqual(len(result["items"]), 1)

    async def test_image_send_is_bounded_and_authenticated_for_retrieval(self):
        csrf = await self.authenticate()
        headers = {"X-CSRF-Token": csrf}
        invalid = await self.client.post("/api/conversations/private/200", headers=headers,
                                         json={"text": "", "image": base64.b64encode(b"not an image").decode()})
        self.assertEqual(invalid.status, 400)
        png = b"\x89PNG\r\n\x1a\nfixture"
        response = await self.client.post("/api/conversations/private/200", headers=headers,
                                          json={"text": "", "image": base64.b64encode(png).decode()})
        self.assertEqual(response.status, 200)
        items = (await (await self.client.get("/api/conversations/private/200")).json())["items"]
        self.assertEqual(items[0]["message"][0]["data"], {})
        db = self.client.server.app["db"]
        stored = db.execute("SELECT segments FROM messages WHERE id=?", (items[0]["id"],)).fetchone()[0]
        self.assertEqual(json.loads(stored), [{"type": "image", "data": {}}])
        self.assertEqual(db.execute("SELECT data FROM message_media WHERE message_id=?",
                                    (items[0]["id"],)).fetchall(), [(png,)])
        image = await self.client.get(f"/api/messages/{items[0]['id']}/images/0")
        self.assertEqual(image.status, 200)
        self.assertEqual(await image.read(), png)
        self.client.server.app["db"].execute("UPDATE messages SET segments=? WHERE id=?",
            (json.dumps([{"type": "image", "data": {}}]), items[0]["id"]))
        self.client.server.app["db"].commit()
        cached = await self.client.get(f"/api/messages/{items[0]['id']}/images/0")
        self.assertEqual(await cached.read(), png)

    async def test_qzone_albums_and_publishing(self):
        csrf = await self.authenticate()
        albums = await self.client.get("/api/qzone/albums")
        self.assertEqual((await albums.json())["data"]["albumList"], [])
        self.assertEqual((await self.client.post("/api/qzone/publish", json={"text": "fixture"})).status, 403)
        published = await self.client.post("/api/qzone/publish", headers={"X-CSRF-Token": csrf},
                                           json={"text": "fixture"})
        self.assertEqual((await published.json())["data"]["tid"], "fixture")
        png = base64.b64encode(b"\x89PNG\r\n\x1a\nfixture").decode()
        published_image = await self.client.post("/api/qzone/publish", headers={"X-CSRF-Token": csrf},
                                                 json={"text": "", "images": [png], "visibility": "private"})
        self.assertEqual(published_image.status, 200)
        self.assertEqual(self.zone_request["images"], ["base64://" + png])
        self.assertEqual(self.zone_request["visibility"], "private")
        photos = await (await self.client.get("/api/qzone/albums/album1/photos")).json()
        self.assertEqual(photos["photos"][0]["id"], "photo1")
        self.assertTrue(photos["photos"][0]["thumbnail"])
        self.assertNotIn("fixture", json.dumps(photos))

    async def zone_feeds(self, request):
        self.zone_feed_request = await request.json()
        if getattr(self, "zone_failure", None):
            return web.json_response({"status": "failed", "retcode": 10003, "message": self.zone_failure})
        body = {"code": 0, "msglist": [
            {"tid": "88", "uin": 100, "name": "Bot", "content": "hello<br>world", "createTime": "1700000000",
             "source_name": "QQ空间",
             "pic": [{"url2": "https://evil.example/a.jpg", "url3": "http://img.photo.store.qq.com/p?token=secret-token"}],
             "commentlist": [{"tid": "9", "uin": 200, "name": "Friend", "content": "hi", "createTime": "1700000001"}]},
            {"tid": "bad id", "content": "skip"},
        ]}
        return web.json_response({"status": "ok", "data": {"body": json.dumps(body)}})

    async def test_qzone_feed_hides_image_urls(self):
        await self.authenticate()
        response = await self.client.get("/api/qzone/feeds")
        self.assertEqual(response.status, 200)
        payload = await response.json()
        rendered = json.dumps(payload)
        self.assertEqual(payload["items"][0]["content"], "hello\nworld")
        self.assertEqual(payload["items"][0]["comments"][0]["name"], "Friend")
        self.assertTrue(payload["items"][0]["images"])
        self.assertEqual(len(payload["items"]), 1)
        self.assertEqual(payload["next_pos"], 2)
        self.assertFalse(payload["has_more"])
        self.assertNotIn("secret-token", rendered)
        self.assertNotIn("evil.example", rendered)
        self.assertEqual(self.zone_feed_request["pos"], 0)
        self.assertEqual((await self.client.get("/api/qzone/feeds?pos=9999")).status, 400)

    async def test_qzone_feed_error_is_specific_without_exposing_arbitrary_details(self):
        await self.authenticate()
        self.zone_failure = "QZone rejected the request (code -10000)"
        response = await self.client.get("/api/qzone/feeds")
        self.assertEqual(response.status, 502)
        self.assertIn("-10000", await response.text())
        self.zone_failure = "sensitive credential fixture"
        response = await self.client.get("/api/qzone/feeds")
        self.assertEqual(await response.text(), "OneBot 请求失败")

    async def test_management_proxy_requires_session_and_csrf(self):
        self.assertEqual((await self.client.get("/api/management/config")).status, 401)
        csrf = await self.authenticate()
        config = await self.client.get("/api/management/config")
        self.assertEqual((await config.json())["revision"], "v1")
        self.assertEqual((await self.client.post("/api/management/validate", json={})).status, 403)
        validated = await self.client.post("/api/management/validate", headers={"X-CSRF-Token": csrf},
                                           json={"revision": "v1", "endpoints": []})
        self.assertTrue((await validated.json())["valid"])

    async def test_sign_install_requires_session_and_csrf(self):
        self.assertEqual((await self.client.get("/api/qsign/install")).status, 401)
        csrf = await self.authenticate()
        status = await self.client.get("/api/qsign/install")
        self.assertEqual(status.status, 200)
        self.assertIn("supported", await status.json())
        self.assertEqual((await self.client.post("/api/qsign/install", json={})).status, 403)
        installer = self.client.server.app["qsign_installer"]
        with mock.patch.object(installer, "begin", new_callable=mock.AsyncMock) as begin:
            started = await self.client.post("/api/qsign/install", headers={"X-CSRF-Token": csrf}, json={})
            self.assertEqual(started.status, 202)
            begin.assert_awaited_once()

    async def test_login_sign_health_uses_effective_qqnt_url(self):
        app = self.client.server.app
        self.assertEqual(await module.qqnt_sign_health(app), "healthy")
        self.sign_health_code = 503
        self.assertEqual(await module.qqnt_sign_health(app), "unhealthy")
        self.sign_health_code = 404
        self.assertEqual(await module.qqnt_sign_health(app), "unknown")
        self.sign_url_hidden = True
        self.assertEqual(await module.qqnt_sign_health(app), "unknown")
        self.sign_url_hidden = False
        self.sign_url = "http://127.0.0.1:1/sign"
        self.assertEqual(await module.qqnt_sign_health(app), "unavailable")

    async def test_remote_qqnt_loopback_signer_is_not_misidentified(self):
        app = self.client.server.app
        cfg = module.SimpleNamespace(**{**vars(app["cfg"]), "management_url": "http://qqnt:6098"})
        with mock.patch.dict(app, {"cfg": cfg}), \
             mock.patch.object(module.upstream, "management_action", new_callable=mock.AsyncMock,
                               return_value={"sign_url": "http://127.0.0.1:18080/sign"}):
            self.assertEqual(await module.qqnt_sign_health(app), "unknown")

    async def test_login_start_rechecks_signer_before_requesting_qr(self):
        csrf = await self.authenticate()
        headers = {"X-CSRF-Token": csrf}
        self.sign_url = "http://127.0.0.1:1/sign"
        denied = await self.client.post("/api/management/login/start", headers=headers, json={})
        self.assertEqual(denied.status, 503)
        self.sign_url = module.ONEBOT + "/sign"
        allowed = await self.client.post("/api/management/login/start", headers=headers, json={})
        self.assertEqual(allowed.status, 200)

    async def test_suki_setting_proxy_requires_session_and_csrf(self):
        self.assertEqual((await self.client.get("/api/management/suki")).status, 401)
        csrf = await self.authenticate()
        current = await self.client.get("/api/management/suki")
        self.assertTrue((await current.json())["active"])
        payload = {"revision": "v1", "enabled": False}
        self.assertEqual((await self.client.post("/api/management/suki/save", json=payload)).status, 403)
        saved = await self.client.post("/api/management/suki/save", headers={"X-CSRF-Token": csrf}, json=payload)
        self.assertFalse((await saved.json())["active"])
        self.assertEqual(self.suki_request, payload)

    async def test_qsign_management_proxy_requires_csrf(self):
        csrf = await self.authenticate()
        config = await self.client.get("/api/qsign/config")
        self.assertEqual((await config.json())["settings"]["max_workers"], 16)
        self.assertEqual((await self.client.post("/api/qsign/save", json={})).status, 403)
        saved = await self.client.post("/api/qsign/save", headers={"X-CSRF-Token": csrf}, json={})
        self.assertTrue((await saved.json())["restart_required"])

    async def test_persistent_history_paginates_without_duplicates(self):
        await self.authenticate()
        app = self.client.server.app
        module.remember_account(app, "100")
        for i in range(105):
            module.save_event(app["db"], {"self_id": 100, "user_id": 200, "message_type": "private",
                "message_id": i + 1, "time": 123, "message": [{"type": "text", "data": {"text": str(i)}}]})
        first = await (await self.client.get("/api/conversations/private/200")).json()
        self.assertEqual(len(first["items"]), 100)
        cursor = first["next_cursor"]
        second = await (await self.client.get(
            f"/api/conversations/private/200?before_time={cursor['time']}&before_id={cursor['id']}")).json()
        self.assertEqual(len(second["items"]), 5)
        self.assertIsNone(second["next_cursor"])
        self.assertFalse({m["id"] for m in first["items"]} & {m["id"] for m in second["items"]})

    async def test_reply_mentions_and_faces_round_trip(self):
        csrf = await self.authenticate()
        headers = {"X-CSRF-Token": csrf}
        app = self.client.server.app
        module.remember_account(app, "100")
        module.save_event(app["db"], {"self_id": 100, "user_id": 200, "group_id": 300,
            "message_type": "group", "message_id": 42, "real_id": 7, "time": 123,
            "sender": {"nickname": "群友"},
            "message": [{"type": "text", "data": {"text": "原话"}}]})
        module.save_event(app["db"], {"self_id": 100, "user_id": 201, "group_id": 300,
            "message_type": "group", "message_id": 43, "real_id": 8, "time": 124,
            "sender": {"nickname": "另一位"},
            "message": [
                {"type": "reply", "data": {"id": "7"}},
                {"type": "at", "data": {"qq": "200"}},
                {"type": "face", "data": {"id": "14"}},
                {"type": "mface", "data": {"summary": "[汪汪]", "emoji_id": "secret", "key": "secret"}},
                {"type": "text", "data": {"text": "在吗"}},
            ]})
        stored = app["db"].execute("SELECT sequence FROM messages WHERE source_message_id='42'").fetchone()
        self.assertEqual(stored[0], 7)
        items = (await (await self.client.get("/api/conversations/group/300")).json())["items"]
        quoted = items[1]["message"]
        self.assertEqual(quoted[0]["data"]["quote"]["name"], "群友")
        self.assertEqual(quoted[0]["data"]["quote"]["text"], "原话")
        self.assertEqual(quoted[1]["data"]["name"], "群友")
        self.assertEqual(quoted[2]["data"]["id"], "14")
        self.assertEqual(quoted[3], {"type": "mface", "data": {"summary": "[汪汪]"}})
        self.assertNotIn("secret", json.dumps(quoted))
        self.assertTrue(items[1]["source_id"])
        rejected = await self.client.post("/api/conversations/private/200", headers=headers,
                                          json={"parts": [{"type": "at", "qq": "200", "name": "群友"}]})
        self.assertEqual(rejected.status, 400)
        self.assertFalse(hasattr(self, "sent_private"))
        unknown = await self.client.post("/api/conversations/group/300", headers=headers,
                                         json={"parts": [{"type": "face", "id": 99999}]})
        self.assertEqual(unknown.status, 400)
        self.assertFalse(hasattr(self, "sent_group"))
        foreign = await self.client.post("/api/conversations/group/301", headers=headers,
                                         json={"reply_to": "42", "text": "不对"})
        self.assertEqual(foreign.status, 400)
        sent = await self.client.post("/api/conversations/group/300", headers=headers, json={
            "reply_to": "42",
            "parts": [
                {"type": "at", "qq": "all"},
                {"type": "at", "qq": "200", "name": "群友\n"},
                {"type": "face", "id": 14},
                {"type": "text", "text": "你好"},
            ],
        })
        self.assertEqual(sent.status, 200)
        self.assertEqual(self.sent_group["message"], [
            {"type": "reply", "data": {"id": "42", "qq": "200", "time": 123, "text": "原话"}},
            {"type": "at", "data": {"qq": "all"}},
            {"type": "at", "data": {"qq": "200", "name": "@群友"}},
            {"type": "face", "data": {"id": "14"}},
            {"type": "text", "data": {"text": "你好"}},
        ])
        members = await (await self.client.get("/api/conversations/group/300/members")).json()
        self.assertEqual(members["members"], [
            {"user_id": "200", "name": "群名片"},
            {"user_id": "201", "name": "OnlyNick"},
        ])
        self.assertNotIn("secret-title", json.dumps(members))


    async def test_settings_expose_presence_without_secrets(self):
        self.assertEqual((await self.client.get("/api/settings")).status, 401)
        await self.authenticate()
        body = await (await self.client.get("/api/settings")).json()
        self.assertEqual(body["onebot_token_set"], bool(module.ONEBOT_TOKEN))
        self.assertTrue(body["management_configured"])
        self.assertTrue(body["qsign_management_configured"])
        self.assertIsInstance(body["secure_cookie"], bool)
        encoded = json.dumps(body)
        self.assertNotIn("fixture", encoded)
        self.assertNotIn("http", encoded)
        self.assertNotIn(module.MANAGEMENT_TOKEN, encoded)
        self.assertNotIn(module.QSIGN_MANAGEMENT_TOKEN, encoded)

    async def test_avatar_proxy_is_limited_to_known_peers(self):
        self.assertEqual((await self.client.get("/api/avatars/user/10001")).status, 401)
        await self.authenticate()
        self.assertEqual((await self.client.get("/api/avatars/user/nope")).status, 400)
        self.assertEqual((await self.client.get("/api/avatars/user/10001")).status, 404)
        original = module.fetch_avatar_bytes
        png = b"\x89PNG\r\n\x1a\nfixture"

        async def fake(_app, kind, peer):
            self.avatar_request = (kind, peer)
            return "image/png", png

        module.fetch_avatar_bytes = fake
        try:
            app = self.client.server.app
            module.remember_account(app, "10001")
            own = await self.client.get("/api/avatars/user/10001")
            self.assertEqual(own.status, 200)
            self.assertEqual(own.content_type, "image/png")
            self.assertEqual(await own.read(), png)
            app["db"].execute("INSERT INTO contacts(account,kind,peer,name) VALUES('10001','group','800000','Group')")
            app["db"].commit()
            group = await self.client.get("/api/avatars/group/800000")
            self.assertEqual(group.status, 200)
            self.assertEqual(self.avatar_request, ("group", "800000"))
            self.assertEqual((await self.client.get("/api/avatars/user/800000")).status, 404)
        finally:
            module.fetch_avatar_bytes = original

    async def test_avatar_redirects_stay_on_qlogo(self):
        png = b"\x89PNG\r\n\x1a\nsafe"

        class Body:
            def __init__(self, data):
                self.data = data

            def iter_chunked(self, _size):
                data = self.data

                async def chunks():
                    yield data

                return chunks()

        class Response:
            def __init__(self, status, body=b"", location="", length=None):
                self.status = status
                self.headers = {"Location": location}
                self.content_length = len(body) if length is None else length
                self.content = Body(body)

            async def __aenter__(self):
                return self

            async def __aexit__(self, *_args):
                return False

        class Http:
            def __init__(self, handler):
                self.handler = handler
                self.urls = []

            def get(self, url, allow_redirects=False):
                self.urls.append(url)
                self.assert_redirects = allow_redirects
                return self.handler(url)

        def allowed(url):
            if "q1.qlogo.cn" in url:
                return Response(302, location="https://thirdqq.qlogo.cn/g?b=qq&nk=10001&s=100")
            if url.startswith("https://thirdqq.qlogo.cn/"):
                return Response(200, png)
            raise AssertionError(url)

        app = {"http": Http(allowed), "avatars": {}}
        content_type, raw = await module.fetch_avatar_bytes(app, "user", "10001")
        self.assertEqual(content_type, "image/png")
        self.assertEqual(raw, png)
        self.assertFalse(app["http"].assert_redirects)
        self.assertEqual(len(app["http"].urls), 2)
        await module.fetch_avatar_bytes(app, "user", "10001")
        self.assertEqual(len(app["http"].urls), 2)

        def blocked(_url):
            return Response(302, location="http://127.0.0.1/avatar")

        blocked_http = Http(blocked)
        with self.assertRaises(web.HTTPBadGateway):
            await module.fetch_avatar_bytes({"http": blocked_http, "avatars": {}}, "group", "800000")
        self.assertEqual(blocked_http.urls, ["https://p.qlogo.cn/gh/800000/800000/100"])

        def credentialed(_url):
            return Response(302, location="https://user:secret@q1.qlogo.cn/g")

        with self.assertRaises(web.HTTPBadGateway):
            await module.fetch_avatar_bytes({"http": Http(credentialed), "avatars": {}}, "user", "10001")

    async def test_avatar_failure_is_negatively_cached(self):
        class Response:
            status = 502
            headers = {}
            content_length = 0

            async def __aenter__(self):
                return self

            async def __aexit__(self, *_args):
                return False

        class Http:
            def __init__(self):
                self.calls = 0

            def get(self, _url, allow_redirects=False):
                self.calls += 1
                self.allow_redirects = allow_redirects
                return Response()

        app = {"http": Http(), "avatars": {}}
        with self.assertRaises(web.HTTPBadGateway):
            await module.fetch_avatar_bytes(app, "user", "10002")
        with self.assertRaises(web.HTTPBadGateway):
            await module.fetch_avatar_bytes(app, "user", "10002")
        self.assertEqual(app["http"].calls, 1)

    async def test_media_request_passes_timeout_and_proxy_for_client_session(self):
        captured = {}

        class FakeSession(module.ClientSession):
            def __init__(self):
                pass

            def get(self, url, **kwargs):
                captured["url"] = url
                captured["kwargs"] = kwargs
                return None

        original = module.media.MEDIA_PROXY
        try:
            module.media.MEDIA_PROXY = "http://flclash:7890"
            module.media_request({"http": FakeSession()}, "https://q1.qlogo.cn/g?b=qq&nk=10001&s=100")
        finally:
            module.media.MEDIA_PROXY = original
        self.assertEqual(captured["kwargs"]["allow_redirects"], False)
        self.assertEqual(captured["kwargs"]["timeout"], module.MEDIA_TIMEOUT)
        self.assertEqual(captured["kwargs"]["proxy"], "http://flclash:7890")

    async def test_fetch_image_allows_qpic_flash_hosts_and_rejects_others(self):
        png = b"\x89PNG\r\n\x1a\n" + b"\x00" * 16

        class Content:
            async def iter_chunked(self, _size):
                yield png

        class Response:
            status = 200
            content_length = len(png)
            content = Content()

            async def __aenter__(self):
                return self

            async def __aexit__(self, *_args):
                return False

        class Http:
            def __init__(self):
                self.urls = []

            def get(self, url, allow_redirects=False):
                self.urls.append((url, allow_redirects))
                return Response()

        http = Http()
        app = {"http": http}
        for url in (
            "https://multimedia.nt.qq.com.cn/download?appid=1407&fileid=x&rkey=y",
            "https://gchat.qpic.cn/gchatpic_new/0/0-0-ABCD/0?term=2",
            "https://c2cpicdw.qpic.cn/offpic_new/0/0-0-ABCD/0?term=2",
        ):
            raw = await module.media.fetch_image(app, url)
            self.assertEqual(raw, png)
        self.assertEqual(len(http.urls), 3)
        self.assertTrue(all(not redir for _u, redir in http.urls))

        for bad in (
            "https://example.com/flash.png",
            "http://gchat.qpic.cn/gchatpic_new/0/0-0-ABCD/0?term=2",
            "https://gchat.qpic.cn:8443/gchatpic_new/0/0-0-ABCD/0?term=2",
        ):
            with self.assertRaises(web.HTTPNotFound):
                await module.media.fetch_image(app, bad)

    def test_flash_image_segment_preview(self):
        import segments
        self.assertEqual(segments.segment_preview({"type": "image", "data": {"is_flash": True}}), "[闪照]")
        self.assertEqual(segments.segment_preview({"type": "image", "data": {"sub_type": "flash"}}), "[闪照]")
        self.assertEqual(segments.segment_preview({"type": "image", "data": {"type": "flash"}}), "[闪照]")
        self.assertEqual(segments.segment_preview({"type": "image", "data": {}}), "[图片]")

    async def test_cache_message_images_auto_saves_flash_to_disk(self):
        png = b"\x89PNG\r\n\x1a\n" + b"\x00" * 16

        class Content:
            async def iter_chunked(self, _size):
                yield png

        class Response:
            status = 200
            content_length = len(png)
            content = Content()

            async def __aenter__(self):
                return self

            async def __aexit__(self, *_args):
                return False

        class Http:
            def get(self, _url, allow_redirects=False):
                return Response()

        db = sqlite3.connect(":memory:")
        db.execute("CREATE TABLE messages(id INTEGER PRIMARY KEY, segments TEXT)")
        db.execute("CREATE TABLE message_media(message_id INTEGER, segment_index INTEGER, content_type TEXT, data BLOB)")
        db.execute(
            "INSERT INTO messages(id, segments) VALUES(?, ?)",
            (1, json.dumps([
                {"type": "image", "data": {"type": "flash", "url": "https://gchat.qpic.cn/gchatpic_new/0/0-0-ABCD/0?term=2"}},
                {"type": "image", "data": {"url": "https://gchat.qpic.cn/gchatpic_new/0/0-0-EFGH/0?term=2"}},
            ])),
        )
        with tempfile.TemporaryDirectory() as tmpdir:
            cfg = type("Cfg", (), {"data_dir": Path(tmpdir)})()
            app = {"db": db, "http": Http(), "cfg": cfg}
            await module.media.cache_message_images(app, 1)
            flash_path = Path(tmpdir) / "flash_images" / "msg_1_0.png"
            normal_path = Path(tmpdir) / "flash_images" / "msg_1_1.png"
            self.assertTrue(flash_path.exists())
            self.assertEqual(flash_path.read_bytes(), png)
            self.assertFalse(normal_path.exists())
        db.close()


if __name__ == "__main__":
    unittest.main()
