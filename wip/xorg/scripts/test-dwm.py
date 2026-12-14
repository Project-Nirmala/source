import sys,time; sys.path.insert(0,"/home/claude/h")
from qemu import Nir
from xrun import start
n=Nir("/home/claude/nir/build/nirmala.iso",mem="1G")
n.login()
start(n); time.sleep(6)
n.send("DISPLAY=:0 dwm > /tmp/dwm.log 2>&1 &\n"); time.sleep(4)
n.send("DISPLAY=:0 xhello > /tmp/h.log 2>&1 &\n"); time.sleep(2)
n.send("DISPLAY=:0 xhello > /tmp/h2.log 2>&1 &\n"); time.sleep(3)
n.qcmd("input-send-event",events=[{"type":"abs","data":{"axis":"x","value":20000}},{"type":"abs","data":{"axis":"y","value":10000}}])
n.key("alt","2"); time.sleep(1); n.key("alt","1"); time.sleep(1); n.key("x"); time.sleep(1)
n.send("cat /tmp/dwm.log /tmp/h.log /tmp/h2.log; jobs\n"); print(n.read(3))
n.shot("/tmp/s4.ppm"); n.close()
