import json,re,sys,shlex,os
XB="/home/claude/xbuild"; SRC="/home/claude/src/xs"
cc=json.load(open(XB+"/compile_commands.json"))
SYS="/home/claude/nir/build/rootfs/usr/include"
GI=os.popen("gcc -print-file-name=include").read().strip()
files=[]
for e in cc:
    f=os.path.normpath(os.path.join(e["directory"],e["file"]))
    if "/test/" in f or "/hw/vfb/" in f or "miinitext" in f: continue
    files.append(f)
open("srcs.txt","w").write("\n".join(sorted(set(files)))+"\n")
print(len(set(files)))
