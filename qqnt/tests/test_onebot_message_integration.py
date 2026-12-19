"""Exercise OneBot against loopback signing and MSF peers in a separate process."""
import http.client
import json
import os
import pathlib
import select
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import unittest

EXE = sys.argv.pop(1)


class OneBotMessageIntegration(unittest.TestCase):
    REGISTER = "trpc.msg.register_proxy.RegisterProxy.SsoInfoSync"
    HEARTBEAT = "trpc.qq_new_tech.status_svc.StatusService.SsoHeartBeat"
    SEND = "MessageSvc.PbSendMsg"
    UNREGISTER = "trpc.qq_new_tech.status_svc.StatusService.UnRegister"
    TEXT = "离线回环 [x]&"
    CQ_TEXT = "离线回环 &#91;x&#93;&amp;"
    SEGMENTS = [{"type": "text", "data": {"text": TEXT}}]

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = pathlib.Path(temp.name)
        # Only synthetic tickets, in a fresh working directory. The signature
        # fixture exposes the SSO sequence without decoding encrypted requests.
        (root / "keystore.json").write_text(json.dumps({
            "Uin": 10001, "Uid": "u_loopback_fixture",
            "WLoginSigs": {"A2": "qg==", "D2": "3Q==", "D2Key": "AAECAwQFBgcICQoLDA0ODw=="},
        }), encoding="utf-8")
        self.sign_listener = self.listener()
        msf_listener = self.listener()
        endpoints = []
        with socket.socket() as array_port, socket.socket() as cq_port:
            for fmt, reservation in (("array", array_port), ("cq", cq_port)):
                reservation.bind(("127.0.0.1", 0))
                endpoints.append({"name": fmt, "type": "http", "host": "127.0.0.1",
                                  "port": reservation.getsockname()[1], "post_format": fmt})
        self.ports = {endpoint["name"]: endpoint["port"] for endpoint in endpoints}
        path = root / "config.json"
        path.write_text(json.dumps({
            "qq": {"msf_host": "127.0.0.1", "msf_port": msf_listener.getsockname()[1],
                   "sign_url": f"http://127.0.0.1:{self.sign_listener.getsockname()[1]}/sign",
                   "auto_login": True, "heartbeat_seconds": 0},
            "onebot": {"endpoints": endpoints},
        }), encoding="utf-8")
        env = {k: v for k, v in os.environ.items() if not k.startswith("DEEPSUKI_")}
        self.proc = subprocess.Popen([str(pathlib.Path(EXE).resolve()), "--config", str(path),
                                      "--defer-login"], cwd=root, env=env,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.addCleanup(self.reap_process)
        self.msf = self.accept(msf_listener)
        self.msf_input = self.msf.makefile("rb")
        self.addCleanup(self.msf_input.close)

        # This fixture does not implement the optional QSign channel API.
        with self.accept(self.sign_listener) as conn:
            self.read_sign_http(conn, "/channel/session")
            conn.sendall(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
        with self.accept(self.sign_listener) as conn:
            seq = self.read_sign_request(conn, self.REGISTER)["seq"]
            self.reply_signature(conn)
        self.read_msf_request()
        # RegisterResponse (field 7), Msg (field 2).
        self.reply_msf(seq, self.REGISTER, b"\x3a\x12\x12\x10register success")
        # Acknowledge the initial heartbeat and decline the unrelated contact preloads.
        startup = {self.HEARTBEAT, "OidbSvcTrpcTcp.0xfd4_1", "OidbSvcTrpcTcp.0xfe5_2"}
        while startup:
            with self.accept(self.sign_listener) as conn:
                request = self.read_sign_request(conn)
                command = request["cmd"]
                self.assertIn(command, startup)
                startup.remove(command)
                if command == self.HEARTBEAT:
                    heartbeat = request["seq"]
                    self.reply_signature(conn)
                else:
                    conn.sendall(b"HTTP/1.1 503 Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
        self.read_msf_request()  # Runtime's post-login media-key refresh.
        self.read_msf_request()  # Initial heartbeat.
        self.reply_msf(heartbeat, self.HEARTBEAT, b"")
        self.assertTrue(self.action("array", "get_status")["data"]["online"])

    def listener(self):
        sock = socket.socket()
        self.addCleanup(sock.close)
        sock.bind(("127.0.0.1", 0))
        sock.listen()
        sock.settimeout(5)
        return sock

    def accept(self, listener):
        try:
            conn, _ = listener.accept()
        except socket.timeout:
            self.fail(f"loopback peer was not contacted (process exit: {self.proc.poll()})")
        self.addCleanup(conn.close)
        conn.settimeout(5)
        return conn

    def reap_process(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait(timeout=5)

    def request_action(self, endpoint, action, params=None):
        conn = http.client.HTTPConnection("127.0.0.1", self.ports[endpoint], timeout=5)
        self.addCleanup(conn.close)
        if params is None:
            conn.request("GET", "/" + action)
        else:
            conn.request("POST", "/" + action, json.dumps(params), {"Content-Type": "application/json"})
        return conn

    def response(self, conn):
        with conn.getresponse() as response:
            self.assertEqual(response.status, 200)
            return json.load(response)

    def action(self, endpoint, action, params=None):
        conn = self.request_action(endpoint, action, params)
        try:
            return self.response(conn)
        finally:
            conn.close()

    def read_sign_http(self, conn, path):
        with conn.makefile("rb") as stream:
            self.assertEqual(stream.readline(1024), f"POST {path} HTTP/1.1\r\n".encode())
            headers = http.client.parse_headers(stream)
            length = int(headers["Content-Length"])
            self.assertTrue(0 < length < 4096)
            return json.loads(stream.read(length))

    def read_sign_request(self, conn, command=None):
        request = self.read_sign_http(conn, "/sign")
        if command is not None:
            self.assertEqual(request["cmd"], command)
        self.assertIs(type(request["seq"]), int)
        return request

    @staticmethod
    def reply_signature(conn):
        body = b'{"sign":"0102","token":"0304","extra":"0506"}'
        conn.sendall(f"HTTP/1.1 200 OK\r\nContent-Length: {len(body)}\r\nConnection: close\r\n\r\n".encode() + body)

    def read_msf_request(self):
        length = int.from_bytes(self.msf_input.read(4), "big")
        self.assertTrue(18 <= length <= 65536, f"invalid MSF request length: {length}")
        frame = self.msf_input.read(length - 4)
        self.assertEqual(len(frame), length - 4)
        self.assertEqual(struct.unpack_from("!IB", frame), (12, 1))  # Protocol12, D2Key.

    def reply_msf(self, seq, command, payload):
        def prefixed(data):
            return struct.pack("!I", len(data) + 4) + data

        # Plain service reply framing for the loopback peer; no crypto or QR fixture.
        empty = prefixed(b"")
        head = struct.pack("!ii", seq, 0) + empty + prefixed(command.encode()) + empty + b"\0" * 4 + empty
        service = struct.pack("!IBB", 12, 0, 0) + prefixed(b"10001")
        self.msf.sendall(prefixed(service + prefixed(head) + prefixed(payload)))

    def test_sent_group_message_round_trips_across_endpoint_formats(self):
        conn = self.request_action("array", "send_group_msg", {"group_id": 666001, "message": self.CQ_TEXT})
        with self.accept(self.sign_listener) as signer:
            request = self.read_sign_request(signer, self.SEND)
            payload = bytes.fromhex(request["src"])
            # RoutingHead.group.group_code = 666001; text is UTF-8, not CQ-escaped.
            self.assertTrue(payload.startswith(b"\x0a\x06\x12\x04\x08\x91\xd3\x28"))
            self.assertIn(self.TEXT.encode(), payload)
            self.reply_signature(signer)
        self.read_msf_request()
        self.assertFalse(select.select([conn.sock], [], [], 0)[0], "send answered before MSF acknowledgement")
        # PbSendMsgResp: result=0, timestamp=123, sequence=456.
        self.reply_msf(request["seq"], self.SEND, b"\x08\x00\x18\x7b\x58\xc8\x03")
        sent = self.response(conn)
        self.assertEqual((sent["status"], sent["retcode"]), ("ok", 0), sent)
        message_id = sent["data"]["message_id"]
        self.assertIs(type(message_id), int)
        self.assertNotEqual(message_id, 0)
        for endpoint, expected in (("array", self.SEGMENTS), ("cq", self.CQ_TEXT)):
            with self.subTest(endpoint=endpoint):
                result = self.action(endpoint, "get_msg", {"message_id": message_id})
                self.assertEqual((result["status"], result["retcode"]), ("ok", 0), result)
                data = result["data"]
                self.assertEqual(data["message_id"], message_id)
                self.assertEqual((data["message_type"], data["group_id"]), ("group", 666001))
                self.assertEqual((data["time"], data["real_id"], data["sender"]["user_id"]), (123, 456, 10001))
                self.assertEqual(data["message"], expected)
                self.assertEqual(data["raw_message"], self.CQ_TEXT)

    @unittest.skipUnless(os.name == "posix", "POSIX process signals")
    def test_sigterm_exits_online_with_group_send_waiting_for_signature(self):
        conn = self.request_action("array", "send_group_msg", {"group_id": 666001, "message": self.SEGMENTS})
        with self.accept(self.sign_listener) as held_signer:
            pending = self.read_sign_request(held_signer, self.SEND)
            self.assertFalse(select.select([conn.sock], [], [], 0)[0], "send answered before signing")
            self.proc.send_signal(signal.SIGTERM)
            # Observe the real online shutdown path while the send remains pending.
            with self.accept(self.sign_listener) as signer:
                unregister = self.read_sign_request(signer, self.UNREGISTER)
                self.assertNotEqual(unregister["seq"], pending["seq"])
                self.reply_signature(signer)
            self.read_msf_request()
            self.reply_msf(unregister["seq"], self.UNREGISTER, b"\x12\x03bye")
            self.assertEqual(self.proc.wait(timeout=4), 0)
            self.assertEqual(held_signer.recv(1), b"")
            with self.assertRaises(http.client.RemoteDisconnected):
                conn.getresponse()


if __name__ == "__main__":
    unittest.main()
