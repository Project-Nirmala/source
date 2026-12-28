# Nirmala
a hobbyist os, nothing special.

## Build
### Dependencies
curl tar gzip yacc (or bison) xargs, and one of makefs, xorriso, genisoimage or mkisofs (set ISO_TOOL to choose; UEFI needs xorriso, an EFI-capable makefs or a mkisofs with -eltorito-platform)

### Build command
'make'

## ToDo
- improve package manager
- finish installer and release an iso

## VM Support

| **Setting** | **QEMU** | **VirtualBox** | **VMware** | **Hyper-V** |
|---|---|---|---|---|
| **Machine** | q35 or i440fx (`pc`) | PIIX3 or ICH9 | BIOS or UEFI VM | Generation 1 only |
| **vCPU** | 16 | 16 | 16 | 16 |
| **Disk** | virtio-blk, AHCI, NVMe, IDE (`pc`) | SATA, NVMe, IDE | SATA, NVMe, IDE | IDE |
| **NIC** | virtio-net, e1000, pcnet, tulip | PRO/1000 (82540EM, 82543GC, 82545EM), PCnet, virtio-net | e1000, vlance | Legacy Network Adapter |
| **Sound** | intel-hda, AC97 | AC'97, HD Audio | HD Audio | none |
| **Display** | std, vmware | VMSVGA | SVGA II | standard |

