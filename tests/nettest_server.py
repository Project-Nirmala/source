import socket
import threading
import time


def serve(port, handler):
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("0.0.0.0", port))
    s.listen(16)
    while True:
        c, _ = s.accept()
        threading.Thread(target=handler, args=(c,), daemon=True).start()


def http(c):
    try:
        buf = b""
        while b"\r\n\r\n" not in buf:
            d = c.recv(1024)
            if not d:
                break
            buf += d
        time.sleep(0.3)
        c.sendall(b"HTTP/1.0 200 OK\r\nContent-Length: 11\r\n\r\nHELLO-WORLD")
    finally:
        c.close()


def half_close(c):
    try:
        while c.recv(1024):
            pass
        c.sendall(b"bye")
    finally:
        c.close()


def silent(c):
    time.sleep(4)
    c.close()


for port, handler in ((8081, http), (8082, half_close), (8083, silent)):
    threading.Thread(target=serve, args=(port, handler), daemon=True).start()
threading.Event().wait()
