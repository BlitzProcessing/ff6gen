import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'tools/gfx'), str(ROOT/'tools/map'), str(ROOT/'tools')]
from title_ppu import asm_tables
from snesgfx import decode_4bpp_tile
from ff6map import FF6Data

OPEN = ROOT/'disasm/src/cutscene/opening.asm'
GROUND = 84

def assets():
    fd = FF6Data(str(ROOT/'disasm'))
    blob = (ROOT/'disasm/assets/gfx/title_opening.en.4bpp').read_bytes()
    def gfx(i, off, size):
        start = fd.gfx_off[i]+off
        return fd.gfx_blob[start:start+size]
    raw = gfx(0x22,0,0x800)+gfx(0x1f,0x800,0x800)+gfx(0x20,0,0x800)+blob[0x940:0xd40]
    assert len(raw) == 224*32
    tilepal = asm_tables(str(OPEN),'.byte')['OpeningTilePal']
    assert len(tilepal) == 224
    tiles = np.array([decode_4bpp_tile(raw[i:i+32]) for i in range(0,len(raw),32)],dtype=np.uint8)
    tiles = np.where(tiles, tiles+((np.array(tilepal,dtype=np.uint8)&3)*16)[:,None,None],0)
    grid = np.zeros((128,128),dtype=np.uint8)
    for src,dst in [(0,0),(0x400,0x40),(0,0x80),(0x400,0xc0),
                    (0x800,0x2000),(0xc00,0x2040),(0x800,0x2080),(0xc00,0x20c0)]:
        y,x = divmod(dst//2,128)
        grid[y:y+32,x:x+32] = np.frombuffer(blob[0xbc0+src:0xbc0+src+1024],dtype=np.uint8).reshape(32,32)
    grid[64:] = grid[:64]
    assert int(grid.max()) < len(tiles), 'tilemap references uninitialized tail'
    texture = tiles[grid].transpose(0,2,1,3).reshape(1024,1024)
    words = asm_tables(str(OPEN))
    pal = np.zeros(256,dtype=np.uint16)
    for base,name in [(16,'OpeningBGPal1'),(32,'OpeningBGPal2'),(48,'OpeningBGPal3')]:
        pal[base:base+16] = words[name]
    rgb5 = np.stack((pal&31,(pal>>5)&31,(pal>>10)&31),axis=1).astype(np.int16)
    return texture,rgb5,grid,raw

def matrix():
    denom = (np.arange(224,dtype=np.int32)*(65535//224)) >> 8
    values = np.where(denom == 0,65535,16384//np.maximum(denom,1))
    a = np.zeros(224,dtype=np.int32)
    a[24:] = values[:200]
    a[-1]=a[-2]
    return a
