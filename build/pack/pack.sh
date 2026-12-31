#!/bin/bash
# pack.sh <6|7|8>: makes cia/mmN.cia and cia/mmN.3dsx, with artwork of this project only. TC is the folder of the toolchain.
set -e; g=$1; root=$(cd "$(dirname "$0")/../.."; pwd); TC=${TC:-$root/toolchain}; export PATH=$TC/dkp/tools/bin:$TC/dkp/devkitARM/bin:$PATH
[ $g = 7 ] && { dir=mm7; fs=romfs; } || { dir=mm6-mm8; fs=romfs$g; }
num=$([ $g = 6 ] && echo VI || { [ $g = 7 ] && echo VII || echo VIII; }); o=$root/out/pack$g; mkdir -p $o $root/cia; cp $root/build/pack/art/*.py $o; cd $o
python3 banner.py $num; [ -f jingle.wav ] || python3 jingle.py
BT=${BANNERTOOL:-bannertool}; $BT makebanner -i banner.png -a jingle.wav -o b.bnr; $BT makesmdh -s "Might and Magic $num" -l "Might and Magic $num - unofficial port based on OpenEnroth" -p "MM$g 3DS" -i icon48.png -o i.smdh
cp $root/out/$dir/mm7game.elf m.elf; arm-none-eabi-strip m.elf
MK=${MAKEROM:-makerom}; id=$([ $g = 7 ] && echo 0xF7A07 || echo 0xF7A0$g)
$MK -f cxi -o m.cxi -rsf $root/build/pack/app.rsf -target t -exefslogo -elf m.elf -icon i.smdh -banner b.bnr -DAPP_TITLE="MM$g 3DS" -DAPP_CODE=CTR-P-MM${g}P -DAPP_ROMFS=$root/$dir/port/$fs -DAPP_ID=$id -DAPP_MEM=80MB
$MK -f cia -o $root/cia/mm$g.cia -target t -i m.cxi:0:0 -ignoresign; ls -la $root/cia/mm$g.cia
