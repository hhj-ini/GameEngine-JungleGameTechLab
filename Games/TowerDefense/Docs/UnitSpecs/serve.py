"""유닛 스펙표용 아주 작은 저장 서버입니다. 이 폴더의 파일을 보여 주고, 저장 요청이 오면 파일 3개만 덮어씁니다.

실행: python serve.py [포트]   (기본 8765)  /  브라우저: http://127.0.0.1:8765
내 컴퓨터(127.0.0.1)에서만 열리고, 아래 3개 파일 이름만 쓸 수 있습니다.
"""
import http.server
import json
import os
import sys
import tempfile

ROOT = os.path.dirname(os.path.abspath(__file__))
ALLOWED = ("unit_specs.json", "unit_specs.js", "UNIT_SPECS.md")


class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=ROOT, **kwargs)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def _json(self, code, body):
        raw = json.dumps(body, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def do_GET(self):
        if self.path.split("?")[0] == "/api/ping":
            return self._json(200, {"ok": True})
        if self.path.split("?")[0] == "/":
            self.path = "/index.html"
        return super().do_GET()

    def do_POST(self):
        if self.path.split("?")[0] != "/api/save":
            return self._json(404, {"error": "not found"})
        try:
            length = int(self.headers.get("Content-Length", "0"))
            files = json.loads(self.rfile.read(length).decode("utf-8")).get("files", {})
            if not isinstance(files, dict) or not files or any(name not in ALLOWED or not isinstance(text, str) for name, text in files.items()):
                return self._json(400, {"error": "허용되지 않은 파일 이름입니다."})
            json.loads(files["unit_specs.json"]) if "unit_specs.json" in files else None  # 깨진 JSON은 저장하지 않습니다.
            for name, text in files.items():
                fd, tmp = tempfile.mkstemp(dir=ROOT, suffix=".tmp")
                with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as handle:
                    handle.write(text)
                os.replace(tmp, os.path.join(ROOT, name))  # 쓰다 끊겨도 반쯤 쓴 파일이 남지 않게 통째로 바꿉니다.
            return self._json(200, {"saved": list(files)})
        except Exception as error:  # noqa: BLE001
            return self._json(500, {"error": str(error)})

    def log_message(self, fmt, *args):
        sys.stderr.write("[unit-specs] " + fmt % args + "\n")


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
    server = http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler)
    print("유닛 스펙표: http://127.0.0.1:%d  (끄려면 Ctrl+C)" % port)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
