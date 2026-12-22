# U-Boot boot script for Allwinner T113-S3 (128 MB DRAM starting at 0x40000000)
setenv kernel_addr_r 0x41000000
setenv fdt_addr_r    0x43000000

setenv bootargs "console=ttyS0,115200 root=/dev/mmcblk0p2 rootfstype=squashfs ro rootwait isolcpus=1 nohz_full=1 rcu_nocbs=1 panic=5"

load mmc 0:1 ${kernel_addr_r} zImage
load mmc 0:1 ${fdt_addr_r} sun8i-t113s-eclarinet.dtb

bootz ${kernel_addr_r} - ${fdt_addr_r}
