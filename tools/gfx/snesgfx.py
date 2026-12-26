def decode_2bpp_tile(b):
    return [[((b[y*2]>>(7-x))&1) | (((b[y*2+1]>>(7-x))&1)<<1) for x in range(8)] for y in range(8)]
def decode_4bpp_tile(b):
    return [[((b[y*2]>>(7-x))&1)|(((b[y*2+1]>>(7-x))&1)<<1)|(((b[16+y*2]>>(7-x))&1)<<2)|(((b[16+y*2+1]>>(7-x))&1)<<3)
             for x in range(8)] for y in range(8)]
def decode_3bpp_tile(b):
    return [[((b[y*2]>>(7-x))&1)|(((b[y*2+1]>>(7-x))&1)<<1)|(((b[16+y]>>(7-x))&1)<<2) for x in range(8)] for y in range(8)]
def decode_large_glyph(b):
    return [[(((b[r*2+1]<<8)|b[r*2])>>(15-x))&1 for x in range(16)] for r in range(11)]
def bgr555_to_rgb(c):
    return ((c&31)*255//31, ((c>>5)&31)*255//31, ((c>>10)&31)*255//31)
def rgb_to_md(rgb):
    r,g,b=[min(7,(v*7+127)//255) for v in rgb]
    return (b<<9)|(g<<5)|(r<<1)
def md_to_rgb(w):
    return tuple(((w>>s)&7)*255//7 for s in (1,5,9))
def pack_md_tile(px):
    out=bytearray()
    for row in px:
        for x in range(0,8,2): out.append(((row[x]&15)<<4)|(row[x+1]&15))
    return bytes(out)
