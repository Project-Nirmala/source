import sys,time; sys.path.insert(0,"/home/claude/h")
from qemu import Nir
def start(n, extra=""):
    n.send("mkdir -p /tmp/.X11-unix; chmod 1777 /tmp/.X11-unix; Xnirmala :0 -nolisten tcp -fp built-ins -noreset %s > /tmp/x.log 2>&1 &\n"%extra); n.read(2)
