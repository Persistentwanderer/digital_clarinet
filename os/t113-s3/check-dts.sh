#!/bin/sh
set -eu
linux=${1:?Usage: check-dts.sh /path/to/linux-6.12}
here=$(dirname "$0")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
ln -s "$(cd "$linux/arch/riscv/boot/dts" && pwd)" "$tmp/riscv"
cc -E -nostdinc -undef -D__DTS__ -x assembler-with-cpp \
  -I"$linux/include" -I"$linux/arch/arm/boot/dts/allwinner" -I"$tmp" \
  "$here/sun8i-t113s-eclarinet.dts" -o "$tmp/board.dts"
dtc -@ -I dts -O dtb -o "$tmp/board.dtb" "$tmp/board.dts"
test -s "$tmp/board.dtb"
echo "Compiled T113-S3 board with $(dtc --version)"
python3 "$here/check-pins.py" "$tmp/board.dtb" "$linux/drivers/pinctrl/sunxi/pinctrl-sun20i-d1.c"
