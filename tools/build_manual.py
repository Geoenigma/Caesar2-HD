#!/usr/bin/env python
"""Build the HTML5 manual: wraps Manual\\src\\<page>.html fragments in the shared page frame.

    python -I build_manual.py [<Caesar2Win folder>]

Each fragment starts with a comment line  <!-- title: Page title | description -->
and holds the <main> content.  Every <h2 id="..."> becomes an entry in the page's
table of contents.  Output: Manual\\<page>.html (self-contained apart from style.css and img\\).
"""
import html
import os
import re
import sys

PAGES = [  # file, nav label
    ("index", "Home"),
    ("playing", "Playing"),
    ("city", "City"),
    ("economy", "Economy"),
    ("province", "Province"),
    ("military", "Military"),
    ("career", "Career"),
    ("buildings", "Buildings"),
]

FRAME = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title} - Caesar II Manual</title>
<meta name="description" content="{desc}">
<link rel="stylesheet" href="style.css">
<link rel="icon" href="img/illus/forum.png">
</head>
<body>
<header class="topbar"><div class="inner">
<a class="brand" href="index.html">CAESAR II<small>Manual</small></a>
<nav aria-label="Chapters">{nav}</nav>
</div></header>
<div class="page{cls}">
{toc}<main>
{body}
<footer>Caesar II (Impressions Games, 1995), Windows CD version 1.01.  This manual describes the game's
rules as found in its program code; numbers are the game's own.  Pictures are taken from the game's
data files.  Chapter: {title}.</footer>
</main>
</div>
</body>
</html>
"""


def build(root):
    src = os.path.join(root, "Manual", "src")
    out = os.path.join(root, "Manual")
    for name, _ in PAGES:
        path = os.path.join(src, name + ".html")
        if not os.path.exists(path):
            print("missing", path)
            continue
        text = open(path, encoding="utf-8").read()
        m = re.match(r"\s*<!--\s*title:\s*(.*?)\s*\|\s*(.*?)\s*-->\s*", text, re.S)
        title, desc = (m.group(1), m.group(2)) if m else (name, "")
        body = text[m.end():] if m else text
        heads = re.findall(r'<h2 id="([^"]+)"[^>]*>(.*?)</h2>', body, re.S)
        if heads:
            items = "".join('<li><a href="#%s">%s</a></li>' % (i, re.sub(r"<[^>]+>", "", t)) for i, t in heads)
            toc = '<aside class="toc"><h2>On this page</h2><ol>%s</ol></aside>\n' % items
            cls = ""
        else:
            toc, cls = "", '" style="grid-template-columns:1fr'
        nav = "".join('<a href="%s.html"%s>%s</a>' % (n, ' aria-current="page"' if n == name else "", lab)
                      for n, lab in PAGES)
        page = FRAME.format(title=html.escape(title), desc=html.escape(desc), nav=nav, toc=toc,
                            body=body.strip(), cls=cls)
        open(os.path.join(out, name + ".html"), "w", encoding="utf-8", newline="\n").write(page)
        print("built %s.html (%d sections)" % (name, len(heads)))
    # check that every local link and image exists
    bad = 0
    for name, _ in PAGES:
        p = os.path.join(out, name + ".html")
        if not os.path.exists(p):
            continue
        t = open(p, encoding="utf-8").read()
        ids = set(re.findall(r'id="([^"]+)"', t))
        for ref in re.findall(r'(?:src|href)="([^"#:]+)(#[^"]*)?"', t):
            f = ref[0]
            if not os.path.exists(os.path.join(out, f)):
                print("  %s: missing file %s" % (name, f))
                bad += 1
        for anchor in re.findall(r'href="#([^"]+)"', t):
            if anchor not in ids:
                print("  %s: missing anchor #%s" % (name, anchor))
                bad += 1
    print("link check: %d problem(s)" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(build(sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
