```mermaid
%%{init: {"flowchart": {"nodeSpacing": 12, "rankSpacing": 18, "padding": 4, "htmlLabels": true, "curve": "linear"}, "theme": "base", "themeVariables": {"fontSize": "12px", "primaryColor": "#ffffff", "primaryBorderColor": "#000000", "primaryTextColor": "#000000", "lineColor": "#000000", "clusterBkg": "#ffffff", "clusterBorder": "#000000", "background": "#ffffff"}}}%%
flowchart LR

subgraph boot["Boot and kernel"]
  kernel["Kernel core<br/>main.c"]
  exec["Process exec<br/>exec.c"]
  syscalls["Syscalls<br/>syscall.c"]
  vmm["Virtual memory<br/>vmm.c"]
end

subgraph plat["Devices and services"]
  devices["Drivers"]
  vfs["VFS<br/>vfs.c"]
  lemonfs["LemonFS<br/>lemonfs.c"]
  network["Networking<br/>net.c"]
  libc["C library"]
end

subgraph user["User environment"]
  init["Init<br/>init.c"]
  login["Login<br/>login.c"]
  utils["Utilities"]
  gpmd["gpmd<br/>main.c"]
  curses["libcurses"]
end

subgraph dev["Development tools"]
  cc["nircc<br/>main.c"]
  as["niras<br/>main.c"]
  ld["nirld<br/>main.c"]
  make["nirmake<br/>main.c"]
end

subgraph mgmt["System management"]
  inst["Installer<br/>engine.c"]
  rootfs["mkroot<br/>mkroot.c"]
  pkg["Package manager"]
end

op(("OS user"))
boot0(("Bootloader"))

boot0 -.->|starts| kernel
kernel -.->|initializes| exec
kernel -.->|drivers| devices
kernel -.->|filesystem| vfs
kernel -.->|networking| network
kernel -.->|services| syscalls
kernel -.->|memory| vmm
vfs -.->|dispatches| lemonfs
op -.->|authenticates| login
login -->|starts shell| op
op -.->|runs| utils
op -.->|pointer| gpmd
inst -->|builds root| rootfs
inst -->|creates fs| rootfs
cc -.->|emits asm| as
as -.->|objects| ld
make -.->|invokes| cc

classDef bw fill:#ffffff,stroke:#000000,stroke-width:1px,color:#000000
class kernel,exec,syscalls,vmm,devices,vfs,lemonfs,network,libc,init,login,utils,gpmd,curses,cc,as,ld,make,inst,rootfs,pkg,op,boot0 bw
```
