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
# CORE-DEPTH-001-R1: the first successor that adds public units. It is chained
# to the CORE-COMPAT-510-001-R1 state and may add or change only the entries
# listed in DEPTH_RECORD. It can never remove an entry.
DEPTH_RECORD = QUALIFICATION + '/core-depth-001-r1-requalification.json'
DEPTH_RECORD_SHA = '79cbe7e90ae78d90d90718ca27176d63481a916862df43d21e60bae5064f7622'
DEPTH_GENERIC = (QUALIFICATION + '/gnatdoc-generic-qualification-core-depth-001-r1.json',
                 'cffb77e086ead4500b28a78b0562e82e4910a0921a449bfa3d479a4f890d79de')
DEPTH_AUTHORED = (QUALIFICATION + '/gnatdoc-authored-core-depth-001-r1.json',
                  'bfb31e4e142b2932ef24f41ba23944923c1695f702f33169bff08c3e5a142418')
DEPTH_PUBLIC_GENERIC = (
    'docs/verified-examples/public-generic-qualification-core-depth-001-r1.json',
    'f201114b248a5e6f0b18a7a85536ddeacbbe6433fc621c61e6bfa0c8b21fe54c')
DEPTH_ADDED_SPECS = {f'src/opencv-core-{name}_access.ads' for name in (
    'bfloat16', 'bool', 'channel', 'float8_e4m3fn', 'float8_e4m3fnuz', 'int64', 'uint32', 'uint64')}
DEPTH_CHANGED_SPECS = {'src/opencv.ads', 'src/opencv-core.ads', 'src/opencv-core-sparse.ads'}
DEPTH_AUTHORED_INPUTS = {'README.md', 'docs/core-operations-guide.md', 'docs/documentation.md',
                         'docs/interop-and-compatibility.md', 'docs/typed-access-guide.md'}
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


def depth_requalification(root=ROOT):
    """Reviewed CORE-DEPTH-001-R1 record: exact additions and changes, no removals."""
    data = pinned(root, DEPTH_RECORD, DEPTH_RECORD_SHA)
    require(set(data) == {'schema_version', 'task', 'scope', 'base', 'sources', 'native',
                          'authored', 'publication', 'declarations', 'compiler_inputs'} and
            data['schema_version'] == 1 and data['task'] == 'CORE-DEPTH-001-R1',
            'unapproved depth requalification record')
    require(set(data['compiler_inputs']) == {'src/internal/opencv-internal-c_api.ads'},
            'depth compiler input scope changed')
    for table in ('sources', 'native', 'authored', 'publication'):
        delta = data[table]
        require(set(delta) == {'added', 'changed'} and
                not delta['added'].keys() & delta['changed'].keys() and
                all(re.fullmatch('[0-9a-f]{64}', sha) for sha in delta['added'].values()) and
                all(set(v) == {'before', 'after'} and v['before'] != v['after'] and
                    all(re.fullmatch('[0-9a-f]{64}', v[k]) for k in v)
                    for v in delta['changed'].values()), 'malformed depth delta: ' + table)
    require(set(data['sources']['added']) == DEPTH_ADDED_SPECS and
            set(data['sources']['changed']) == DEPTH_CHANGED_SPECS,
            'depth source requalification scope changed')
    require(not data['authored']['added'] and
            set(data['authored']['changed']) == DEPTH_AUTHORED_INPUTS,
            'depth authored requalification scope changed')
    require(len(data['native']['added']) == len(DEPTH_ADDED_SPECS) and
            data['native']['added'].keys() == data['publication']['added'].keys(),
            'depth native/publication additions differ')
    return data


def extended(predecessor, current, delta, label):
    """Current inventory is the predecessor plus exactly the reviewed delta."""
    expected = dict(predecessor)
    for name, change in delta['changed'].items():
        require(expected.get(name) == change['before'], f'depth predecessor hash differs: {name}')
        expected[name] = change['after']
    require(not expected.keys() & delta['added'].keys(), f'depth addition already qualified: {label}')
    expected.update(delta['added'])
    for name in sorted(expected.keys() | current.keys()):
        require(expected.get(name) == current.get(name),
                f'depth {label} entry differs from reviewed delta: {name}')


def depth_successor(root, predecessor, pair, tables):
    current = pinned(root, *pair)
    require(predecessor.keys() == current.keys(), 'depth record fields changed')
    for key in predecessor:
        if key in tables:
            extended(predecessor[key], current[key], tables[key], key)
        else:
            require(predecessor[key] == current[key], f'depth record changed: {key}')
    return current


def generic(root=ROOT):
    predecessor = successor(root, GENERIC, {'source_sha256', 'native_sha256'})
    delta = depth_requalification(root)
    return depth_successor(root, predecessor, DEPTH_GENERIC,
                           {'source_sha256': delta['sources'], 'native_sha256': delta['native']})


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
    """R1 authored state, then the exact CORE-DEPTH-001-R1 successor."""
    delta = depth_requalification(root)
    return depth_successor(root, r1_authored(root), DEPTH_AUTHORED,
                           {'inputs': delta['authored'], 'native_sha256': delta['native']})


def r1_authored(root=ROOT):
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
    return current


def public_generic(root=ROOT):
    predecessor = successor(root, PUBLIC_GENERIC, {'source_sha256', 'native_sha256'}, prefix='public/')
    delta = depth_requalification(root)
    sources = {table: {'public/' + name.removeprefix('src/'): value for name, value in entries.items()}
               for table, entries in delta['sources'].items()}
    return depth_successor(root, predecessor, DEPTH_PUBLIC_GENERIC,
                           {'source_sha256': sources, 'native_sha256': delta['native']})


def publication(root=ROOT):
    """Qualified changes of frozen files: VER-001R1, R1 and CORE-DEPTH-001-R1.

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
    for name, change in depth_requalification(root)['publication']['changed'].items():
        prior = changes[name]['after'] if name in changes else examples.get(name)
        require(change['before'] == prior, f'depth predecessor hash differs: {name}')
        changes.setdefault(name, {'before': prior})['after'] = change['after']
    return changes


def publication_added(root=ROOT):
    """Reviewed files that no frozen publication contains."""
    return depth_requalification(root)['publication']['added']


def unchanged_or_requalified(baseline, current, exempt, root=ROOT):
    """Compare a frozen publication inventory with current hashes.

    Files in `exempt` keep their pre-existing structural checks. Requalified
    files must have their recorded frozen hash and exactly the reviewed new
    hash, and added files exactly their reviewed hash. Every other baseline
    file must be byte-identical.
    """
    for name, sha in publication_added(root).items():
        require(name not in baseline, f'added file is in the frozen baseline: {name}')
        require(current.get(name) == sha, f'added publication bytes differ: {name}')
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
