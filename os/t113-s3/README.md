# Option B Linux bring-up

Run `os/t113-s3/check-dts.sh /path/to/linux-6.12` from the repository root with a C preprocessor, dtc, fdtget and Python 3. This compiles the complete ARM tree, including the shared RISC-V DTS files. The check resolves the DTB pin groups and compares their functions with the kernel driver.

The Buildroot external tree is a pre-hardware draft. Buildroot 2025.02 accepts the defconfig. The top-level DTS links into the overlay so the file copied into Linux is self-contained. Use an absolute external path and supply a board-specific SPL/U-Boot image supporting the UART4 console on PB2/PB3 before image creation.

```sh
export ECLARINET_UBOOT=/absolute/path/to/u-boot-sunxi-with-spl.bin
make -C /path/to/buildroot BR2_EXTERNAL="$PWD/os/t113-s3/br2-external" eclarinet_t113s_defconfig
make -C /path/to/buildroot
```

The stock MangoPi MQ-R configuration uses UART3 for console traffic, which would collide with the sensor stream. Linux uses ttyS0 for UART4 and ttyS1 for UART3. The board requests 32 MHz APB1 and 2 Mbps UART3. Check clock rounding, UART error and 115200 console operation on silicon. The DTB tests cannot measure baud rates, audio clock accuracy or mixer behavior.
