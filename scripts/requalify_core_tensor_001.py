#!/usr/bin/env python3
"""CORE-TENSOR-001-R1 explicit acquisition; never a generation step.

Drafts the successor records for one added public package. Every record is the
frozen predecessor plus that package, and every "before" value comes from a
frozen record. The drafts authorize nothing until their SHA-256 is reviewed
and pinned in core_doc_requalification.py, core_verified_examples.py and
verify_core_source_view.py, whose oracles rebuild the publication themselves.

  inputs  successor acquisitions, from pristine native output and Ada source
  record  the bounded delta, from an enhanced site and both compiler maps
"""
import argparse
import json
import subprocess
from pathlib import Path

import core_doc_requalification as rq
from core_verified_examples import VER_MAPPINGS
from link_gnatdoc_types import require
from verify_core_source_view import strip_api_page

ROOT = Path(__file__).resolve().parent.parent


def sha(path):
    return rq.digest(Path(path).read_bytes())


def write(path, data):
    payload = (json.dumps(data, indent=2, sort_keys=True) + '\n').encode()
    path.write_bytes(payload)
    print(rq.digest(payload), path.relative_to(ROOT))


def tensor_page(native):
    pages = [p for p in (native / 'api').glob('*.html')
             if f'<h1>{rq.TENSORS}</h1>' in p.read_text()]
    require(len(pages) == 1, 'one native page required for ' + rq.TENSORS)
    return pages[0]


def inputs(native):
    page = tensor_page(native)
    actual = {p.relative_to(native).as_posix(): sha(p) for p in native.rglob('*') if p.is_file()}
    pairs = ((rq.GENERIC[1], rq.TENSOR_GENERIC[0], 'src/'),
             (rq.R1_AUTHORED, rq.TENSOR_AUTHORED[0], 'src/'),
             (rq.PUBLIC_GENERIC[1], rq.TENSOR_PUBLIC_GENERIC[0], 'public/'))
    for predecessor, name, prefix in pairs:
        data = rq.pinned(ROOT, *predecessor)
        data['native_sha256'].update({'api/' + page.name: sha(page),
                                      rq.API_INDEX: sha(native / rq.API_INDEX)})
        require(data['native_sha256'] == actual, 'native output changed beyond the added package')
        if 'source_sha256' in data:
            data['source_sha256'][prefix + Path(rq.TENSOR_SPEC).name] = sha(ROOT / rq.TENSOR_SPEC)
            require(data['source_sha256'] == {prefix + p.name: sha(p) for p in (ROOT / 'src').glob('*.ads')},
                    'public specifications changed beyond the added package')
        write(ROOT / name, data)


def record(native, site, maps, candidate):
    page = tensor_page(native)
    name = 'api/' + page.name
    prior = rq.r1_publication(ROOT)
    old_native = rq.pinned(ROOT, *rq.GENERIC[1])['native_sha256']
    drafts, compared = {}, {}
    for platform, (old_name, pin) in zip(('debian', 'ubuntu'), VER_MAPPINGS.values()):
        require(platform in old_name, 'unexpected compiler map order')
        old, new = rq.pinned(ROOT, old_name, pin), json.loads((maps / platform).read_bytes())
        require(all(old['provenance'][f] == new['provenance'][f] for f in ('ali', 'compiler', 'libadalang')),
                'compiler, ALI or Libadalang identity changed')
        drafts[platform] = {
            'added': {k: v for k, v in new['inputs'].items() if k not in old['inputs']},
            'changed': {k: {'before': v, 'after': new['inputs'][k]}
                        for k, v in old['inputs'].items() if new['inputs'][k] != v}}
        compared[platform] = {'map_sha256': sha(maps / platform), 'provenance': new['provenance']}
        native_ids = {'before': old['native_sha256'], 'after': new['native_sha256']}
    require(drafts['debian'] == drafts['ubuntu'], 'compiler input delta differs between platforms')

    def git(revision, suffix):
        return subprocess.check_output(['git', '-C', str(ROOT), 'rev-parse', revision + suffix],
                                       text=True).strip()
    data = {
        'schema_version': 1, 'task': 'CORE-TENSOR-001-R1', 'package': rq.TENSORS, 'page': name,
        'scope': 'One added public package with its body. No other specification, body, native package '
                 'page, guide or source page changes.',
        'base': {'commit': git('origin/main', '^{commit}'), 'tree': git('origin/main', '^{tree}')},
        'candidate': {'commit': git(candidate, '^{commit}'), 'tree': git(candidate, '^{tree}')},
        'added': {rq.TENSOR_SPEC: sha(ROOT / rq.TENSOR_SPEC), rq.TENSOR_BODY: sha(ROOT / rq.TENSOR_BODY),
                  name: sha(page)},
        'native': {rq.API_INDEX: {'before': old_native[rq.API_INDEX], 'after': sha(native / rq.API_INDEX)}},
        'published': {name: rq.digest(strip_api_page((site / name).read_text())[0].encode())},
        'publication': {n: {'before': prior[n]['after'], 'after': sha(site / n)}
                        for n in (rq.API_INDEX, rq.SEARCH_INDEX)},
        'counts': json.loads((site / 'api/presentation.json').read_text())['counts'],
        'compiler_inputs': drafts['debian'], 'compiler_native': native_ids, 'compiler_maps': compared}
    for changed in (rq.API_INDEX, rq.SEARCH_INDEX):
        rq.without_addition(changed, (site / changed).read_bytes(), data)
    rq.without_addition(rq.API_INDEX, (native / rq.API_INDEX).read_bytes(), data, native=True)
    write(ROOT / rq.TENSOR_RECORD, data)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('step', choices=('inputs', 'record'))
    parser.add_argument('--native', required=True, type=Path)
    parser.add_argument('--site', type=Path)
    parser.add_argument('--maps', type=Path, help='directory holding the files "debian" and "ubuntu"')
    parser.add_argument('--candidate', help='commit whose sources and maps are recorded')
    args = parser.parse_args()
    if args.step == 'inputs':
        inputs(args.native)
    else:
        record(args.native, args.site, args.maps, args.candidate)
