"""CORE-DOC-VER-001R1 successor qualification boundary; no enhancer imports.

CORE-DOC-VER-001 edited only Ada comments in two public specifications. The
frozen predecessor records stay byte-identical and pinned here. Each successor
record must equal its predecessor except for the exact source, native and
publication entries declared in the reviewed requalification record, whose
"before" values must equal the frozen predecessor values. Nothing here grants
link or content authority: the independent oracles still reconstruct every
page, search record and compiler destination from current source and native
bytes. This module only bounds which previously qualified bytes may differ.
"""
import hashlib
import html
import json
import re
from pathlib import Path

from link_gnatdoc_types import require

ROOT = Path(__file__).resolve().parent.parent
QUALIFICATION = 'docs/enhancer-qualification'
RECORD = QUALIFICATION + '/core-doc-ver-001-requalification.json'
RECORD_SHA = 'e78a285a0aa7a7e21307e0e6881b8c54b4904cfe549fed158a95693070741e26'
# (frozen predecessor, its original pin), (successor, its reviewed pin)
GENERIC = ((QUALIFICATION + '/gnatdoc-generic-qualification.json',
            '146a6f6375be14788996e04585ac141bfc308c5be87b040198f5d74c5c74bcfc'),
           (QUALIFICATION + '/gnatdoc-generic-qualification-core-doc-ver-001.json',
            '7356b7a95a9edc1cb8c1189d803cf61f952868297403c27125a4adcf4bcc7a77'))
AUTHORED = ((QUALIFICATION + '/gnatdoc-authored.json',
             '97a3351cbe0f852d5aeddea64fcffab9f66fdf56499b717caab82d06e9f67b65'),
            (QUALIFICATION + '/gnatdoc-authored-core-doc-ver-001.json',
             '8ff8d3ce6b48f658c196abe11ea39a821e03bf50a85c10fea6c026dde3b9eff3'))
# CORE-COMPAT-510-001-R1: one further, explicitly reviewed authored successor
# chained to the frozen CORE-DOC-VER-001R1 after-state above (not a general
# successor chain). It may differ from that state only in the exact authored
# input hashes, and the rendered publication only in the exact files, listed
# in R1_RECORD. Every other byte keeps its VER-001R1 qualification.
R1_RECORD = QUALIFICATION + '/core-compat-510-001-r1-requalification.json'
R1_RECORD_SHA = '0d9d2e206ad7427f85f6f0b3b277df8cd9e10f64d735758892b2b9f93f136a1b'
R1_AUTHORED = (QUALIFICATION + '/gnatdoc-authored-core-compat-510-001-r1.json',
               '51e6718946305ccb5858186fe445e3ae2706f044676e4adb58b66d92d555540e')
R1_AUTHORED_INPUTS = {'README.md', 'docs/core-operations-guide.md', 'docs/index.html',
                      'docs/interop-and-compatibility.md'}
R1_PUBLICATION = {'api/gnatdoc-search-index.json', 'api/index.html',
                  'guides/core-operations-guide.html', 'guides/interop-and-compatibility.html'}
PUBLIC_GENERIC = (('docs/verified-examples/public-generic-qualification.json',
                   '2623a2d5746241e567434fe0db4b86ea7b87ad518311cb24e45c71bd67e329be'),
                  ('docs/verified-examples/public-generic-qualification-core-doc-ver-001.json',
                   'bfbde59db7e3407d4f61abd4a3439d4b5e967d1b5d37c4b36c22049282f28137'))
# CORE-TENSOR-001-R1: exactly one added public package, chained to the frozen
# state above. TENSOR_RECORD names every added and changed file; removing the
# package again must reproduce the predecessor bytes of each changed file.
TENSORS = 'OpenCV.Core.Tensors'
TENSOR_SPEC = 'src/opencv-core-tensors.ads'
TENSOR_BODY = 'src/opencv-core-tensors.adb'
TENSOR_RECORD = QUALIFICATION + '/core-tensor-001-r1-requalification.json'
TENSOR_RECORD_SHA = 'fad1cbc7206dcdf0bb77fec1543d6c80760247409d1e78fbdd350afb9dd485d1'
TENSOR_GENERIC = (QUALIFICATION + '/gnatdoc-generic-qualification-core-tensor-001-r1.json',
                  '34131bb85f8e40006f22b1fc86fdf1ea6be1ccaeef9797198272b0bd192eaaa4')
TENSOR_AUTHORED = (QUALIFICATION + '/gnatdoc-authored-core-tensor-001-r1.json',
                   '95c6fcf61253f57cbefd1da5625b4392c974e1ef731c6a74ee9e563cf9b61c49')
TENSOR_PUBLIC_GENERIC = ('docs/verified-examples/public-generic-qualification-core-tensor-001-r1.json',
                         'de5119d7837517674e545aefb102f922af442165cc6f712bf671ffdaf75a1128')
API_INDEX = 'api/index.html'
SEARCH_INDEX = 'api/gnatdoc-search-index.json'
PARAGRAPH = re.compile(r'<p>([^<]*)')


def digest(payload):
    return hashlib.sha256(payload).hexdigest()


def pinned(root, name, expected):
    path = Path(root) / name
    require(path.is_file() and not path.is_symlink(), 'missing qualification record: ' + name)
    payload = path.read_bytes()
    require(digest(payload) == expected, 'unreviewed qualification record: ' + name)
    return json.loads(payload)


def requalification(root=ROOT):
    data = pinned(root, RECORD, RECORD_SHA)
    require(set(data) == {'schema_version', 'task', 'scope', 'base', 'sources', 'native',
                          'publication', 'compiler_maps', 'environment'} and
            data['schema_version'] == 1 and data['task'] == 'CORE-DOC-VER-001R1',
            'unapproved requalification record')
    for table in ('sources', 'native', 'publication'):
        require(data[table] and all(set(v) >= {'before', 'after'} and v['before'] != v['after']
                                    for v in data[table].values()),
                'requalification entries must record distinct before/after hashes')
    require(set(data['sources']) == {'src/opencv-core.ads', 'src/opencv-core-persistence.ads'},
            'requalification source scope changed')
    require(set(data['native']) <= set(data['publication']) and
            set(data['publication']) - set(data['native']) ==
            {'api/gnatdoc-search-index.json', 'api/index.html'},
            'requalification publication scope changed')
    return data


def successor(root, pair, table, prefix=''):
    """Successor equals frozen predecessor except the declared delta entries."""
    (old_name, old_sha), (new_name, new_sha) = pair
    old, new = pinned(root, old_name, old_sha), pinned(root, new_name, new_sha)
    delta = requalification(root)
    require(old.keys() == new.keys(), 'successor record fields changed')
    for key in old:
        if key not in table:
            require(old[key] == new[key], f'successor record changed outside boundary: {key}')
            continue
        changes = delta['sources'] if key == 'source_sha256' else delta['native']
        changes = {prefix + n.removeprefix('src/') if key == 'source_sha256' and prefix else n: v
                   for n, v in changes.items()}
        require(old[key].keys() == new[key].keys(), f'successor inventory changed: {key}')
        for name in old[key]:
            if name in changes:
                require(old[key][name] == changes[name]['before'] and
                        new[key][name] == changes[name]['after'],
                        f'successor entry differs from reviewed delta: {name}')
            else:
                require(old[key][name] == new[key][name], f'successor entry changed: {name}')
        require(changes.keys() <= old[key].keys(), f'requalified entry not in predecessor: {key}')
    return new


def addition(root=ROOT):
    """Reviewed CORE-TENSOR-001-R1 record: one package, chained to R1."""
    data = pinned(root, TENSOR_RECORD, TENSOR_RECORD_SHA)
    require(set(data) == {'schema_version', 'task', 'scope', 'base', 'candidate', 'package',
                          'page', 'added', 'native', 'published', 'publication', 'counts',
                          'compiler_inputs', 'compiler_native', 'compiler_maps'} and
            data['schema_version'] == 1 and data['task'] == 'CORE-TENSOR-001-R1' and
            data['package'] == TENSORS, 'unapproved tensor requalification record')
    require(re.fullmatch(r'api/[0-9a-f]{64}\.html', data['page']) is not None and
            set(data['added']) == {TENSOR_SPEC, TENSOR_BODY, data['page']} and
            set(data['native']) == {API_INDEX} and set(data['published']) == {data['page']} and
            set(data['publication']) == {API_INDEX, SEARCH_INDEX},
            'tensor requalification scope changed')
    changes = [*data['native'].values(), *data['publication'].values(),
               *data['compiler_inputs']['changed'].values(), data['compiler_native']]
    require(all(set(v) == {'before', 'after'} and v['before'] != v['after'] for v in changes),
            'tensor entries must record distinct before/after hashes')
    prior = r1_publication(root)
    require(all(change['before'] == prior[name]['after']
                for name, change in data['publication'].items()),
            'tensor predecessor hash differs')
    return data


def extended(root, old, record, prefix='src/'):
    """The predecessor plus exactly the reviewed package and native index."""
    new, delta = pinned(root, *record), addition(root)
    require(old.keys() == new.keys(), 'tensor successor fields changed')
    for key in old:
        expected = old[key]
        if key == 'native_sha256':
            require(delta['page'] not in old[key] and
                    old[key][API_INDEX] == delta['native'][API_INDEX]['before'],
                    'tensor native predecessor differs')
            expected = {**old[key], delta['page']: delta['added'][delta['page']],
                        API_INDEX: delta['native'][API_INDEX]['after']}
        elif key == 'source_sha256':
            name = prefix + TENSOR_SPEC.removeprefix('src/')
            require(name not in old[key], 'tensor source predecessor differs')
            expected = {**old[key], name: delta['added'][TENSOR_SPEC]}
        require(new[key] == expected, f'tensor successor changed outside boundary: {key}')
    return new


def without_addition(name, payload, delta, native=False):
    """Remove the added package from one changed file; the rest must be history."""
    def drop(pattern, count, text):
        text, found = re.subn(pattern, '', text)
        require(found == count, f'unexpected tensor entries in {name}')
        return text

    if name == SEARCH_INDEX:
        data = json.loads(payload)
        kept = [r for r in data['records'] if not (r['name'] + '.').startswith(TENSORS + '.')]
        require(len(data['records']) - len(kept) == 8, 'unexpected tensor search records')
        result = (json.dumps(dict(data, records=kept), sort_keys=True, indent=2,
                             ensure_ascii=False) + '\n').encode()
    else:
        require(name == API_INDEX, 'file has no reviewed tensor delta: ' + name)
        page, title = delta['page'].removeprefix('api/'), re.escape(TENSORS)
        text = drop(f'<li><a href={page} target=document-content>{title}</a>', 1, payload.decode())
        if not native:
            search = delta['publication'][SEARCH_INDEX]
            text = drop(f'<a href="{page}#[^"]+" data-symbol="{title}\\.\\w+"></a>', 3, text)
            text = drop(f'<a href="{page}(?:#[^"]+)?" target="document-content" '
                        f'data-search-name="{title}(?:\\.\\w+)?" data-search-kind="\\w+"></a>', 8, text)
            for new, old in (('data-sha256="' + search['after'], 'data-sha256="' + search['before']),
                             ('data-count="1495"', 'data-count="1487"')):
                require(text.count(new) == 1, 'search authority identity differs')
                text = text.replace(new, old)
        result = text.encode()
    before = delta['native' if native else 'publication'][name]['before']
    require(digest(result) == before, f'{name} differs from history beyond the added package')
    return result


def generic(root=ROOT):
    return extended(root, successor(root, GENERIC, {'source_sha256', 'native_sha256'}), TENSOR_GENERIC)


def r1_requalification(root=ROOT):
    """Reviewed CORE-COMPAT-510-001-R1 record, chained to VER-001R1."""
    data = pinned(root, R1_RECORD, R1_RECORD_SHA)
    require(set(data) == {'schema_version', 'task', 'scope', 'base', 'authored',
                          'landing', 'publication'} and data['schema_version'] == 1 and
            data['task'] == 'CORE-COMPAT-510-001-R1', 'unapproved R1 requalification record')
    require(set(data['authored']) == R1_AUTHORED_INPUTS,
            'R1 authored requalification scope changed')
    require(set(data['publication']) == R1_PUBLICATION,
            'R1 publication requalification scope changed')
    for table in ('authored', 'publication'):
        require(all(set(v) == {'before', 'after'} and v['before'] != v['after']
                    and all(re.fullmatch('[0-9a-f]{64}', v[k]) for k in v)
                    for v in data[table].values()),
                'R1 entries must record distinct before/after hashes')
    landing = data['landing']
    require(set(landing) == {'before', 'after'} and landing['before'] != landing['after'],
            'R1 landing delta must record distinct before/after text')
    # Chain: every publication "before" is the VER-001R1 qualified state.
    ver = requalification(root)['publication']
    examples = json.loads(Path(root, QUALIFICATION, 'examples-publication-inventory.json').read_bytes())
    for name, change in data['publication'].items():
        prior = ver[name]['after'] if name in ver else examples.get(name)
        require(change['before'] == prior, f'R1 predecessor hash differs: {name}')
    return data


def authored(root=ROOT):
    """VER-001R1 successor, then the exact R1 authored successor."""
    predecessor = successor(root, AUTHORED, {'native_sha256'})
    current = pinned(root, *R1_AUTHORED)
    delta = r1_requalification(root)['authored']
    require(predecessor.keys() == current.keys(), 'R1 authored record fields changed')
    for key in predecessor:
        if key != 'inputs':
            require(predecessor[key] == current[key], f'R1 authored record changed: {key}')
    require(predecessor['inputs'].keys() == current['inputs'].keys(),
            'R1 authored input inventory changed')
    for name, sha in predecessor['inputs'].items():
        if name in delta:
            require((sha, current['inputs'][name]) ==
                    (delta[name]['before'], delta[name]['after']),
                    f'R1 authored input differs from reviewed delta: {name}')
        else:
            require(current['inputs'][name] == sha, f'R1 authored input changed: {name}')
    return extended(root, current, TENSOR_AUTHORED)


def public_generic(root=ROOT):
    return extended(root, successor(root, PUBLIC_GENERIC, {'source_sha256', 'native_sha256'},
                                    prefix='public/'), TENSOR_PUBLIC_GENERIC, prefix='public/')


def publication(root=ROOT):
    """r1_publication with the two files that list the added package."""
    changes = r1_publication(root)
    for name, change in addition(root)['publication'].items():
        changes[name]['after'] = change['after']
    return changes


def r1_publication(root=ROOT):
    """Qualified publication delta: VER-001R1 composed with COMPAT-510 R1.

    Each entry's "before" is the frozen pre-VER-001R1 hash and "after" the
    current reviewed hash, so existing comparisons against frozen baselines
    remain exact. R1-only files enter with their frozen examples hash.
    """
    changes = {name: dict(change) for name, change in requalification(root)['publication'].items()}
    examples = json.loads(Path(root, QUALIFICATION, 'examples-publication-inventory.json').read_bytes())
    for name, change in r1_requalification(root)['publication'].items():
        if name in changes:
            changes[name]['after'] = change['after']
        else:
            changes[name] = {'before': examples[name], 'after': change['after']}
    return changes


def unchanged_or_requalified(baseline, current, exempt, root=ROOT):
    """Compare a frozen publication inventory with current hashes.

    Files in `exempt` keep their pre-existing structural checks. Requalified
    files must have their recorded frozen hash and exactly the reviewed new
    hash. Every other baseline file must be byte-identical.
    """
    changes = publication(root)
    require(changes.keys() <= baseline.keys(), 'requalified file absent from frozen baseline')
    for name, sha in baseline.items():
        if name in exempt:
            continue
        if name in changes:
            require(sha == changes[name]['before'], f'requalified file has wrong frozen hash: {name}')
            require(current.get(name) == changes[name]['after'], f'requalified publication bytes differ: {name}')
        else:
            require(current.get(name) == sha, f'previously qualified publication bytes changed: {name}')


def comment_text(source):
    return ' '.join(' '.join(m[1].strip() for m in re.finditer(r'(?m)^\s*--(.*)$', source)).split())


def paragraphs(page):
    return [' '.join(html.unescape(m[1]).split()) for m in PARAGRAPH.finditer(page)]


def prose_only(before, after, source, expected):
    """Pristine native page delta is confined to comment-derived description text.

    With every paragraph text run removed, the authenticated previous page and
    the current page must be byte-identical (headings, anchors, profiles, entity
    lists and markup). Each changed paragraph must be verbatim current source
    comment text and absent from it in its previous form.
    """
    require(PARAGRAPH.sub('<p>', before) == PARAGRAPH.sub('<p>', after),
            'native change outside comment-derived description text')
    old, new = paragraphs(before), paragraphs(after)
    require(len(old) == len(new), 'native paragraph inventory changed')
    comments = comment_text(source)
    changed = [(a, b) for a, b in zip(old, new) if a != b]
    require(all(b in comments and a not in comments for a, b in changed),
            'changed native prose is not the edited source comment text')
    require(len(changed) == expected, 'native prose delta count differs from reviewed record')
    return len(changed)
