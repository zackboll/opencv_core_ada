#!/usr/bin/env python3
"""CORE-DEPTH-001-R1 explicit delta acquisition; never a generation step.

`inputs` drafts the successor source/native/authored records from the current
sources and pristine native output. `record` compares the previous qualified
native output and records with the current ones and with a candidate site, and
drafts the exact delta. Neither grants authority: the drafts are reviewed and
pinned in the consuming scripts before any validator accepts them.
"""
import argparse
import json
import re
import subprocess
from pathlib import Path

import core_doc_requalification as rq
from core_verified_examples import VER_001
from enhance_gnatdoc_instances import discover, qualified_instances
from link_gnatdoc_types import SECTION, require, sources, pages_and_targets
from verify_core_source_view import SOURCE_CSS, strip_api_page

ROOT = Path(__file__).resolve().parent.parent
STRUCTURAL = {'api/presentation.json', 'index.html'}
C_API = 'src/internal/opencv-internal-c_api.ads'


def hashes(directory):
    return {p.relative_to(directory).as_posix(): rq.digest(p.read_bytes())
            for p in sorted(directory.rglob('*')) if p.is_file()}


def write(name, record):
    payload = (json.dumps(record, indent=2, sort_keys=True) + '\n').encode()
    with (ROOT / name).open('xb') as stream:
        stream.write(payload)
    print(rq.digest(payload), name)


def predecessors():
    tables = {'source_sha256', 'native_sha256'}
    return (rq.successor(ROOT, rq.GENERIC, tables),
            rq.successor(ROOT, rq.PUBLIC_GENERIC, tables, prefix='public/'), rq.r1_authored(ROOT))


def draft_inputs(native):
    source = sources(ROOT / 'src')
    pages, _ = pages_and_targets(native / 'api', source)
    require(set(pages) == set(source), 'native/source package inventory differs')
    require(discover(source) == qualified_instances(), 'vector/matrix instance associations changed')
    specs = {p.name: rq.digest(p.read_bytes()) for p in sorted((ROOT / 'src').glob('*.ads'))}
    current = hashes(native)
    generic, public, authored = predecessors()
    write(rq.DEPTH_GENERIC[0], {**generic, 'native_sha256': current,
                                'source_sha256': {'src/' + n: s for n, s in specs.items()}})
    write(rq.DEPTH_PUBLIC_GENERIC[0], {**public, 'native_sha256': current,
                                       'source_sha256': {'public/' + n: s for n, s in specs.items()}})
    write(rq.DEPTH_AUTHORED[0], {**authored, 'native_sha256': current,
                                 'inputs': {n: rq.digest((ROOT / n).read_bytes()) for n in authored['inputs']}})


def delta(before, after):
    require(before.keys() <= after.keys(), 'previously qualified entry removed')
    return {'added': {n: after[n] for n in sorted(after.keys() - before.keys())},
            'changed': {n: {'before': before[n], 'after': after[n]}
                        for n in sorted(before) if before[n] != after[n]}}


def declarations(directory):
    """Each native section with its heading, profile and complete description."""
    result = {}
    for path in sorted((directory / 'api').glob('*.html')):
        text = path.read_text()
        package = re.search(r'<h1>([^<]+)</h1>', text)
        if package is None:
            continue
        found = list(SECTION.finditer(text))
        ends = [m.start() for m in found[1:]] + [len(text)]
        for match, end in zip(found, ends):
            result[f'{package[1]}.{match[2]}#{match[1]}'] = text[match.start():end]
    return result


def published(site):
    """Hashes of the source-disabled publication that the frozen records cover."""
    result = {}
    for path in sorted(site.rglob('*')):
        name = path.relative_to(site).as_posix()
        if not path.is_file() or name == SOURCE_CSS or name.startswith('api/source/') or name in STRUCTURAL:
            continue
        payload = path.read_bytes()
        if re.fullmatch(r'api/[0-9a-f]{64}\.html', name):
            payload = strip_api_page(payload.decode())[0].encode()
        result[name] = rq.digest(payload)
    return result


def draft_record(base, base_native, native, site):
    generic, _, authored = predecessors()
    require(hashes(base_native) == generic['native_sha256'],
            'base native output does not reproduce the previous qualification')
    old, new = declarations(base_native), declarations(native)
    require(old.keys() <= new.keys(), 'previously qualified native declaration removed')
    examples = json.loads((ROOT / rq.QUALIFICATION / 'examples-publication-inventory.json').read_bytes())
    before = {n: s for n, s in examples.items() if n not in STRUCTURAL}
    for name, change in rq.requalification(ROOT)['publication'].items():
        before[name] = change['after']
    for name, change in rq.r1_requalification(ROOT)['publication'].items():
        before[name] = change['after']
    maps = {json.loads((ROOT / name).read_bytes())['inputs'][C_API] for name, _ in VER_001.values()}
    require(len(maps) == 1, 'compiler maps disagree on the C interop specification')

    def revision(suffix):
        return subprocess.check_output(['git', '-C', str(ROOT), 'rev-parse', base + suffix], text=True).strip()
    specs = {'src/' + p.name: rq.digest(p.read_bytes()) for p in (ROOT / 'src').glob('*.ads')}
    write(rq.DEPTH_RECORD, {
        'schema_version': 1, 'task': 'CORE-DEPTH-001-R1',
        'scope': 'CORE-DEPTH-001 dense Mat depths: eight added public specifications, three changed ones, '
                 'and five authored documentation inputs',
        'base': {'commit': revision('^{commit}'), 'tree': revision('^{tree}')},
        'sources': delta(generic['source_sha256'], specs),
        'native': delta(generic['native_sha256'], hashes(native)),
        'authored': delta(authored['inputs'],
                          {n: rq.digest((ROOT / n).read_bytes()) for n in authored['inputs']}),
        'publication': delta(before, published(site)),
        'compiler_inputs': {C_API: {'before': maps.pop(), 'after': rq.digest((ROOT / C_API).read_bytes())}},
        'declarations': {'before': len(old), 'after': len(new), 'removed': [],
                         'added': sorted(new.keys() - old.keys()),
                         'changed': sorted(n for n in old if old[n] != new[n])}})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('inputs').add_argument('--native', required=True, type=Path)
    record = commands.add_parser('record')
    record.add_argument('--base', required=True, help='commit of the previous qualification')
    for option in ('base-native', 'native', 'site'):
        record.add_argument('--' + option, required=True, type=Path)
    args = parser.parse_args()
    if args.command == 'inputs':
        draft_inputs(args.native)
    else:
        draft_record(args.base, args.base_native, args.native, args.site)
