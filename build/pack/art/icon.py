from art import *
import sys
NUM=sys.argv[1]
def draw(c,s): # s: size, design space 48
    c.scale(s/48,s/48)
    g=C.LinearGradient(0,0,0,48); g.add_color_stop_rgb(0,.16,.20,.42); g.add_color_stop_rgb(1,.05,.05,.13); c.set_source(g); c.paint()
    r=C.RadialGradient(24,20,2,24,20,26); r.add_color_stop_rgba(0,.95,.62,.25,.75); r.add_color_stop_rgba(.5,.7,.25,.12,.35); r.add_color_stop_rgba(1,0,0,0,0); c.set_source(r); c.paint()
    # sword behind
    def sword(a):
        c.save(); c.translate(24,24); c.rotate(math.radians(a)); 
        c.move_to(-2,-23); c.line_to(0,-26); c.line_to(2,-23); c.line_to(2,14); c.line_to(-2,14); c.close_path(); c.set_source_rgb(.80,.84,.90); c.fill_preserve(); c.set_source_rgb(.1,.1,.15); c.set_line_width(1); c.stroke()
        c.set_source_rgb(.55,.60,.70); c.rectangle(0,-23,1.5,36); c.fill()
        c.rectangle(-6.5,14,13,2.6); c.set_source_rgb(.93,.74,.30); c.fill_preserve(); c.set_source_rgb(.25,.15,.03); c.set_line_width(.8); c.stroke()
        c.rectangle(-1.4,16.6,2.8,6); c.set_source_rgb(.45,.22,.10); c.fill(); c.arc(0,24,2.2,0,7); c.set_source_rgb(.93,.74,.30); c.fill(); c.restore()
    sword(45); sword(-45)
    def shield(k):
        c.new_path(); c.move_to(24,9-k); c.curve_to(29,12-k,34,12.5-k,38+k,12-k); c.curve_to(39+k,26,34+k,35,24,41+k); c.curve_to(14-k,35,9-k,26,10-k,12-k); c.curve_to(14,12.5-k,19,12-k,24,9-k); c.close_path()
    shield(1.6); c.set_source_rgb(.18,.10,.02); c.fill()
    shield(.8); g=C.LinearGradient(8,8,40,40); g.add_color_stop_rgb(0,1,.88,.50); g.add_color_stop_rgb(1,.60,.38,.10); c.set_source(g); c.fill()
    shield(-1.6); g=C.LinearGradient(24,8,24,40); g.add_color_stop_rgb(0,.72,.10,.10); g.add_color_stop_rgb(1,.32,.02,.05); c.set_source(g); c.fill()
    c.select_font_face('CZ700'); c.set_font_size(15.5 if len(NUM)<4 else 12); w=c.text_extents(NUM); x=24-w[2]/2-w[0]; y=29.5
    c.set_source_rgb(.15,.02,.02); c.move_to(x+.9,y+.9); c.show_text(NUM); c.set_source_rgb(1,.90,.62); c.move_to(x,y); c.show_text(NUM)
    c.set_source_rgb(.88,.72,.40); c.set_line_width(1.4); c.rectangle(.7,.7,46.6,46.6); c.stroke(); c.set_source_rgb(.15,.08,.02); c.set_line_width(.8); c.rectangle(1.9,1.9,44.2,44.2); c.stroke()
for s in(48,24,192):
    S=C.ImageSurface(C.FORMAT_ARGB32,s,s); draw(C.Context(S),s); S.write_to_png(f'icon{s}.png')
