# 语音上行 HTTP 接口的集成测试。

import json
import socket
import tempfile
import unittest
from pathlib import Path

from aicube_daemon.adapters.controllers.ingest_controller import IngestController
from aicube_daemon.adapters.controllers.ingest_server import start_ingest_server
from aicube_daemon.adapters.services.audio_service import AudioService
from aicube_daemon.use_cases.ingest import IngestAudio


def _read_response(sock):
    chunks = []
    expected_body = None
    while True:
        chunk = sock.recv(4096)
        if not chunk:
            return b"".join(chunks)
        chunks.append(chunk)
        response = b"".join(chunks)
        separator = response.find(b"\r\n\r\n")
        if separator >= 0 and expected_body is None:
            headers = response[:separator].split(b"\r\n")
            for header in headers:
                if header.lower().startswith(b"content-length:"):
                    expected_body = int(header.split(b":", 1)[1].strip())
                    break
            expected_body = expected_body or 0
        if separator >= 0 and len(response) - separator - 4 >= expected_body:
            return response


class TestAudioIngestHttp(unittest.TestCase):
    def test_chunked_pcm上传返回回执并落盘(self):
        with tempfile.TemporaryDirectory() as directory:
            controller = IngestController(
                lambda payload: True,
                lambda tool, now, hold: True,
                lambda payload: True,
                IngestAudio(AudioService(Path(directory))),
            )
            server = start_ingest_server(controller, host="127.0.0.1", port=0)
            try:
                pcm = b"\x00\x00\x01\x00" * 160
                request = (
                    b"POST /audio HTTP/1.1\r\n"
                    b"Host: localhost\r\n"
                    b"Transfer-Encoding: chunked\r\n"
                    b"Content-Type: audio/pcm\r\n"
                    b"X-Audio-Sample-Rate: 16000\r\n"
                    b"X-Audio-Channels: 1\r\n"
                    b"X-Audio-Sample-Width: 2\r\n"
                    b"\r\n"
                    + b"a\r\n" + pcm[:10] + b"\r\n"
                    + format(len(pcm) - 10, "x").encode() + b"\r\n"
                    + pcm[10:] + b"\r\n0\r\n\r\n"
                )
                with socket.create_connection(("127.0.0.1", server.server_address[1])) as sock:
                    sock.sendall(request)
                    response = _read_response(sock)

                status, body = response.split(b"\r\n\r\n", 1)
                self.assertIn(b" 201 ", status)
                receipt = json.loads(body.decode())
                self.assertEqual(receipt["bytes"], len(pcm))
                self.assertTrue((Path(directory) / (receipt["id"] + ".wav")).exists())
            finally:
                server.shutdown()
                server.server_close()

    def test_负数chunk大小返回400(self):
        with tempfile.TemporaryDirectory() as directory:
            controller = IngestController(
                lambda payload: True,
                lambda tool, now, hold: True,
                lambda payload: True,
                IngestAudio(AudioService(Path(directory))),
            )
            server = start_ingest_server(controller, host="127.0.0.1", port=0)
            try:
                request = (
                    b"POST /audio HTTP/1.1\r\n"
                    b"Host: localhost\r\n"
                    b"Transfer-Encoding: chunked\r\n"
                    b"Content-Type: audio/pcm\r\n"
                    b"\r\n"
                    b"-1\r\n"
                )
                with socket.create_connection(("127.0.0.1", server.server_address[1])) as sock:
                    sock.sendall(request)
                    response = _read_response(sock)

                status = response.split(b"\r\n\r\n", 1)[0]
                self.assertIn(b" 400 ", status)
            finally:
                server.shutdown()
                server.server_close()


if __name__ == "__main__":
    unittest.main()
