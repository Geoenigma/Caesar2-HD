"""Write c2info.txt, the text behind the Query panel's Help / Tips / History buttons (c2hd.dll).

usage: python -I make_info.py <C2.HLP> <Manual folder> <output c2info.txt>

The game's Help buttons call WinHelp, which Windows 11 no longer has.  c2hd.dll answers those calls
with its own panel instead.  This script gathers what the panel shows:
  * for each building: its entry from the HTML manual (Manual/src/buildings.html: picture, cost, size,
    jobs, purpose, link), the house levels in Manual/src/city.html that depend on it, and the reach
    the coverage overlay draws;
  * every help topic of the game's own C2.HLP (WinHelp 4, uncompressed), by context number, so the
    Help, Tips and History tabs show the original text.

Output (UTF-8, one item per line; read by c2hd.c, info_load):
  [topic <page>]      title=  head=  p=<paragraph> ...
  [building <page>]   name= picture= link= fact=<label>|<value>  p=<manual paragraph>  need=<level>|<text>
                      needhead=<heading over the need= lines, when not "Houses that need it">
                      help= tips= history=   (topic pages)
"""
import bisect, html, os, re, struct, sys


# ---- WinHelp reader -------------------------------------------------------------------------------
class HLP:
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        magic, dirstart = struct.unpack_from('<II', self.d, 0)
        if magic != 0x00035F3F:
            raise SystemExit(f'{path}: not a WinHelp file')
        self.files = {}
        self._btree(dirstart + 9, self._dir_leaf)
        s = self.file('|SYSTEM')
        _, self.minor, _, _, self.flags = struct.unpack_from('<HHHIH', s, 0)
        if self.minor <= 16 or self.flags != 0:
            raise SystemExit(f'{path}: compressed or old help files are not supported (minor {self.minor}, flags {self.flags})')

    def file(self, name):
        off = self.files[name]
        used = struct.unpack_from('<I', self.d, off + 4)[0]
        return self.d[off + 9: off + 9 + used]

    def _btree(self, off, leaf):
        (magic, _, pagesize, _, _, _, root, _, _, nlevels, _) = struct.unpack_from('<HHH16sHHHhHHI', self.d, off)
        assert magic == 0x293B
        pages = off + 38
        page = root
        for _ in range(nlevels - 1):
            page = struct.unpack_from('<H', self.d, pages + page * pagesize + 4)[0]
        while page != 0xFFFF:
            p = pages + page * pagesize
            _, n, _, nxt = struct.unpack_from('<HHhH', self.d, p)
            q = p + 8
            for _ in range(n):
                q = leaf(q)
            page = nxt

    def _dir_leaf(self, q):
        e = self.d.index(b'\0', q)
        self.files[self.d[q:e].decode('latin-1')] = struct.unpack_from('<I', self.d, e + 1)[0]
        return e + 5

    def titles(self):
        out = {}
        def leaf(q):
            to = struct.unpack_from('<I', self.d, q)[0]
            e = self.d.index(b'\0', q + 4)
            out[to] = self.d[q + 4:e].decode('cp1252')
            return e + 1
        self._btree(self.files['|TTLBTREE'] + 9, leaf)
        return out

    def ctxomap(self):
        s = self.file('|CTXOMAP')
        n = struct.unpack_from('<H', s, 0)[0]
        return dict(struct.unpack_from('<iI', s, 2 + 8 * i) for i in range(n))

    def topics(self):
        """[(title, [record strings, has_jump])] in file order (= TTLBTREE order)."""
        t = self.file('|TOPIC')
        s = b''.join(t[b + 12:b + 4096] for b in range(0, len(t), 4096))
        pos = lambda p: (p >> 14) * (4096 - 12) + (p & 0x3FFF) - 12
        p = pos(struct.unpack_from('<i', t, 4)[0])
        out = []
        while 0 <= p < len(s) - 21:
            bsz, _, _, nxt, dl1, rt = struct.unpack_from('<IIiiIB', s, p)
            ld1, ld2 = s[p + 21:p + dl1], s[p + dl1:p + bsz]
            if rt == 2:
                out.append((ld2.split(b'\0')[0].decode('cp1252'), []))
            elif rt == 0x20 and out:
                out[-1][1].append(([x.decode('cp1252') for x in ld2.split(b'\0') if x],
                                   any(c in ld1 for c in (0xE2, 0xE3, 0xE6, 0xE7))))
            if nxt <= 0 or pos(nxt) <= p:
                break
            p = pos(nxt)
        return out


NAV = {'Help', 'Tips', 'History', ''}

def paragraphs(records):
    """The text of one topic: (display heading, [paragraphs])."""
    head, paras = None, []
    for strings, jump in records:
        if jump:
            strings = [x for x in strings if x.strip() not in NAV]
        strings = [x for x in strings if not re.match(r'^\*\d+\s*-{5,}', x)]
        if not strings:
            continue
        if head is None:
            head = ''.join(strings).strip()
            continue
        cur = strings[0]
        for nxt in strings[1:]:
            if re.search(r'[.!?:]["\')]?\s*$', cur):
                paras.append(cur)
                cur = nxt
            elif cur.endswith((' ', '\t')) or nxt.startswith((' ', '\t', ',', '.', ';', ')')):
                cur += nxt
            else:
                cur += ' ' + nxt
        paras.append(cur)
    clean = lambda x: re.sub(r'\s+', ' ', x).strip()
    return clean(head or ''), [clean(x) for x in paras if clean(x)]


# ---- manual ---------------------------------------------------------------------------------------
def text(s):
    return html.unescape(re.sub(r'<[^>]+>', '', s)).strip()

def manual_cards(manual):
    src = open(os.path.join(manual, 'src', 'buildings.html'), encoding='utf-8').read()
    cards = {}
    for m in re.finditer(r'<div class="card bld">(.*?)</div></div>', src):
        c = m.group(1)
        name = text(re.search(r'<h3>(.*?)</h3>', c).group(1))
        pic = re.search(r'img/illus/(\w+)\.png', c)
        cards[name] = {
            'picture': pic.group(1) if pic else '',
            'purpose': text(re.search(r'<p>(.*?)</p>', c).group(1)),
            'facts': [(text(a), text(b)) for a, b in re.findall(r'<dt>(.*?)</dt><dd>(.*?)</dd>', c)],
            'link': re.search(r'<a href="([^"]+)">More</a>', c).group(1),
        }
    return cards

def needs_rows(manual):
    src = open(os.path.join(manual, 'src', 'city.html'), encoding='utf-8').read()
    sec = src[src.index('id="needs"'):src.index('id="house-levels"')]
    return [(text(a), text(b)) for a, b in re.findall(r'<tr><td>(\d+ [^<]*)</td><td>(.*?)</td></tr>', sec)]


# (help page, manual card name, needs-table pattern, reach shown by the coverage overlay,
#  tips page, history page; None = the page after the help page)
BUILDINGS = [
    (145, 'Housing plot', r'.', None, None, None),
    (235, 'Shrine', None, 'Land value around it (radius 2, rising to 3 with its grade)', 236, 237),
    (250, 'Temple', None, 'Land value around it (radius 2, rising to 4 with its grade)', 236, 237),
    (265, 'Basilica', None, 'Land value around it (radius 3, rising to 4 with its grade)', 236, 237),
    (280, 'Forum (Aventine / Janiculan / Palatine)', r'[Ff]orum', 'Tax cover 3 / 4 / 5 tiles around the forum', None, None),
    (295, 'Gardens', None, None, None, None),
    (310, 'Road', None, None, None, None),
    (325, 'Plaza', None, None, None, None),
    (340, 'Aqueduct', None, None, None, None),
    (355, 'Reservoir', r'[Rr]eal water', 'Real water 3 / 2 / 1 tiles and pipe access 6 / 5 / 4 tiles, by pressure', None, None),
    (370, 'Well', r'[Aa]ny water', 'Simple water 2 tiles', None, None),
    (385, 'Fountain', r'[Rr]eal water', 'Real water 6 tiles, while a reservoir supplies it', None, None),
    (400, 'Baths', r'Baths', 'Bath cover 5 tiles, growing to 8 with the baths', None, None),
    (415, 'Tower / Gate', r'wall, tower or gate|gate', 'Holds back houses of level 13 and up within 2 tiles', None, None),
    (430, 'Tower / Gate', r'wall, tower or gate|gate', 'Holds back houses of level 13 and up within 2 tiles', None, None),
    (445, 'Wall', r'walls|wall, tower', None, None, None),
    (460, 'Praefecture', r'prefecture|security', 'Patrol cover 3 tiles; holds back houses of level 17 and up within 2 tiles', None, None),
    (475, 'Barracks', r'barracks|security', 'Patrol cover 3 tiles; holds back houses of level 12 and up within 3 tiles', None, None),
    (490, 'Theater', r'[Ee]ntertainment', 'Entertainment 3 / 2 / 1 within 5 / 7 / 9 tiles', None, None),
    (505, 'Odeum', r'[Ee]ntertainment', 'Entertainment 3 / 2 / 1 within 7 / 9 / 11 tiles', 491, 492),
    (520, 'Arena', r'[Ee]ntertainment', 'Entertainment 3 / 2 / 1 within 5 / 7 / 9 tiles', None, None),
    (535, 'Colosseum', r'[Ee]ntertainment', 'Entertainment 3 / 2 / 1 within 7 / 9 / 11 tiles', 521, 522),
    (550, 'Circus', r'[Ee]ntertainment', 'Entertainment 3 / 2 / 1 within 6 / 8 / 10 tiles', None, None),
    (565, 'Circus Maximus', r'[Ee]ntertainment', 'Entertainment 3 / 2 / 1 within 8 / 10 / 12 tiles', 551, 552),
    (580, 'Grammaticus', r'Grammaticus', 'Schooling 6 tiles', None, None),
    (595, 'Rhetor', r'Rhetor', 'Higher schooling 8 tiles', None, 582),
    (610, 'Library', r'[Ll]ibrary', 'The whole city: 1,200 people per library', 15079, 582),
    (625, 'Business', r'business', 'Holds back houses: level 8 and up within 4 tiles, level 13 and up within 2', None, None),
    (640, 'Hospital', r'[Hh]ospital', 'The whole city: 1,000 people per hospital', None, None),
    (655, 'Market', r'[Mm]arket', 'Market access 3 tiles; holds back houses of level 20 and up within 2 tiles', None, None),
    (835, 'Provincial Road', None, None, None, None),
    (865, 'Provincial Wall', None, None, None, None),
    (880, 'Cohort Fort', None, None, None, None),
    (895, 'Work Camp', None, None, None, None),
    (910, 'Warehouse', None, None, None, None),
    (925, 'Shipyard', None, None, None, None),
    (940, 'Farm', None, None, None, None),
    (955, 'Mine', None, None, None, None),
    (970, 'Quarry', None, None, None, None),
    (985, 'Trading Post', None, None, None, None),
    (1000, 'Port', None, None, None, None),
]
# help pages the game asks for that C2.HLP lacks (WinHelp showed an error): the topic that has the text
HELP_FALLBACK = {505: 15124, 535: 15127, 565: 15074, 610: 15078}


def main():
    hlp_path, manual, out_path = sys.argv[1:4]
    h = HLP(hlp_path)
    titles = h.titles()
    keys = sorted(titles)
    topics = h.topics()
    if len(topics) != len(keys) or any(topics[i][0] != titles[keys[i]] for i in range(len(keys))):
        raise SystemExit('topic list and title index disagree')
    ctx = h.ctxomap()
    lines = ['; c2info.txt - written by tools\\hd\\make_info.py from C2.HLP and the HTML manual; read by c2hd.dll']

    have = set()
    for page in sorted(ctx):
        i = bisect.bisect_right(keys, ctx[page]) - 1
        if i < 0:
            continue
        head, paras = paragraphs(topics[i][1])
        if not paras:
            continue
        have.add(page)
        lines += ['', f'[topic {page}]', f'title={topics[i][0]}', f'head={head or topics[i][0]}']
        lines += [f'p={x}' for x in paras]

    cards = manual_cards(manual)
    needs = needs_rows(manual)
    for page, name, pat, reach, tips, hist in BUILDINGS:
        c = cards.get(name)
        if not c:
            raise SystemExit(f'manual has no building card "{name}"')
        disp = 'Gate' if page == 430 else 'Tower' if page == 415 else name
        lines += ['', f'[building {page}]', f'name={disp}', f'picture={c["picture"]}', f'link={c["link"]}']
        lines += [f'fact={a}|{b}' for a, b in c['facts']]
        if reach:
            lines.append(f'fact=Reach|{reach}')
        lines.append(f'p={c["purpose"]}')
        if pat:
            if page == 145:
                lines.append('needhead=What each house level needs')
            for lvl, need in needs:
                if re.search(pat, need):
                    lines.append(f'need={lvl}|{need}')
        helpp = HELP_FALLBACK.get(page, page)
        tips = tips if tips is not None else page + 1
        hist = hist if hist is not None else page + 2
        for key, p in (('help', helpp), ('tips', tips), ('history', hist)):
            if p in have:
                lines.append(f'{key}={p}')
    with open(out_path, 'w', encoding='utf-8', newline='\r\n') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'{out_path}: {len(have)} help topics, {len(BUILDINGS)} buildings')


if __name__ == '__main__':
    main()
