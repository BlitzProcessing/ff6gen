import re
ARRAY = re.compile(r'^(static\s+)?const\s+(u8|u16|u32|s8|s16|s32)\s+(\w+)\s*\[(\d*)\]\s*'
                   r'(__attribute__\(\((?:[^()]|\([^()]*\))*\)\)\s*)?=\s*\{(.*?)\};[^\n]*\n', re.S | re.M)
SIZE = {'u8': 1, 's8': 1, 'u16': 2, 's16': 2, 'u32': 4, 's32': 4}

PAGE = re.compile(r'section\("\.page\d+"\)')
def _fixed(align):
    a = re.sub(r',?\s*section\("\.page\d+"\)', '', align)
    return '' if re.fullmatch(r'__attribute__\(\(\s*\)\)\s*', a) else a

def dedupe(text, hoist_pages=False):
    if hoist_pages:
        pages = {}
        for m in ARRAY.finditer(text):
            static, typ, name, _, align, body = m.groups()
            if static and align and PAGE.search(align):
                flat = re.sub(r'\s+', '', re.sub(r'/\*.*?\*/', '', body, flags=re.S))
                pages.setdefault((typ, flat), set()).add(PAGE.search(align).group(0))
        multi = {k for k, v in pages.items() if len(v) > 1}
        if multi:
            def strip(m):
                static, typ, name, _, align, body = m.groups()
                if not (static and align and PAGE.search(align)):
                    return m.group(0)
                flat = re.sub(r'\s+', '', re.sub(r'/\*.*?\*/', '', body, flags=re.S))
                if (typ, flat) not in multi:
                    return m.group(0)
                return m.group(0).replace(align, _fixed(align) + ' ' if _fixed(align) else '', 1)
            text = ARRAY.sub(strip, text)
    first, out, pos, saved = {}, [], 0, 0
    for m in ARRAY.finditer(text):
        static, typ, name, _, align, body = m.groups()
        if not static:
            continue
        flat = re.sub(r'\s+', '', re.sub(r'/\*.*?\*/', '', body, flags=re.S))
        key = (typ, align or '', flat)
        if key in first:
            out.append(text[pos:m.start()])
            out.append('#define %s %s\n' % (name, first[key]))
            pos = m.end()
            saved += (flat.count(',') + 1 if flat else 0) * SIZE[typ]
        else:
            first[key] = name
    out.append(text[pos:])
    return ''.join(out), saved
def to_page(text, page, keep=()):
    sec = 'section(".page%d")' % page
    def tag(m):
        head = m.group(1)
        name = re.search(r'(\w+)\s*\[', head).group(1)
        if name.startswith(tuple(keep)) if keep else False:
            return m.group(0)
        if '__attribute__((aligned(2)))' in head:
            return head.replace('__attribute__((aligned(2)))', '__attribute__((aligned(2), %s))' % sec) + ' = {'
        assert '__attribute__' not in head, head
        return head + ' __attribute__((aligned(2), %s)) = {' % sec
    return re.sub(r'^((?:static )?const [^=;{]*\[[^=;{]*?) = \{', tag, text, flags=re.M)
