#!/usr/bin/env python3
"""CORE-AFFINE-001-R1: authentic ada-gnatdoc-enhancer qualification inputs.

Builds a proposed generic-instance qualification record from this checkout's
public specifications and its genuine GNATdoc output (obj/docs/native, made by
scripts/generate_docs.sh). It is the adopted 25-instance record plus
Float64_Matx3x3, Float32_Matx4x4 and Float64_Matx4x4. The record is an input
for upstream qualification only: no Core gate, pin or configuration reads it.

The released v0.1.10 modules then discover the instances and try to render each
one. Native link targets are stand-ins, so rendering shows only whether an
instance is supported, not that publication works.

Usage: .doc-tools/enhancer/bin/python enhancer_inputs.py OUTPUT.json
"""
import json
import sys
from importlib.metadata import version
from pathlib import Path
from types import SimpleNamespace

from ada_gnatdoc_enhancer import generic_instances as gi
from ada_gnatdoc_enhancer.errors import EnhancementError
from ada_gnatdoc_enhancer.inventory import _one
from ada_gnatdoc_enhancer.util import digest

ROOT = Path(__file__).resolve().parents[3]
ADOPTED = 'docs/verified-examples/public-generic-qualification-core-doc-ver-001.json'
ADDED = {f'opencv.core.float{bits}_matx{size}x{size}': {
    'package': f'OpenCV.Core.Float{bits}_Matx{size}x{size}', 'template': gi.MATRICES,
    'element_type': f'Float{bits}_Value', 'element_owner': 'opencv',
    'dimensions': [size, size]} for bits, size in (('64', 3), ('32', 4), ('64', 4))}


def main(output):
    assert version('ada-gnatdoc-enhancer') == '0.1.10'
    specs = sorted((ROOT / 'src').glob('*.ads'))
    api = ROOT / 'obj/docs/native/api'
    pages = [p for p in sorted(api.glob('*.html')) if p.name != 'index.html']
    instances = json.loads((ROOT / ADOPTED).read_text())['instances']
    assert len(instances) == 25 and not set(instances) & set(ADDED)
    record = {
        'schema_version': 1,
        'instances': dict(sorted({**instances, **ADDED}.items())),
        'source_sha256': {f'public/{p.name}': digest(p.read_bytes()) for p in specs},
        'native_sha256': {f'api/{p.name}': digest(p.read_bytes())
                          for p in [*pages, api / 'index.html', api / 'gnatdoc.css']}}
    payload = (json.dumps(record, indent=1) + '\n').encode()
    Path(output).write_bytes(payload)

    # The released checks, over the same bytes the record names.
    source = {p.name.lower(): p for p in (_one(s) for s in specs) if p}
    native = SimpleNamespace(
        pages={p.name: SimpleNamespace(path=p, original=p.read_text()) for p in pages},
        index=(api / 'index.html').read_text(),
        original_css=(api / 'gnatdoc.css').read_bytes())
    assert len(source) == len(specs), 'a public specification has no package'
    found, _ = gi.discover(source, record['instances'])

    stand_in = SimpleNamespace(path=Path('t.html'))
    templates = {gi.MATRICES, gi.VECTORS, gi.CONVERSIONS}
    site = SimpleNamespace(pages={name: stand_in for name in templates},
                           index=native.index, original_css=native.original_css)
    targets = {}
    for item in found.values():
        owner = f"{item['element_owner']}.{item['element_type'].lower()}"
        targets[owner] = (Path('x.html'), 'a')
        for member in gi.MEMBERS[item['template']]:
            targets[f"{item['template']}.{member.lower()}"] = (Path('t.html'), 'b')
    rejected = {}
    for key, item in sorted(found.items()):
        try:
            gi.render(item, source, site, targets)
        except EnhancementError as error:
            rejected[key] = str(error)
    print(f'public specifications: {len(specs)}; native pages: {len(pages)} + index, css')
    print(f'instances discovered: {len(found)}; rendered: {len(found) - len(rejected)}')
    for key, message in rejected.items():
        print(f'REJECTED {key}: {message}')
    print(f'record sha256: {digest(payload)}')


if __name__ == '__main__':
    main(sys.argv[1])
