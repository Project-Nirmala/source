```mermaid
%%{init: {'flowchart': {'nodeSpacing': 14, 'rankSpacing': 30, 'padding': 6, 'diagramPadding': 4, 'subGraphTitleMargin': {'top': 2, 'bottom': 4}}}}%%
flowchart TD

subgraph group_kernel["Kernel"]
  node_boot["Kernel boot<br/>[main.c]"]
  node_syscalls["Syscall dispatch<br/>[syscall.c]"]
  node_process["Process and exec<br/>[proc.c]"]
  node_memory["Virtual memory<br/>[vmm.c]"]
  node_filesystem["VFS and filesystems<br/>[vfs.c]"]
  node_devices["Device drivers"]
  node_network["Networking<br/>[net.c]"]
end

subgraph group_userland["Userland"]
  node_init["System init<br/>[init.c]"]
  node_login["Login<br/>[login.c]"]
  node_commands["Command-line tools"]
  node_terminal["Terminal mouse manager<br/>[main.c]"]
  node_pointer["Pointer control<br/>[pointer.c]"]
  node_selection["Text selection<br/>[select.c]"]
  node_console["Console integration<br/>[console.c]"]
end

subgraph group_toolchain["Native toolchain"]
  node_compiler["C compiler<br/>preprocess, parse, emit<br/>[main.c]"]
  node_assembler["Assembler<br/>assemble to object<br/>[main.c]"]
  node_linker["Linker<br/>link to output<br/>[main.c]"]
  node_make["Build orchestrator<br/>[main.c]"]
end

subgraph group_systemmgmt["System management"]
  node_installer["System installer<br/>[engine.c]"]
  node_packages["Package manager"]
  node_disk["Disk formats"]
end

node_user(("System user"))

node_compiler ~~~ node_assembler
node_linker ~~~ node_make
node_commands ~~~ node_boot
node_pointer ~~~ node_boot
node_disk ~~~ node_compiler
node_packages ~~~ node_assembler


node_user -.->|"authenticates at"| node_login
node_login -->|"starts shell"| node_commands
node_boot -.-> node_syscalls
node_syscalls -.-> node_process
node_syscalls -.-> node_filesystem
node_syscalls -.-> node_devices
node_syscalls -.-> node_network
node_process -.-> node_memory
node_init -.-> node_login
node_terminal -->|"moves pointer"| node_pointer
node_terminal -->|"updates selection"| node_selection
node_terminal -->|"controls console"| node_console
node_installer -.->|"uses disk formats"| node_disk
node_user -.->|"manages packages"| node_packages

click node_boot "https://github.com/project-nirmala/source/blob/master/sys/kern/main.c"
click node_syscalls "https://github.com/project-nirmala/source/blob/master/sys/kern/syscall.c"
click node_process "https://github.com/project-nirmala/source/blob/master/sys/kern/proc.c"
click node_memory "https://github.com/project-nirmala/source/blob/master/sys/vm/vmm.c"
click node_filesystem "https://github.com/project-nirmala/source/blob/master/sys/fs/vfs.c"
click node_devices "https://github.com/project-nirmala/source/tree/master/sys/dev"
click node_network "https://github.com/project-nirmala/source/blob/master/sys/net/net.c"
click node_init "https://github.com/project-nirmala/source/blob/master/sbin/init/init.c"
click node_login "https://github.com/project-nirmala/source/blob/master/bin/login/login.c"
click node_commands "https://github.com/project-nirmala/source/tree/master/bin"
click node_terminal "https://github.com/project-nirmala/source/blob/master/bin/gpmd/src/main.c"
click node_pointer "https://github.com/project-nirmala/source/blob/master/bin/gpmd/src/pointer.c"
click node_selection "https://github.com/project-nirmala/source/blob/master/bin/gpmd/src/select.c"
click node_console "https://github.com/project-nirmala/source/blob/master/bin/gpmd/src/console.c"
click node_compiler "https://github.com/project-nirmala/source/blob/master/bin/nircc/src/main.c"
click node_assembler "https://github.com/project-nirmala/source/blob/master/bin/niras/src/main.c"
click node_linker "https://github.com/project-nirmala/source/blob/master/bin/nirld/src/main.c"
click node_make "https://github.com/project-nirmala/source/blob/master/bin/nirmake/src/main.c"
click node_installer "https://github.com/project-nirmala/source/blob/master/bin/install/src/engine.c"
click node_packages "https://github.com/project-nirmala/source/tree/master/bin/pkg"
click node_disk "https://github.com/project-nirmala/source/tree/master/lib/libdisk"

classDef toneNeutral fill:#f8fafc,stroke:#334155,stroke-width:1.5px,color:#0f172a
classDef toneBlue fill:#dbeafe,stroke:#2563eb,stroke-width:1.5px,color:#172554
classDef toneAmber fill:#fef3c7,stroke:#d97706,stroke-width:1.5px,color:#78350f
classDef toneMint fill:#dcfce7,stroke:#16a34a,stroke-width:1.5px,color:#14532d
classDef toneRose fill:#ffe4e6,stroke:#e11d48,stroke-width:1.5px,color:#881337
classDef toneIndigo fill:#e0e7ff,stroke:#4f46e5,stroke-width:1.5px,color:#312e81
classDef toneTeal fill:#ccfbf1,stroke:#0f766e,stroke-width:1.5px,color:#134e4a
class node_boot,node_syscalls,node_process,node_memory,node_filesystem,node_devices,node_network,node_user toneBlue
class node_init,node_login,node_commands,node_terminal,node_pointer,node_selection,node_console toneAmber
class node_compiler,node_assembler,node_linker,node_make toneMint
class node_installer,node_packages,node_disk toneRose
```
