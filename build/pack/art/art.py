import cairocffi as C, random, math, zlib, struct, os, re
import numpy as np
def stone(w,h,seed=1,base=(46,42,38)):
    rnd=np.random.RandomState(seed); a=np.zeros((h,w))
    for s,amp in((40,9),(16,6),(6,4),(2,3),(1,3)):
        n=rnd.rand(h//s+3,w//s+3)-.5
        ys=np.arange(h)/s; xs=np.arange(w)/s; y0=ys.astype(int); x0=xs.astype(int); fy=(ys-y0)[:,None]; fx=(xs-x0)[None]
        a+=amp*2*((n[y0][:,x0]*(1-fx)+n[y0][:,x0+1]*fx)*(1-fy)+(n[y0+1][:,x0]*(1-fx)+n[y0+1][:,x0+1]*fx)*fy)
    img=np.zeros((h,w,4),np.uint8)
    for i,c in enumerate(base): img[...,2-i]=np.clip(c+a,0,255)
    img[...,3]=255
    s=C.ImageSurface.create_for_data(memoryview(bytearray(img.tobytes())),C.FORMAT_ARGB32,w,h); return s
GOLD=(.88,.72,.40); PALE=(.95,.90,.80); DIM=(.72,.67,.58); RED=(.90,.30,.20)
class P:
    def __init__(s,w,h,seed=1):
        s.w,s.h=w,h; s.s=stone(w,h,seed); s.c=C.Context(s.s)
        o=C.FontOptions(); o.set_antialias(C.ANTIALIAS_GRAY); o.set_hint_style(C.HINT_STYLE_SLIGHT); o.set_hint_metrics(C.HINT_METRICS_ON); s.c.set_font_options(o)
    def font(s,f,z): s.c.select_font_face(f); s.c.set_font_size(z)
    def frame(s,x,y,w,h,fill=None,r=4,col=GOLD,lw=1.5):
        c=s.c; c.new_path(); 
        for cx,cy,a in((x+w-r,y+r,-90),(x+w-r,y+h-r,0),(x+r,y+h-r,90),(x+r,y+r,180)): c.arc(cx,cy,r,math.radians(a),math.radians(a+90))
        c.close_path()
        if fill is not None: c.set_source_rgba(*fill); c.fill_preserve()
        if col: c.set_source_rgb(*col); c.set_line_width(lw); c.stroke()
        else: c.new_path()
    def text(s,x,y,t,f='AS500',z=14,col=PALE,al=0):
        s.font(f,z); w=s.c.text_extents(t)[4]; x-=w*al
        s.c.set_source_rgba(0,0,0,.65); s.c.move_to(round(x)+1,round(y)+1); s.c.show_text(t)
        s.c.set_source_rgb(*col); s.c.move_to(round(x),round(y)); s.c.show_text(t); return w
    def cap(s,x,y,k,z=12): # a key
        s.font('AS700',z); w=max(s.c.text_extents(k)[4]+8,16)
        s.frame(x+.5,y-12.5,w,16,(.86,.82,.74,1),r=min(7,w/2) if len(k)==1 else 4,col=(.25,.2,.15),lw=1)
        s.font('AS700',z); s.c.set_source_rgb(.12,.09,.06); s.c.move_to(round(x+.5+(w-s.c.text_extents(k)[4])/2),round(y)); s.c.show_text(k); return w
    def para(s,x,y,w,t,z=14,lh=18,col=PALE):
        """ [A] is a key, *word* is golden """
        t=re.sub(r'\*([^*\n]+)\*',lambda m:' '.join('*'+q+'*' for q in m[1].split(' ')),t)
        for line in t.split('\n'):
            cx=x
            for tok in re.findall(r'\[[^\]]+\][^\s\[]*|\*[^*]+\*[^\s]*|\S+',line):
                m=re.match(r'\[([^\]]+)\](.*)',tok); g=re.match(r'\*([^*]+)\*(.*)',tok)
                s.font('AS700' if g else 'AS500',z)
                if m: s.font('AS700',12); tw=max(s.c.text_extents(m[1])[4]+8,16)+(s.c.text_extents(m[2])[4])
                elif g: tw=s.c.text_extents(g[1]+g[2])[4]
                else: tw=s.c.text_extents(tok)[4]
                if cx+tw>x+w and cx>x: cx=x; y+=lh
                if m: k=s.cap(cx,y,m[1]); 
                if m and m[2]: s.text(cx+k+1,y,m[2],z=z,col=col)
                elif g: s.text(cx,y,g[1],'AS700',z,GOLD); s.font('AS700',z); o=s.c.text_extents(g[1])[4]; g[2] and s.text(cx+o,y,g[2],z=z,col=col)
                elif not m: s.text(cx,y,tok,z=z,col=col)
                cx+=tw+4
            y+=lh
        return y
    def title(s,t):
        s.frame(5,5,s.w-10,s.h-10,(0,0,0,.28),r=6,lw=2); s.frame(8.5,8.5,s.w-17,s.h-17,None,r=4,col=(.45,.36,.2),lw=1)
        s.text(s.w/2,31,t,'CZ700',17,GOLD,.5)
        s.c.set_source_rgb(.55,.44,.24); s.c.set_line_width(1); s.c.move_to(s.w/2-90,38.5); s.c.line_to(s.w/2+90,38.5); s.c.stroke()
    def rgb(s):
        a=np.frombuffer(bytes(s.s.get_data()),np.uint8).reshape(s.h,s.s.get_stride()//4,4)[:,:s.w]; return a[...,[2,1,0]]
    def save(s,name): 
        from PIL import Image; Image.fromarray(s.rgb()).save(f'png/{name}.png')
        a=s.rgb().astype(np.uint16); v=((a[...,0]>>3)<<11|(a[...,1]>>2)<<5|a[...,2]>>3).astype('<u2').tobytes()
        open(f'out/{name}.pic','wb').write(struct.pack('<4sHHI',b'PIC1',s.w,s.h,len(v))+zlib.compress(v,9))
