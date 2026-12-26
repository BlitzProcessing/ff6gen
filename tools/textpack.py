from collections import Counter
from pathlib import Path
import os
import struct
SHORT, LONG, MAX_DEPTH = 128, int(os.environ.get("TEXTPACK_LONG", 0)), 8
ARGS = {0x11: 1, 0x14: 1, 0x16: 1, 0x1c: 1, 0x1d: 1, 0x1e: 1, 0x1f: 1}

def segments(data, field=False):
    data = bytes(data)
    i = 0
    while i < len(data):
        j = i
        if data[i] < 0x20:
            i += 1 + (ARGS.get(data[i], 0) if field else 0)
            if i > len(data):
                raise ValueError('truncated text control')
            yield False, data[j:i]
        else:
            while i < len(data) and data[i] >= 0x20:
                i += 1
            yield True, data[j:i]
def expand_ff6(data, dte):
    out = bytearray()
    for text, part in segments(data, True):
        for b in part:
            out.extend(dte[(b - 128) * 2:(b - 128) * 2 + 2] if text and b >= 128 else [b])
    return bytes(out)
def literal(b):
    return b if b < 128 else 0x8000 | b

def replace(seq, pair, symbol):
    out, i = [], 0
    while i < len(seq):
        if i + 1 < len(seq) and (seq[i], seq[i + 1]) == pair:
            out.append(symbol)
            i += 2
        else:
            out.append(seq[i])
            i += 1
    return out
class Codec:
    def __init__(self, pairs):
        self.pairs = [tuple(p) for p in pairs]
        self.depths = []
        for i, p in enumerate(self.pairs):
            for c in p:
                if c >= 0x8000 and not 0x8080 <= c <= 0x80ff:
                    raise ValueError('noncanonical high literal')
                if 128 <= c < 0x8000 and c >= 128 + i:
                    raise ValueError('forward/cyclic pair')
                if c < 0x20 or (c >= 0x8000 and c < 0x8080):
                    raise ValueError('control/noncanonical literal in pair')
            depth = 1 + max(self.depth(c) for c in p)
            if depth > MAX_DEPTH:
                raise ValueError('pair depth exceeds decoder stack')
            self.depths.append(depth)
    def depth(self, c):
        return self.depths[c - 128] if 128 <= c < 0x8000 else 0
    @staticmethod
    def width(c):
        return 2 if c >= 256 else 1

    @classmethod
    def train(cls, corpus, long=LONG, variant='frequency'):
        seqs = []
        for data, field in corpus:
            seqs.extend([literal(b) for b in p] for text, p in segments(data, field) if text and len(p) > 1)
        pairs, depths = [], {}
        for k in range(SHORT + long):
            counts = Counter()
            for seq in seqs:
                counts.update((a, b) for a, b in zip(seq, seq[1:])
                              if max(depths.get(a, 0), depths.get(b, 0)) < MAX_DEPTH)
            if not counts:
                break
            width = 1 if k < SHORT else 2
            def score(p):
                gain = cls.width(p[0]) + cls.width(p[1]) - width
                return ((counts[p] * gain if variant == 'gain' else counts[p]), counts[p], -p[0], -p[1])
            pair = max(counts, key=score)
            symbol = 128 + k
            pairs.append(pair)
            depths[symbol] = 1 + max(depths.get(c, 0) for c in pair)
            seqs = [replace(s, pair, symbol) for s in seqs]
        return cls(pairs)
    def encode(self, data, field=False, pairs=True):
        out = bytearray()
        for text, part in segments(data, field):
            if not text:
                b = part[0]
                out.extend([0x1b, b] if 0x1b <= b <= 0x1f else [b])
                out.extend(part[1:])
                continue
            seq = [literal(b) for b in part]
            if pairs:
                for i, pair in enumerate(self.pairs):
                    seq = replace(seq, pair, 128 + i)
            for c in seq:
                if c >= 0x8000:
                    out.extend([0x1b, c & 255])
                elif c >= 256:
                    n = c - 256
                    out.extend([0x1c + (n >> 8), n & 255])
                else:
                    out.append(c)
        return bytes(out)
    def decode(self, data, field=False):
        out, stack, i, args = bytearray(), [], 0, 0
        while i < len(data) or stack:
            if stack:
                c = stack.pop()
            elif args:
                out.append(data[i]); i += 1; args -= 1
                continue
            else:
                c = data[i]; i += 1
                if c == 0x1b:
                    c = data[i]; i += 1
                    c |= 0x8000
                elif 0x1c <= c <= 0x1f:
                    c = 256 + ((c - 0x1c) << 8) + data[i]; i += 1
            while 128 <= c < 0x8000:
                a, b = self.pairs[c - 128]
                stack.append(b)
                if len(stack) > MAX_DEPTH:
                    raise ValueError('decoder stack overflow')
                c = a
            c &= 255
            out.append(c)
            args = ARGS.get(c, 0) if field else 0
        if args:
            raise ValueError('truncated control operands')
        return bytes(out)
    def save(self, out):
        Path(out, 'ff6_pairs.bin').write_bytes(b''.join(struct.pack('>HH', *p) for p in self.pairs))
    @classmethod
    def load(cls, out):
        data = Path(out, 'ff6_pairs.bin').read_bytes()
        if len(data) != (SHORT + LONG) * 4:
            raise ValueError('run events.py first: incompatible shared pair table')
        return cls(struct.iter_unpack('>HH', data))
