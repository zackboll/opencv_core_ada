"""Core-owned immutable compiler-map selection; no compiler imports at publication."""
import hashlib
import json

from link_gnatdoc_types import require, sources, pages_and_targets, words, plain
from highlight_gnatdoc_ada import strip_highlighting
from core_doc_requalification import requalification, addition

CONFIGURATION = 'config/opencv_core_config.gpr'
PUBLIC = 'public'
# CORE-TENSOR-001-R1 fresh compiler maps: the thin Ada imports are a compiler
# input of the example, and the native snapshot has one more package.
MAPPINGS = {
    'f405597289217976be3fd42d4b84da66179ebc412dad0f0a8c450861ee42a442': (
        'docs/verified-examples/debian-core-tensor-001-r1.json',
        '5e006c81a2d5a7481fafb1d17f09d09a527907e2d56406acdf6a0880f6b96d4c'),
    'bed2db88e56f69de7bd437319d8b1ed4086afe24629e423f9afd1fb113b8442b': (
        'docs/verified-examples/ubuntu-core-tensor-001-r1.json',
        '7a59f86340093c7187dfaf4ee60eb400a928bf81a731586d9d934220920e5bcc'),
}
# Frozen CORE-DOC-VER-001R1 maps for the comment-only source revision.
VER_MAPPINGS = {
    'f405597289217976be3fd42d4b84da66179ebc412dad0f0a8c450861ee42a442': (
        'docs/verified-examples/debian-core-doc-ver-001.json',
        'ee12bd1257568a99c15c2571fd5e48a7ca064e8a938397deeec6aa729848be31'),
    'bed2db88e56f69de7bd437319d8b1ed4086afe24629e423f9afd1fb113b8442b': (
        'docs/verified-examples/ubuntu-core-doc-ver-001.json',
        '5a7600d95f38e52b8214806f489fa826f4e56e1dc2efb4cc3c2de4d6dadb4cb7'),
}
# Frozen CORE-DOC-EXAMPLES-002R1 maps. Each successor may differ from its
# predecessor only where generator output is bound to the edited source bytes
# or to the whole frozen snapshot; profiles, identities, coordinates, skips,
# compiler/ALI/Libadalang/native fingerprints and other inputs must be equal.
PREDECESSORS = {
    'f405597289217976be3fd42d4b84da66179ebc412dad0f0a8c450861ee42a442': (
        'docs/verified-examples/debian.json',
        '2eeeb283aa0a54113dbeb423653549f13f6238f587c282ab391b9debfc6ba61a'),
    'bed2db88e56f69de7bd437319d8b1ed4086afe24629e423f9afd1fb113b8442b': (
        'docs/verified-examples/ubuntu.json',
        '7ef2b7d4da95909a382661dc2a501556c416241a15f12070fe9b27e81ff23f2e'),
}
SOURCE_BOUND = 'src/opencv-core.ads'
# Reviewed coordinates, never selected by name/order or a URL in metadata.
CALLS = ((1130, 5, 28, 87, 93, 'Create'),
         (1242, 6, 34, 168, 173, 'Clone'),
         (3661, 8, 24, 204, 208, 'Rows'),
         (3669, 8, 47, 227, 234, 'Columns'))


def digest(payload):
    return hashlib.sha256(payload).hexdigest()


def regular(root, name):
    root = root.resolve()
    path = root / name
    require(path.resolve().is_relative_to(root) and path.is_file() and
            not any(p.is_symlink() for p in (path, *path.parents)), 'unsafe compiler input: ' + name)
    return path


def selected_mapping(root):
    key = digest(regular(root, CONFIGURATION).read_bytes())
    require(key in MAPPINGS, 'unqualified compiler configuration SHA-256: ' + key)
    name, pin = MAPPINGS[key]
    payload = regular(root, name).read_bytes()
    require(digest(payload) == pin, 'unreviewed compiler mapping')
    data = json.loads(payload)
    require(data['inputs'][CONFIGURATION] == key, 'incorrect mapping selection')
    for name, expected in data['inputs'].items():
        require(digest(regular(root, name).read_bytes()) == expected, 'stale/missing compiler input: ' + name)
    successor_of_predecessor(root, key, data)
    return MAPPINGS[key], data


def successor_of_predecessor(root, key, data):
    """Bound a fresh map against both frozen generations; never a substitute check."""
    name, pin = VER_MAPPINGS[key]
    payload = regular(root, name).read_bytes()
    require(digest(payload) == pin, 'frozen VER-001R1 compiler mapping changed')
    old = json.loads(payload)
    ver_successor_of_predecessor(root, key, old)
    delta = addition(root)
    require([(r['selected']['sha256'], r['compiler_selected']['sha256']) for r in data['mappings']] ==
            [(r['selected']['sha256'], r['compiler_selected']['sha256']) for r in old['mappings']],
            'compiler declaration source identity changed')
    expected = json.loads(json.dumps(old))
    inputs = delta['compiler_inputs']
    require(not inputs['added'].keys() & old['inputs'].keys() and
            old['native_sha256'] == delta['compiler_native']['before'] and
            all(old['inputs'][n] == v['before'] for n, v in inputs['changed'].items()),
            'compiler map predecessor differs from the reviewed record')
    expected['inputs'].update(inputs['added'])
    expected['inputs'].update({n: v['after'] for n, v in inputs['changed'].items()})
    expected['native_sha256'] = delta['compiler_native']['after']
    # Only the snapshot-bound fingerprints and the hash derived from them.
    for field in ('evidence', 'project'):
        expected['provenance'][field] = data['provenance'][field]
    for record in expected['mappings']:
        record['evidence_sha256'] = fingerprint(data['provenance'])
    require(expected == data, 'compiler map changed outside the requalified tensor boundary')


def fingerprint(value):
    """The released generator's canonical JSON fingerprint."""
    return digest((json.dumps(value, sort_keys=True, indent=2, ensure_ascii=False) + '\n').encode())


def ver_successor_of_predecessor(root, key, data):
    """CORE-DOC-VER-001R1 bound, unchanged, applied to the frozen VER-001R1 map."""
    name, pin = PREDECESSORS[key]
    payload = regular(root, name).read_bytes()
    require(digest(payload) == pin, 'frozen predecessor compiler mapping changed')
    old = json.loads(payload)
    before, after = old['inputs'][SOURCE_BOUND], data['inputs'][SOURCE_BOUND]
    reviewed = requalification(root)['sources'][SOURCE_BOUND]
    require((before, after) == (reviewed['before'], reviewed['after']),
            'successor map does not requalify exactly the reviewed source revision')

    def normalized(value):
        value = json.loads(json.dumps(value))
        value['inputs'][SOURCE_BOUND] = None
        for field in ('evidence', 'project'):
            value['provenance'][field] = None
        for record in value['mappings']:
            record['selected']['sha256'] = record['compiler_selected']['sha256'] = None
            record['evidence_sha256'] = None
        return value
    require(all(r['selected']['sha256'] == r['compiler_selected']['sha256'] == before
                for r in old['mappings']) and
            all(r['selected']['sha256'] == r['compiler_selected']['sha256'] == after
                for r in data['mappings']), 'compiler declaration source identity changed')
    require(normalized(old) == normalized(data),
            'compiler map changed outside the requalified source/snapshot boundary')


def staged_config(root):
    """The only platform variation is the reviewed mapping path and exact pin."""
    (name, pin), _ = selected_mapping(root)
    text = (root / 'docs/gnatdoc-enhancer.toml').read_text()
    default_name, default_pin = next(iter(MAPPINGS.values()))
    require(text.count(default_name) == text.count(default_pin) == 1, 'unreviewed mapping configuration')
    return text.replace(default_name, name).replace(default_pin, pin).encode()


def compiler_destinations(root, site):
    """Reconstruct exact declarations and native profiles independently of enhancer."""
    _, mapping = selected_mapping(root)
    require(len(mapping['mappings']) == 4, 'incomplete compiler call inventory')
    source = sources(root / 'src')
    pages, _ = pages_and_targets(site / 'api', source)
    path, _, sections = pages['opencv.core']
    example = regular(root, 'docs/example.adb').read_text()
    spec = regular(root, 'src/opencv-core.ads')
    lines = spec.read_text().splitlines()
    results = []
    for record, (line, call_line, column, start, end, token) in zip(mapping['mappings'], CALLS):
        expected = {'file': 'src/opencv-core.ads', 'line': line, 'column': 13,
                    'sha256': digest(spec.read_bytes())}
        require(record['selected'] == {**expected, 'kind': 'SubpDecl'} and
                record['compiler_selected'] == expected, 'compiler declaration substitution')
        require(record['occurrence'] == {'line': call_line, 'column': column, 'start': start,
                                        'end': end, 'text': token} and example[start:end] == token,
                'modified compiler call coordinates')
        require(record['source'] == {'file': 'docs/example.adb', 'sha256': digest(example.encode())},
                'stale compiler example')
        candidates = []
        for section in sections:
            raw = plain(strip_highlighting(section[3]))
            declaration = source['opencv.core'].match(raw)
            if declaration['start'] == line:
                require(declaration['name'] == token and lines[line - 1][12:12 + len(token)] == token,
                        'canonical defining token changed')
                complete = '\n'.join(lines[declaration['start'] - 1:declaration['end']]).strip()
                require(words(complete) == words(record['profile']), 'complete compiler profile changed')
                require(record['identity'] == declaration['scope'].lower(), 'canonical identity changed')
                candidates.append((section, raw))
        require(len(candidates) == 1, 'nonunique source/native compiler destination')
        section, raw = candidates[0]
        results.append({'start': start, 'end': end, 'text': token, 'profile': raw,
                        'href': path.name + '#' + section[1], 'line': line})
    return results