#!/usr/bin/env python3
"""Reproduction: native declarations Core's own source index cannot match
(CORE-QUAT-001-R2 publication limitation).

Run after GNATdoc generation, from anywhere:

    python3 docs/quaternion-qualification/local-index-gaps.py obj/docs/native/api

It reads only, and changes no gate. Each reported entry would make
pages_and_targets() in scripts/link_gnatdoc_types.py reject the publication.
"""
import html
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
import link_gnatdoc_types as index  # noqa: E402
from highlight_gnatdoc_ada import strip_highlighting  # noqa: E402

source_map = index.sources(ROOT / 'src')
counts, total = Counter(), 0
for path in sorted(Path(sys.argv[1]).glob('*.html')):
    if path.name == 'index.html':
        continue
    text = path.read_text(encoding='utf-8')
    package = index.re.findall(r'<h1>([^<]+)</h1>', text)[0].lower()
    for section in index.SECTION.finditer(text):
        total += 1
        raw = index.plain(strip_highlighting(section[3]))
        shown = ' '.join(html.unescape(raw).split())[:90]
        if package not in source_map:
            kind = 'nested package page'
        else:
            try:
                source_map[package].match(raw)
                continue
            except index.CrossReferenceError:
                kind = ('operator function' if shown.startswith('function "')
                        else 'formal package' if shown.startswith('with package ')
                        else 'other')
        counts[kind] += 1
        print(f'{kind}: {package}: {shown}')
print(f'sections={total} unmatched={sum(counts.values())} {dict(sorted(counts.items()))}')
