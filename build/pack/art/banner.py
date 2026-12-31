from art import *
import icon
from icon import NUM
S=C.ImageSurface(C.FORMAT_ARGB32,256,128); c=C.Context(S)
c.save(); c.translate(80,2); icon_s=96
T=C.ImageSurface(C.FORMAT_ARGB32,192,192); icon.draw(C.Context(T),192); c.restore()
g=C.LinearGradient(0,0,0,128); g.add_color_stop_rgb(0,.16,.20,.42); g.add_color_stop_rgb(1,.05,.05,.13); c.set_source(g); c.rectangle(4,4,248,120); c.fill()
c.save(); c.rectangle(14,18,92,92); c.clip(); c.translate(14,18); c.scale(92/192,92/192); c.set_source_surface(T,0,0); c.paint(); c.restore()
c.set_source_rgb(.88,.72,.40); c.set_line_width(2.5); c.rectangle(5,5,246,118); c.stroke()
c.select_font_face('CZ700')
for t,z,y,col in(('MIGHT',21,42,(1,.9,.62)),('AND MAGIC',21,66,(1,.9,.62)),(NUM,30,104,(.95,.35,.25))):
    c.set_font_size(z); w=c.text_extents(t); x=180-w[2]/2-w[0]; c.set_source_rgb(.03,.02,.08); c.move_to(x+1.5,y+1.5); c.show_text(t); c.set_source_rgb(*col); c.move_to(x,y); c.show_text(t)
S.write_to_png('banner.png')
