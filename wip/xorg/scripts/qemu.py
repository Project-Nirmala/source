import socket, subprocess, time, os, sys, re, json
class Nir:
    def __init__(s, iso, disk=None, mem="512M", extra=None, port=4555, qmp="/tmp/qmp.sock"):
        s.port=port; s.qmp=qmp
        if os.path.exists(qmp): os.unlink(qmp)
        cmd=["qemu-system-x86_64","-M","q35","-m",mem,"-cdrom",iso,"-display","none","-vga","std",
             "-serial",f"tcp:127.0.0.1:{port},server,nowait","-qmp",f"unix:{qmp},server,nowait",
             "-netdev","user,id=net0","-device","virtio-net-pci,netdev=net0,disable-modern=on,disable-legacy=off","-no-reboot"]
        if disk: cmd+=["-drive",f"file={disk},if=none,id=disk0,format=raw","-device","virtio-blk-pci,drive=disk0,disable-modern=on,disable-legacy=off"]
        if extra: cmd+=extra
        s.p=subprocess.Popen(cmd,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
        for _ in range(50):
            try:
                s.s=socket.create_connection(("127.0.0.1",port)); break
            except OSError: time.sleep(0.2)
        s.s.settimeout(0.5); s.log=""
    def read(s,t=1.0):
        end=time.time()+t; out=""
        while time.time()<end:
            try:
                d=s.s.recv(65536)
                if not d: break
                out+=d.decode("latin1")
            except socket.timeout: pass
        s.log+=out; return out
    def expect(s,pat,t=30):
        end=time.time()+t; buf=""
        while time.time()<end:
            buf+=s.read(0.5)
            if re.search(pat,buf): return buf
        return buf+"\n<<TIMEOUT>>"
    def send(s,txt): s.s.sendall(txt.encode())
    def close(s):
        try: s.p.kill()
        except: pass
    def shot(s,path):
        q=socket.socket(socket.AF_UNIX); q.connect(s.qmp); q.recv(4096)
        q.sendall(b'{"execute":"qmp_capabilities"}'); q.recv(4096)
        q.sendall(json.dumps({"execute":"screendump","arguments":{"filename":path}}).encode()); time.sleep(1); q.recv(4096)

def _qmp(s, cmd, **args):
    import socket, json
    q=socket.socket(socket.AF_UNIX); q.connect(s.qmp); q.recv(4096)
    q.sendall(b'{"execute":"qmp_capabilities"}'); q.recv(4096)
    q.sendall(json.dumps({"execute":cmd,"arguments":args}).encode()); time.sleep(0.3); r=q.recv(65536); q.close(); return r
Nir.qcmd=_qmp
def _key(s, *keys):
    s.qcmd("send-key", keys=[{"type":"qcode","data":k} for k in keys])
Nir.key=_key
def _login(s):
    s.expect(r"login:",60); s.send("root\n"); s.expect(r"assword",10); s.send("nirmala\n"); s.expect(r"~ # ",15)
Nir.login=_login
def _put(s, path, text):
    s.send("cat > %s <<'EOT'\n%sEOT\n"%(path,text)); s.read(1.0)
Nir.put=_put
