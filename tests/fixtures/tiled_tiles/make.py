"""Makes the files of the test of a map saved by Tiled itself: tilesets as stock art comes (a full-colour sheet with a
margin and a spacing, tiles larger than the map's, a collection of single pictures), and a map that flips and turns
their tiles, which Tiled then saves as JSON and draws. Needs Pillow; the last two commands need Tiled (1.12.2 made the
files here).

    python3 make.py .
    tiled --export-map json rooms/hall.tmx rooms/hall.tmj
    tmxrasterizer --hide-object-layers rooms/hall.tmx hall_by_tiled.png

Every colour is one of the palette of pictures/title.png, so that what the import draws can be held to Tiled's picture
pixel by pixel. All of it is made up here: no art of anyone's.
"""
import os
import random
import sys

from PIL import Image

root = sys.argv[1]
os.makedirs(root + "/rooms/tiles", exist_ok=True)
os.makedirs(root + "/pictures", exist_ok=True)
random.seed(4)
pal=[(0,0,0)]+[(random.randrange(256),random.randrange(256),random.randrange(256)) for _ in range(255)]
def palpic(path,w,h,f,trns=None):
    im=Image.new("P",(w,h)); im.putpalette([v for c in pal for v in c]); im.putdata([f(x,y) for y in range(h) for x in range(w)])
    im.save(path,**({"transparency":trns} if trns is not None else {}))
palpic(root+"/pictures/title.png",64,36,lambda x,y:1+(x+y)%200)
# full colour with alpha, colours exactly of the palette so that the picture can be compared with Tiled's
cols,rows=5,4; w=2*2+cols*16+(cols-1); h=2*2+rows*16+(rows-1)
im=Image.new("RGBA",(w,h),(255,0,255,255))
for r in range(rows):
  for c in range(cols):
    n=r*cols+c
    for y in range(16):
      for x in range(16):
        col=pal[1+(n*11+(x//3)+(y//5)*4)%239]
        a=0 if (x+y*2+n)%9==0 else 255
        im.putpixel((2+c*17+x,2+r*17+y),col+(a,))
im.save(root+"/rooms/tiles/sheet.png")
palpic(root+"/rooms/tiles/big.png",64,48,lambda x,y:0 if (x-16)%32<6 and y<20 else 1+(x*3+y)%239, trns=0)
Image.new("RGBA",(24,40),pal[7]+(255,)).save(root+"/rooms/tiles/lamp.png")
im=Image.new("RGBA",(40,24),pal[90]+(255,)); im.paste(pal[30]+(255,),(0,0,10,10)); im.save(root+"/rooms/tiles/crate.png")
open(root+"/game.toml","w").write('id = "x"\nname = "X"\napi = 1\nformat = 6\n')
open(root+"/menus.json","w").write('{"first":"m","pages":{"m":{"background":"title"}}}')
open(root+"/rooms/tiles/sheet.tsx","w").write('''<?xml version="1.0" encoding="UTF-8"?>
<tileset version="1.10" tiledversion="1.12.2" name="sheet &amp; wall" tilewidth="16" tileheight="16" spacing="1" margin="2" tilecount="20" columns="5">
 <image source="sheet.png" width="%d" height="%d"/>
 <tile id="3" type="wall"><objectgroup draworder="index" id="2"><object id="1" x="1" y="2" width="4" height="4"/></objectgroup></tile>
</tileset>
'''%(w,h))
open(root+"/rooms/tiles/furniture.tsx","w").write('''<?xml version="1.0" encoding="UTF-8"?>
<tileset version="1.10" tiledversion="1.12.2" name="furniture" tilewidth="40" tileheight="40" tilecount="2" columns="0">
 <grid orientation="orthogonal" width="1" height="1"/>
 <tile id="2"><image source="lamp.png" width="24" height="40"/></tile>
 <tile id="5"><image source="crate.png" width="40" height="24"/></tile>
</tileset>
''')
W,H=20,12
def csv(v): return "\n"+",\n".join(",".join(str(v[y*W+x]) for x in range(W)) for y in range(H))+"\n"
fl=[0,0x80000000,0x40000000,0x20000000,0xA0000000,0x60000000,0xC0000000,0xE0000000]
ground=[(1+random.randrange(20))|random.choice(fl) for _ in range(W*H)]
second=[0]*(W*H)
for _ in range(25): second[random.randrange(W*H)]=(101+random.randrange(4))|random.choice([0,0x80000000,0x40000000,0xC0000000])
third=[0]*(W*H); third[5*W+3]=203; third[8*W+10]=206; third[2*W+18]=206|0x80000000; third[1*W+1]=203
hid=[5]*(W*H)
open(root+"/rooms/hall.tmx","w").write('''<?xml version="1.0" encoding="UTF-8"?>
<map version="1.10" tiledversion="1.12.2" orientation="orthogonal" renderorder="right-down" width="%d" height="%d" tilewidth="16" tileheight="16" infinite="0" nextlayerid="9" nextobjectid="4">
 <properties><property name="seed" type="int" value="4"/></properties>
 <tileset firstgid="1" source="tiles/sheet.tsx"/>
 <tileset firstgid="101" name="big" tilewidth="32" tileheight="24" tilecount="4" columns="2"><tileoffset x="3" y="-2"/><image source="tiles/big.png" width="64" height="48"/></tileset>
 <tileset firstgid="201" source="tiles/furniture.tsx"/>
 <layer id="1" name="ground" width="20" height="12"><data encoding="csv">%s</data></layer>
 <layer id="2" name="over" width="20" height="12"><data encoding="csv">%s</data></layer>
 <layer id="3" name="furniture" width="20" height="12"><data encoding="csv">%s</data></layer>
 <layer id="4" name="sketch" width="20" height="12" visible="0"><data encoding="csv">%s</data></layer>
 <objectgroup id="5" name="objects"><object id="1" name="door" x="10" y="20" width="30" height="50"><properties><property name="name" value="The door"/></properties></object></objectgroup>
 <objectgroup id="6" name="walkable"><object id="2" name="floor" x="0" y="100"><polygon points="0,0 320,0 320,90 0,90"/></object></objectgroup>
</map>
'''%(W,H,csv(ground),csv(second),csv(third),csv(hid)))
