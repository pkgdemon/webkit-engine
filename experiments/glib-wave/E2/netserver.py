#!/usr/bin/env python3
# netserver.py DIR: test HTTP server on 127.0.0.1:8765 and WebSocket echo on :8766 (E2).
import base64, gzip, hashlib, http.server, os, socketserver, struct, sys, threading
root = sys.argv[1]
class H(http.server.SimpleHTTPRequestHandler):
    def __init__(s, *a, **k): super().__init__(*a, directory=root, **k)
    def send(s, code, body, ctype='text/plain', extra=()):
        s.send_response(code)
        for k, v in extra: s.send_header(k, v)
        s.send_header('Content-Type', ctype); s.send_header('Content-Length', str(len(body)))
        s.send_header('Cache-Control', 'no-store'); s.end_headers(); s.wfile.write(body)
    def do_GET(s):
        p = s.path.split('?')[0]
        if p == '/setcookie':
            return s.send(200, b'set', extra=[('Set-Cookie', 'srv=1; Path=/'), ('Set-Cookie', 'hsrv=1; Path=/; HttpOnly'), ('Set-Cookie', 'keep=1; Path=/; Max-Age=86400')])
        if p == '/echocookie':
            return s.send(200, (s.headers.get('Cookie') or '').encode())
        if p == '/echoheaders':
            return s.send(200, str(s.headers).encode())
        if p == '/redirect':
            return s.send(302, b'', extra=[('Location', '/target.txt')])
        if p == '/redirect-page':
            return s.send(301, b'', extra=[('Location', '/landing.html')])
        if p == '/basic':
            want = 'Basic ' + base64.b64encode(b'user:pass').decode()
            if s.headers.get('Authorization') == want:
                return s.send(200, b'<title>DONE basic auth</title>', 'text/html')
            return s.send(401, b'<title>FAIL 401</title>', 'text/html', [('WWW-Authenticate', 'Basic realm="wave"')])
        if p == '/gzip':
            if 'gzip' not in (s.headers.get('Accept-Encoding') or ''):
                return s.send(200, b'no gzip asked')
            return s.send(200, gzip.compress(b'gzip body ok'), extra=[('Content-Encoding', 'gzip')])
        return super().do_GET()
class T(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True
def ws_client(c):
    try:
        req = b''
        while b'\r\n\r\n' not in req: req += c.recv(4096)
        key = [l.split(b':', 1)[1].strip() for l in req.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key')][0]
        acc = base64.b64encode(hashlib.sha1(key + b'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest())
        c.sendall(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ' + acc + b'\r\n\r\n')
        def rd(n):
            b = b''
            while len(b) < n:
                x = c.recv(n - len(b))
                if not x: raise EOFError
                b += x
            return b
        while True:
            h = rd(2); op = h[0] & 15; n = h[1] & 127
            if n == 126: n = struct.unpack('>H', rd(2))[0]
            elif n == 127: n = struct.unpack('>Q', rd(8))[0]
            m = rd(4) if h[1] & 128 else b'\0\0\0\0'
            d = bytes(b ^ m[i % 4] for i, b in enumerate(rd(n)))
            if op == 8: c.sendall(b'\x88\x00'); return
            if op in (1, 2):
                hdr = bytes([0x80 | op]) + (bytes([len(d)]) if len(d) < 126 else b'\x7e' + struct.pack('>H', len(d)))
                c.sendall(hdr + d)
    except Exception: pass
    finally: c.close()
def ws():
    import socket
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('127.0.0.1', 8766)); s.listen(8)
    while True:
        c, _ = s.accept(); threading.Thread(target=ws_client, args=(c,), daemon=True).start()
threading.Thread(target=ws, daemon=True).start()
T(('127.0.0.1', 8765), H).serve_forever()
