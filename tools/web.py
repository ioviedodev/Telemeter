"""Consola de solo lectura en la subred Wi-Fi de Telemeter."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from ipaddress import ip_address, ip_network
from pathlib import Path
import json
import sys
import time

root = Path(__file__).resolve().parent
host = sys.argv[1] if len(sys.argv)>1 else "192.168.100.21"
network = ip_network(host + "/24", strict=False)


def snapshot():
    log = root / "base.log"
    lines = []
    if log.exists():
        with log.open("rb") as f:
            size = f.seek(0, 2)
            f.seek(max(0, size - 65536))
            if size > 65536:
                f.readline()
            lines = f.read().decode("utf8", "replace").split("\n")[:-1]
    for i in range(len(lines)-1, -1, -1):
        if "Telemeter | BASE" in lines[i]:
            lines = lines[i:]
            break
    return json.dumps(dict(now=time.strftime("%Y-%m-%d %H:%M:%S"), lines=lines)).encode()


class Console(BaseHTTPRequestHandler):
    def do_GET(self):
        if ip_address(self.client_address[0]) not in network:
            return self.send_error(403)
        if self.path == "/":
            data, kind = (root/"console.html").read_bytes(), "text/html"
        elif self.path == "/data":
            data, kind = snapshot(), "application/json"
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header("Content-Type", kind+"; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)


if __name__ == "__main__":
    ThreadingHTTPServer((host,8765),Console).serve_forever()
