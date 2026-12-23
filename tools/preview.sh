#!/bin/sh
# Writes the screens to $1 (a folder) as screens.png. Needs a built project (for the U8g2 sources) and Python with PIL.
set -e
cd "$(dirname "$0")/.."
R=$PWD; C=$R/.pio/libdeps/mvsr/U8g2/src/clib; OUT=${1:?output folder}
mkdir -p "$OUT/obj"
for f in "$C"/*.c; do o="$OUT/obj/$(basename "$f" .c).o"; [ -f "$o" ] || cc -Os -w -ffunction-sections -fdata-sections -c "$f" -o "$o"; done
c++ -std=c++17 -I"$C" tools/preview.cpp "$OUT"/obj/*.o -Wl,-dead_strip -o "$OUT/preview"
cd "$OUT" && ./preview && python3 - <<'P'
from PIL import Image, ImageDraw, ImageFont
caps=['1  Waiting','2  Holding the button','3  Hearing someone','4  Last heard (tap)','5  Settings (double tap)','6  First start','7  Settings, scrolled','8  Phone setup (code is a stand-in)','9  Phone joined','10  Parrot, waiting','11  After an echo']
S,G=5,30; W,H=640,320
out=Image.new('RGB',(2*W+3*G,6*(H+34)+7*G),(245,245,245)); d=ImageDraw.Draw(out); f=ImageFont.load_default(24)
for i,c in enumerate(caps):
    im=Image.open(f'{i+1}.pbm').convert('L').point(lambda v:255 if v<128 else 0)   # in a PBM, 1 reads as black
    col=Image.new('RGB',im.size,(10,10,14)); col.paste((120,220,255),(0,0),im)
    x,y=G+(i%2)*(W+G),G+(i//2)*(H+34+G)
    d.text((x,y),c,font=f,fill=(20,20,20)); out.paste(col.resize((W,H),Image.NEAREST),(x,y+34))
out.save('screens.png')
P
