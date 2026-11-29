# The icon of Open It UP 3rd: "3RD" in blocks on pink. Own artwork.
import struct, io
from PIL import Image, ImageDraw
PINK = '#ff4fa0'
# "3" en blanco (como el "2" de la 2nd); "RD" en negro (la "D" es la de la 2nd).
WHITE = [(60,260,240,100),(200,260,100,480),(60,450,240,100),(60,640,240,100)]
BLACK = [(350,260,100,480),(350,260,250,100),(520,260,100,290),(350,450,270,100),
         (670,260,100,480),(670,260,190,100),(670,640,190,100),(840,340,100,320)]
POLY = [(450,550),(555,550),(620,740),(515,740)]   # pata de la R
def svg():
    r = lambda c,f: ''.join('<rect x="%d" y="%d" width="%d" height="%d" fill="%s"/>' % (x,y,w,h,f) for x,y,w,h in c)
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1000 1000"><rect width="1000" height="1000" rx="140" fill="%s"/>' % PINK
            + r(WHITE,'#fff') + r(BLACK,'#000') + '<polygon points="%s" fill="#000"/></svg>' % ' '.join('%d,%d' % p for p in POLY))
def render(size):
    s = 4; big = size * s; k = big / 1000
    im = Image.new('RGBA', (big, big), (0,0,0,0)); d = ImageDraw.Draw(im)
    d.rounded_rectangle((0,0,big-1,big-1), radius=int(140*k), fill=PINK)
    for c,f in ((WHITE,'#ffffff'),(BLACK,'#000000')):
        for x,y,w,h in c: d.rectangle((x*k, y*k, (x+w)*k-1, (y+h)*k-1), fill=f)
    d.polygon([(x*k,y*k) for x,y in POLY], fill='#000000')
    return im.resize((size,size), Image.LANCZOS)
def png(size):
    b = io.BytesIO(); render(size).save(b, 'PNG'); return b.getvalue()
open('icon.svg','w').write(svg())
render(1024).save('icon.png')
# .ico con PNG dentro, 6 tamanos como el de la 2nd
sizes = [16,32,48,64,128,256]; data = [png(z) for z in sizes]
out = struct.pack('<HHH',0,1,len(sizes)); off = 6 + 16*len(sizes)
for z,b in zip(sizes,data):
    out += struct.pack('<BBBBHHII', z%256, z%256, 0, 0, 1, 32, len(b), off); off += len(b)
open('icon.ico','wb').write(out + b''.join(data))
# .icns con PNG dentro
ents = [(b'icp4',16),(b'icp5',32),(b'icp6',64),(b'ic07',128),(b'ic08',256),(b'ic09',512),(b'ic10',1024),
        (b'ic11',32),(b'ic12',64),(b'ic13',256),(b'ic14',512)]
body = b''.join(t + struct.pack('>I', 8+len(p)) + p for t,p in ((t,png(z)) for t,z in ents))
open('icon.icns','wb').write(b'icns' + struct.pack('>I', 8+len(body)) + body)
print(svg())
