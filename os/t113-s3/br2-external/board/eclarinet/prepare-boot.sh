#!/bin/sh
set -eu
: "${ECLARINET_UBOOT:?Set ECLARINET_UBOOT to the T113-S3 UART4 u-boot-sunxi-with-spl.bin}"
test -s "$ECLARINET_UBOOT"
install -m 0644 "$ECLARINET_UBOOT" "$BINARIES_DIR/u-boot-sunxi-with-spl.bin"
