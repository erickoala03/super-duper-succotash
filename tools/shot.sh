#!/bin/sh
# Boot headless, run monitor commands from stdin, e.g.  echo 'sendkey a' | tools/shot.sh out.png 6
OUT=$1; WAIT=${2:-6}; T=$(mktemp -d)
(sleep $WAIT; while read -r l; do case "$l" in sleep*) $l;; *) echo "$l"; sleep .08;; esac; done; echo "screendump $T/s.ppm"; sleep 1; echo quit) | timeout 55 qemu-system-i386 -m 128 -kernel build/stuntos.elf -vga std -display none -serial file:$T/log -monitor stdio >/dev/null
cat $T/log; python3 -c "from PIL import Image;Image.open('$T/s.ppm').save('$OUT')" 2>/dev/null || cp $T/s.ppm $OUT; rm -r $T
