def clamp16(v):
    return max(-32768, min(32767, v))

def _block(data, b, p1, p2, out):
    h = data[b]
    shift, filt = h >> 4, (h >> 2) & 3
    for k in range(16):
        n = data[b + 1 + k // 2] >> (0 if k & 1 else 4) & 15
        n = n - 16 if n >= 8 else n
        s = (n << shift) >> 1 if shift <= 12 else (-2048 if n < 0 else 0)
        if filt == 1:
            s += p1 + (-p1 >> 4)
        elif filt == 2:
            s += (p1 << 1) + ((-((p1 << 1) + p1)) >> 5) - p2 + (p2 >> 4)
        elif filt == 3:
            s += (p1 << 1) + ((-(p1 + (p1 << 2) + (p1 << 3))) >> 6) - p2 + (((p2 << 1) + p2) >> 4)
        s = clamp16(s)
        s = ((s & 0x7fff) ^ 0x4000) - 0x4000
        out.append(s)
        p2, p1 = p1, s
    return h, p1, p2

def decode(data):
    out, p1, p2 = [], 0, 0
    for b in range(0, len(data) - 8, 9):
        h, p1, p2 = _block(data, b, p1, p2, out)
        if h & 1:
            break
    return out

def decode_looped(data, loop_byte, max_passes=8192):
    out, p1, p2, b = [], 0, 0, 0
    seen = {}
    for _ in range(max_passes * 64):
        if b == loop_byte:
            key = (p1, p2)
            if key in seen:
                return out, seen[key]
            seen[key] = len(out)
        h, p1, p2 = _block(data, b, p1, p2, out)
        b = loop_byte if h & 1 else b + 9
        if len(seen) > max_passes:
            break
    return out, seen[min(seen, key=seen.get)] if seen else 0
