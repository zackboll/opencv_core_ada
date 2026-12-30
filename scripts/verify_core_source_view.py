#!/usr/bin/env python3
"""CORE-DOC-SOURCE-001-R1 schema-2 source-view oracle. Never imports the enhancer.

Authority comes from original Ada bytes, the reviewed pristine native
acquisition, GNAT ALI cross-references and two pinned, reviewed records:

* docs/source-native-bodies-core-depth-001-r1.json -- the source/native
  authorization acquired with the official v0.1.11 sdist utility with source
  browsing disabled;
* docs/enhancer-qualification/source-view-core-depth-001-r1.json -- the
  reviewed destination/omission inventory and exact source-page hashes.

Neither api/presentation.json nor any other generated output can authorize a
source page, a destination, or a backlink. Every API-page insertion is
reconstructed exactly, removed, and the remaining bytes are then subject to the
unchanged pre-existing publication oracle.
"""
import argparse
import contextlib
import hashlib
import html
import json
import posixpath
import re
import shutil
import tempfile
import tomllib
from html.parser import HTMLParser
from pathlib import Path

from compare_gnatdoc_warnings import code_tokens
from link_gnatdoc_types import SECTION, Source, plain, sources, require
from highlight_gnatdoc_ada import strip_highlighting
from enhance_gnatdoc_instances import title

ROOT = Path(__file__).resolve().parent.parent
CONFIG_SOURCE = 'docs/gnatdoc-enhancer.toml'
# CORE-DEPTH-001-R1 successors. The CORE-DOC-SOURCE-001-R1 records stay frozen:
# docs/source-native-bodies.json (886c361d0ada962fee1cafa0f88d5e41ec7e54782b2ebe121c7f6135273e2f30)
# and PREDECESSOR_RECORD, whose every destination must still be published.
MANIFEST = 'docs/source-native-bodies-core-depth-001-r1.json'
MANIFEST_SHA = 'c5f9b28748373d1f99c9589d7f4acb6111f1c4ca6b37f0a4e2f50450bf96a583'
RECORD = 'docs/enhancer-qualification/source-view-core-depth-001-r1.json'
RECORD_SHA = 'ca9cf3f47e56a262b6df1001075dbf15dc02f868a15e38b220ab91859dd812b3'
PREDECESSOR_RECORD = 'docs/enhancer-qualification/source-view-core-doc-source-001.json'
PREDECESSOR_RECORD_SHA = '2de76b773f18938524e92b8829a120ea38cce37a4fb1a491ed79b234ae22575c'
# Reviewed public generic bodies that the released enhancer does not publish.
UNPUBLISHED_BODIES = {'opencv-core-channel_access.adb':
                      '23e6e643895660762af038a962b9d1ffc5f9e38116e2435a7758f3553f92163f'}
SOURCE_CSS = 'api/gnatdoc-source.css'
# Byte-identical to ada_gnatdoc_enhancer/assets/gnatdoc-source.css in the v0.1.11 wheel.
SOURCE_CSS_SHA = '2e4eb69bd23e1ea97e3877383dc7e75d701429006c25581a0e16a75041823fdc'
SOURCE_DIR = 'api/source/public'
STYLESHEET = '<link rel="stylesheet" href="gnatdoc-source.css">'
THEME = '<link rel="stylesheet" href="gnatdoc-theme.css">'
ALI_DIR = 'obj/development'
SOURCE_VIEW = {'schema_version': 2, 'mode': 'public-specifications-and-bodies',
               'native_manifest': MANIFEST, 'native_manifest_sha256': MANIFEST_SHA}
COUNTS = {'body_operation_links': 725, 'body_operation_omissions': 355,
          'body_pages': 167, 'source_links': 1506, 'source_pages': 203}
RESERVED = set('''abort abs abstract accept access aliased all and array at begin body
case constant declare delay delta digits do else elsif end entry exception exit for
function generic goto if in interface is limited loop mod new not null of or others
out overriding package parallel pragma private procedure protected raise range record
rem renames requeue return reverse select separate some subtype synchronized tagged
task terminate then type until use when while with xor'''.split())
TOKEN_CLASSES = {'keyword', 'comment', 'string', 'number', 'operator', 'attribute', 'character'}


def digest(payload):
    return hashlib.sha256(payload).hexdigest()


def pinned(root, name, expected):
    path = Path(root) / name
    require(path.is_file() and not path.is_symlink(), 'missing reviewed record: ' + name)
    payload = path.read_bytes()
    require(digest(payload) == expected, 'unreviewed or stale record: ' + name)
    return json.loads(payload)


def link(target, line, label):
    return (f'<a class="view-source" target="_top" href="source/public/{target}#L{line}">'
            f'{label}</a>')


def stem_of(key):
    return key.replace('.', '-')


def body_package(path):
    """(line, declared name) of the library package body.

    Bodies of nested packages may follow inside it, so the last "end" of the
    file must close the first body: a file never holds two library units.
    """
    code = [code_tokens(text) for text in path.read_text().splitlines()]
    found = [(i, m[1]) for i, text in enumerate(code, 1)
             for m in [re.match(r'\s*package\s+body\s+([\w.]+)\s+is\b', text, re.I)] if m]
    require(found, 'no package body: ' + path.name)
    closing = re.findall(r'^\s*end\s+([\w.]+)\s*;', '\n'.join(code), re.I | re.M)
    require(closing and closing[-1].casefold() == found[0][1].casefold(),
            'ambiguous package body: ' + path.name)
    return found[0]


def generic_template(src):
    """True for a generic library package.

    The released enhancer never publishes the body of a generic library
    package (docs/source-view.md, "Opt in separately to specification and body
    browsing"), so its callables have specification links only.
    """
    return re.search(r'\bgeneric\b.*?\bpackage\s+' + re.escape(title(src)) + r'\s+is\b',
                     src.code, re.I | re.S) is not None


def ali_bodies(root, stem, directory=ALI_DIR):
    """GNAT cross-reference body ('b') lines of each spec entity, keyed (spec line, name).

    The 'X n file' section of the spec lists each entity; a reference written
    'f|LbC' switches to file f, and subsequent bare references stay in it.
    """
    path = Path(root) / directory / (stem + '.ali')
    require(path.is_file(), 'missing GNAT ALI evidence: ' + path.name)
    data = path.read_text(errors='strict')
    # Dependency lines number the files. A cross-reference section exists only
    # for a file that declares entities, so a body may have none.
    files = {name: number for number, name in enumerate(re.findall(r'^D (\S+)', data, re.M), 1)}
    require(all(files.get(name) == int(number)
                for number, name in re.findall(r'^X (\d+) (\S+)$', data, re.M)),
            'inconsistent GNAT ALI file numbers: ' + path.name)
    body = files.get(stem + '.adb')
    result = {}
    for section in re.finditer(r'^X (\d+) ([^\n]+)\n(.*?)(?=^X |\Z)', data, re.M | re.S):
        if section[2] != stem + '.ads':
            continue
        for line in re.split(r'\n(?!\.)', section[3]):
            entity = re.match(r'^(\d+)[A-Za-z+*](\d+)[* ]?(\w+|"[^"\s]+")', line)
            if not entity:
                continue
            current = int(section[1])
            for ref in re.finditer(r'(?<!\S)(?:(\d+)\|)?(\d+)([a-z])(\d+)', line):
                if ref[1]:
                    current = int(ref[1])
                if current == body and ref[3] == 'b':
                    result.setdefault((int(entity[1]), entity[3].casefold()), set()).add(int(ref[2]))
    return result


def check_inputs(root, acquisition):
    """The pinned authorization must equal the current source and native inputs."""
    config = tomllib.loads((Path(root) / CONFIG_SOURCE).read_text())
    require(config.get('source_view') == SOURCE_VIEW, 'unapproved source_view configuration')
    require(config['presentation'].get('syntax_highlighting') is True, 'source highlighting disabled')
    manifest = pinned(root, MANIFEST, MANIFEST_SHA)
    require(set(manifest) == {'schema_version', 'mode', 'files', 'sources', 'bodies'} and
            manifest['schema_version'] == 2 and
            manifest['mode'] == 'public-specifications-and-bodies', 'unapproved authorization schema')
    require(manifest['files'] == acquisition['native_sha256'],
            'stale native authorization; reacquire and review docs/source-native-bodies.json')
    src = Path(root) / 'src'
    specs = {'public/' + p.name: {'package': title(source), 'sha256': digest(p.read_bytes())}
             for p, source in ((p, Source(p)) for p in sorted(src.glob('*.ads')))}
    require(len(specs) == 203 and manifest['sources'] == specs,
            'stale specification authorization; reacquire and review the source pin')
    bodies = {}
    for path in sorted(src.glob('*.adb')):
        require(not path.is_symlink() and (src / (path.stem + '.ads')).is_file(), 'unpaired body')
        if generic_template(Source(src / (path.stem + '.ads'))):
            require(UNPUBLISHED_BODIES.get(path.name) == digest(path.read_bytes()),
                    'unreviewed generic package body: ' + path.name)
            continue
        bodies['public/' + path.name] = {'package': body_package(path)[1],
                                         'sha256': digest(path.read_bytes())}
    require(len(bodies) == 167 and manifest['bodies'] == bodies,
            'stale body authorization; reacquire and review the source pin')
    return manifest


class SourcePage(HTMLParser):
    """Collect copied code text, line targets and every non-code link."""

    def __init__(self, data):
        super().__init__(convert_charrefs=True)
        self.code = False
        self.text, self.lines, self.links, self.tags = [], [], [], set()
        self.anchor = None
        self.feed(data)

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        self.tags.add(tag)
        require(tag not in {'script', 'iframe', 'object', 'embed', 'img', 'form'},
                'active or embedded content on a source page')
        require(not any(name.startswith('on') for name in attrs), 'event handler on a source page')
        if tag == 'code':
            self.code = True
        elif self.code and tag == 'span':
            kind = attrs.get('class', '')
            if kind == 'source-line':
                self.lines.append(attrs.get('id'))
            else:
                require(kind.removeprefix('ada-') in TOKEN_CLASSES, 'unknown source token class')
        elif self.code and tag == 'a':
            require(attrs.get('class') == 'source-line-number' and not attrs.get('target'),
                    'unexpected link inside copied code')
        elif tag == 'a':
            self.anchor = [attrs.get('href', ''), '']

    def handle_endtag(self, tag):
        if tag == 'code':
            self.code = False
        elif tag == 'a' and self.anchor is not None:
            self.links.append(tuple(self.anchor))
            self.anchor = None

    def handle_data(self, data):
        if self.anchor is not None:
            self.anchor[1] += data
        if self.code:
            self.text.append(data)


INSERTED = re.compile(
    r'(<h4 id=([^ >]+)>[^<]*</h4>|<h1>[^<]+</h1>)'
    r'<a class="view-source" target="_top" href="source/public/([^"#<>]+)#L([1-9][0-9]*)">'
    r'View specification</a>(?: <a class="view-source" target="_top" '
    r'href="source/public/([^"#<>]+)#L([1-9][0-9]*)">View body</a>)?')


def strip_api_page(text):
    """Remove only exact released insertion shapes; return (stripped, {anchor|None: link})."""
    found = {}

    def take(match):
        key = match[2]
        require(key not in found, 'duplicate source link for one declaration')
        found[key] = (match[3], int(match[4]), match[5], int(match[6]) if match[6] else None)
        return match[1]
    stripped = INSERTED.sub(take, text)
    require('view-source' not in stripped, 'unrecognized source link markup')
    require(stripped.count(THEME + STYLESHEET) == 1 and stripped.count(STYLESHEET) == 1,
            'source stylesheet missing, duplicated or misplaced')
    return stripped.replace(THEME + STYLESHEET, THEME, 1), found


def body_kind(lines, line, name):
    """Ordinary or expression-function completion starting at a body line."""
    header = re.sub(r'--[^\n]*', '', '\n'.join(lines[line - 1:line + 40]))
    require(re.match(r'\s*(?:overriding\s+)?(?:function|procedure)\s+' + re.escape(name) + r'(?!\w)',
                     header, re.I) is not None, 'body destination does not declare ' + name)
    follows = re.search(r'\bis\b\s*(\S)', first_statement(header) + ';', re.I)
    require(follows is not None, 'incomplete body destination: ' + name)
    return 'expression' if follows[1] == '(' else 'ordinary'


def first_statement(text):
    """Text up to the first ';' outside parentheses (comments already removed)."""
    depth = 0
    for index, char in enumerate(text):
        depth += (char == '(') - (char == ')')
        if char == ';' and depth == 0:
            return text[:index]
    return text


def omission(lines, body_lines, has_body, profile, generic=False):
    """Independent category for a callable without a released body destination."""
    if generic:
        require(len(body_lines) == 1, 'generic callable lacks one GNAT ALI body')
        return 'generic-package-body', []
    if not has_body:
        return 'no-package-body', []
    if re.search(r'\brenames\b', first_statement(profile), re.I):
        return 'specification-renaming', []
    require(body_lines, 'callable implementation absent from GNAT ALI evidence')
    if len(body_lines) == 1:
        header = re.sub(r'--[^\n]*', '', '\n'.join(lines[body_lines[0] - 1:body_lines[0] + 12]))
        if re.search(r'\brenames\b', first_statement(header), re.I):
            return 'implementation-renaming', []
    features = []
    if re.search(r'\baccess\s+(?:protected\s+)?(?:procedure|function)\b', profile, re.I):
        features.append('anonymous-access-to-subprogram-with-nested-profile')
    if re.search(r'\b\w+_(?:Vec\d|Matx\d+x\d+)\.(?:Vector|Matrix)\b', profile):
        features.append('type-mark-selected-through-generic-instance')
    if re.search(r':=\s*(?:16#|\d[\d_]*\.\d[\d_]*[eE])', profile):
        features.append('based-or-exponent-literal-default')
    if re.search(r':=\s*\(', profile):
        features.append('aggregate-default')
    if re.search(r'\b(?:Angle_Unit|Norm_Kind|Normalize_Kind|Border_Kind)\b\s*:=', profile):
        features.append('enumeration-default-of-non-owned-or-parent-type')
    return 'lexically-unmatched-profile', features or ['unclassified']


def shell(name, api_page, raw, navigation):
    """Exact page around <code>: the backlink derives from the pinned native page."""
    label = ('Complete implementation body, including private helpers.' if name.endswith('.adb')
             else 'Complete specification, including any private section.')
    back = posixpath.relpath('api/' + api_page, 'api/source/public')
    return ('<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8">'
            '<meta name="viewport" content="width=device-width, initial-scale=1">'
            '<title>' + html.escape(name + ' — OpenCV Core Ada') + '</title>'
            '<link rel="stylesheet" href="../../gnatdoc-source.css"></head>'
            '<body class="source-view"><h1>' + html.escape(name) + '</h1><p>' + label +
            ' SHA-256: <samp>' + digest(raw) + '</samp></p><p><a href="' + back +
            '">Back to API documentation</a></p>' + navigation +
            '<pre class="source-code"><code>'), '</code></pre></body></html>\n'


def correspondence(other, entries, reverse):
    """Reciprocal specification/body navigation reconstructed from verified pairs."""
    local, remote = ('body_line', 'line') if reverse else ('line', 'body_line')
    label = 'View specification' if reverse else 'View body'
    parts = ['<nav aria-label="Ada source correspondence"><p><a href="', other, '#L',
             str(entries[0][remote]), '">', label, '</a></p>']
    rest = sorted(entries[1:], key=lambda e: e[local])
    require(len({e[local] for e in rest}) == len(rest), 'duplicate correspondence line')
    if rest:
        parts.append('<details><summary>Corresponding operations</summary><ul>')
        for e in rest:
            parts += ['<li><a href="#L', str(e[local]), '">', html.escape(e['name']), ' (line ',
                      str(e[local]), ')</a> — <a href="', other, '#L', str(e[remote]), '">',
                      label, ' at line ', str(e[remote]), '</a></li>']
        parts.append('</ul></details>')
    return ''.join(parts) + '</nav>'


LINE = re.compile(r'<span class="source-line" id="L(\d+)"><a class="source-line-number" '
                  r'href="#L\1" aria-label="Line \1"></a>(.*?)</span>(?=<span class="source-line" id=|\Z)',
                  re.S)
TOKEN = re.compile(r'<span class="ada-([a-z]+)">([^<]*)</span>')
IDENTIFIER = re.compile(r"(?<!['\w])[A-Za-z]\w*")


def code_text(markup, raw, name):
    """Exact bytes and physical lines from the <code> body; validate token classes."""
    lines = raw.decode('utf-8').split('\n')
    expected = [line + '\n' for line in lines[:-1]] + ([lines[-1]] if lines[-1] else [])
    found = list(LINE.finditer(markup))
    require(''.join(m[0] for m in found) == markup, 'unexpected markup in source code: ' + name)
    require([int(m[1]) for m in found] == list(range(1, len(expected) + 1)),
            'physical line numbering changed: ' + name)
    for match, line in zip(found, expected):
        content = match[2]
        plain_text = TOKEN.sub('', content)
        require('<' not in plain_text and '>' not in plain_text, 'unexpected source markup: ' + name)
        for kind, text in TOKEN.findall(content):
            text = html.unescape(text)
            require(kind in TOKEN_CLASSES and text, 'unknown/empty source token: ' + name)
            require({'keyword': text.casefold() in RESERVED,
                     'comment': text.startswith('--'),
                     'string': len(text) >= 2 and text[0] == text[-1] == '"',
                     'character': re.fullmatch(r"'.'", text, re.S) is not None,
                     'number': re.match(r'\d', text) is not None,
                     'attribute': text.startswith("'"),
                     'operator': not re.search(r'\w', text)}[kind],
                    f'misclassified {kind} token {text!r}: {name}')
        for word in IDENTIFIER.findall(html.unescape(plain_text)):
            require(word.casefold() not in RESERVED, f'unhighlighted reserved word {word}: {name}')
        require(html.unescape(re.sub(r'<[^>]*>', '', content)) == line,
                f'source text differs at line {match[1]}: {name}')
    return len(expected)


def package_header_line(src):
    """Physical line of the 'package' token of the library unit (instances included)."""
    found = [i for i, line in enumerate(src.lines, 1)
             if re.match(r'\s*package\s+' + re.escape(title(src)) + r'\s+is\b',
                         re.sub(r'--.*', '', line), re.I)]
    require(len(found) == 1, 'library package header not unique: ' + title(src))
    return found[0]


def expected_entries(root, key, src, page_text, record_entry, ali, has_body):
    """Reconstruct one package's declaration destinations from independent evidence."""
    stem = stem_of(key)
    body_path = Path(root) / 'src' / (stem + '.adb')
    body_lines = body_path.read_text().splitlines() if has_body else []
    package_line = package_header_line(src)
    entries = [{'kind': 'package', 'name': title(src), 'anchor': None, 'line': package_line}]
    if has_body:
        line, declared = body_package(body_path)
        require(declared.casefold() == key, 'body declares another package: ' + body_path.name)
        entries[0].update(body_source='public/' + stem + '.adb', body_line=line)
    reviewed = {e['anchor']: e for e in record_entry['declarations']}
    require(len(reviewed) == len(record_entry['declarations']), 'duplicate reviewed anchor')
    unlinked, omissions = [], []
    for section in SECTION.finditer(page_text):
        snippet = plain(strip_highlighting(section[3]))
        declaration = src.match(snippet)
        kind = snippet.split(None, 1)[0].casefold()
        # An operator without a reviewed destination is listed as unlinked; one
        # with a destination is verified below like every other callable.
        if (declaration['scope'].startswith('generic ') or kind not in (
                'type', 'subtype', 'function', 'procedure') or
                declaration['name'].startswith('"') and section[1] not in reviewed):
            unlinked.append({'anchor': section[1], 'name': declaration['name'],
                             'reason': unlinked_reason(declaration, kind)})
            continue
        entry = {'kind': kind, 'name': title(src) + '.' + declaration['name'],
                 'anchor': section[1], 'line': declaration['start']}
        review = reviewed.get(section[1])
        require(review is not None and review['line'] == declaration['start'],
                'declaration missing from reviewed source-view record')
        if kind in ('function', 'procedure'):
            require(set(review) in ({'anchor', 'line', 'body_line', 'body_kind'},
                                    {'anchor', 'line', 'body_omission', 'category', 'features'}),
                    'malformed reviewed callable entry')
            evidence = sorted(ali.get((declaration['start'], declaration['name'].casefold()), ()))
            if 'body_line' in review:
                require(has_body and review['body_line'] in evidence,
                        f'body destination not verified by GNAT ALI: {entry["name"]}')
                require(body_kind(body_lines, review['body_line'], declaration['name']) == review['body_kind'],
                        f'body form differs from review: {entry["name"]}')
                entry.update(body_source='public/' + stem + '.adb', body_line=review['body_line'])
            else:
                profile = ' '.join(re.sub(r'--[^\n]*', '', '\n'.join(
                    src.lines[declaration['start'] - 1:declaration['end']])).split())
                category, features = omission(body_lines, evidence, has_body, profile,
                                              generic_template(src))
                require((category, features) == (review['category'], review['features']),
                        f'omission category differs from review: {entry["name"]}')
                entry['body_omission'] = review['body_omission']
                omissions.append(entry['name'])
        else:
            require(set(review) == {'anchor', 'line'}, 'type with a body destination')
        entries.append(entry)
    require(len(entries) - 1 == len(reviewed), 'reviewed record lists unknown declarations')
    require(unlinked == record_entry['unlinked'], 'declarations without destinations changed')
    entries[1:] = sorted(entries[1:], key=lambda e: e['line'])
    expressions = sum(1 for e in record_entry['declarations'] if e.get('body_kind') == 'expression')
    return entries, len(unlinked), omissions, expressions


def check_source_page(site, name, raw, api_page, navigation, reviewed_sha):
    """One published source page: exact shell, backlink, navigation, text and lines."""
    path = site / SOURCE_DIR / (name + '.html')
    require(path.is_file() and not path.is_symlink(), 'missing source page: ' + name)
    page = path.read_bytes()
    text = page.decode('utf-8')
    head, tail = shell('public/' + name, api_page, raw, navigation)
    require(text.startswith(head) and text.endswith(tail),
            'source page shell, backlink or navigation changed: ' + name)
    lines = code_text(text[len(head):-len(tail)], raw, name)
    parsed = SourcePage(text)
    require(''.join(parsed.text).encode('utf-8') == raw, 'copied code differs from source: ' + name)
    back = [href for href, label in parsed.links if label == 'Back to API documentation']
    require(back == [posixpath.relpath('api/' + api_page, 'api/source/public')],
            'missing or wrong API backlink: ' + name)
    require(all(not href.startswith(('/', '//')) and ':' not in href.split('#')[0]
                for href, _ in parsed.links), 'non-relative source navigation: ' + name)
    # Supplementary to reconstruction: the reviewed bytes of the exact page.
    require(digest(page) == reviewed_sha, 'source page differs from reviewed bytes: ' + name)
    return lines


def check_package(site, root, key, src, api_page, manifest, record, totals):
    """Verify one package's API insertions and source pages; return records and stripped page."""
    stem = stem_of(key)
    spec_raw = (root / 'src' / (stem + '.ads')).read_bytes()
    body_file = (root / 'src' / (stem + '.adb')).is_file()
    has_body = body_file and not generic_template(src)
    original = manifest['original_api_html']['api/' + api_page]
    ali = ali_bodies(root, stem) if body_file else {}
    entries, unlinked, omissions, expressions = expected_entries(
        root, key, src, original, record['packages'][key], ali, has_body)
    stripped, links = strip_api_page((site / 'api' / api_page).read_text())
    require(links == {e['anchor']: (stem + '.ads.html', e['line'],
                                    stem + '.adb.html' if 'body_line' in e else None,
                                    e.get('body_line')) for e in entries},
            'API source links differ from independently verified destinations: ' + key)
    paired = [e for e in entries if 'body_line' in e]
    spec_nav = correspondence(stem + '.adb.html', paired, False) if has_body else ''
    spec_lines = check_source_page(site, stem + '.ads', spec_raw, api_page, spec_nav,
                                   record['pages'][stem + '.ads'])
    require(all(1 <= e['line'] <= spec_lines for e in entries), 'specification line out of range')
    pages = [SOURCE_DIR + '/' + stem + '.ads.html']
    totals['specifications'] += 1
    totals['backlinks'] += 1
    totals['spec_destinations'] += len(entries) - 1
    totals['unlinked'] += unlinked
    totals['omissions'] += len(omissions)
    spec_record = {'lines': spec_lines, 'package': title(src), 'page': pages[0],
                   'sha256': digest(spec_raw), 'source': 'public/' + stem + '.ads',
                   'declarations': entries}
    body_record = None
    if has_body:
        body_raw = (root / 'src' / (stem + '.adb')).read_bytes()
        body_nav = correspondence(stem + '.ads.html', paired, True)
        body_lines = check_source_page(site, stem + '.adb', body_raw, api_page, body_nav,
                                       record['pages'][stem + '.adb'])
        require(all(1 <= e['body_line'] <= body_lines for e in paired), 'body line out of range')
        pages.append(SOURCE_DIR + '/' + stem + '.adb.html')
        totals['bodies'] += 1
        totals['backlinks'] += 1
        totals['reciprocal_pages'] += 2
        totals['body_destinations'] += len(paired) - 1
        totals['expression_bodies'] += expressions
        body_record = {'lines': body_lines, 'package': title(src), 'page': pages[1],
                       'sha256': digest(body_raw), 'source': 'public/' + stem + '.adb',
                       'specification': pages[0]}
    return spec_record, body_record, pages, stripped


def preserved(old, new):
    """Every previously qualified destination and omission survives; lines may move."""
    def state(entry):
        return {name: value for name, value in entry.items() if name not in ('line', 'body_line')} | {
            'body': 'body_line' in entry}
    require(old['packages'].keys() <= new['packages'].keys() and old['pages'].keys() <= new['pages'].keys(),
            'previously qualified package or source page removed')
    for key, package in old['packages'].items():
        current = {entry['anchor']: entry for entry in new['packages'][key]['declarations']}
        for entry in package['declarations']:
            require(entry['anchor'] in current and state(entry) == state(current[entry['anchor']]),
                    f'previously qualified destination changed: {key}#{entry["anchor"]}')
        require(package['unlinked'] == new['packages'][key]['unlinked'],
                'previously unlinked declarations changed: ' + key)


def validate(site, root=ROOT):
    """Verify every schema-2 addition; return (stripped API pages, added files, totals)."""
    from core_doc_requalification import generic as requalified_generic
    site, root = Path(site), Path(root)
    check_inputs(root, requalified_generic(root))
    record = pinned(root, RECORD, RECORD_SHA)
    require(set(record) == {'schema_version', 'task', 'enhancer', 'packages', 'pages', 'totals'} and
            record['task'] == 'CORE-DEPTH-001-R1', 'unapproved source-view record')
    preserved(pinned(root, PREDECESSOR_RECORD, PREDECESSOR_RECORD_SHA), record)
    src = sources(root / 'src')
    manifest = json.loads((site / 'api/presentation.json').read_text())
    native = {re.search(r'<h1>([^<]+)</h1>', text)[1].casefold(): name.removeprefix('api/')
              for name, text in manifest['original_api_html'].items() if name != 'api/index.html'}
    require(native.keys() == src.keys() == record['packages'].keys(), 'source/native package inventory')
    totals = dict.fromkeys(record['totals'], 0)
    files, bodies, added, stripped = [], [], {SOURCE_CSS}, {}
    # Records are ordered by case-folded package name. Title order differs for
    # Float8_E4M3FN_Access and Float8_E4M3FNUZ_Access ('N' < '_' < 'n').
    for key in sorted(src):
        spec, body, pages, text = check_package(site, root, key, src[key], native[key],
                                                manifest, record, totals)
        files.append(spec)
        if body:
            bodies.append(body)
        added.update(pages)
        stripped['api/' + native[key]] = text
    require(totals == record['totals'], 'source-view coverage differs from reviewed totals')
    require(digest((site / SOURCE_CSS).read_bytes()) == SOURCE_CSS_SHA, 'unreviewed source stylesheet')
    actual = {p.relative_to(site).as_posix() for p in (site / 'api/source').rglob('*') if p.is_file()}
    require(actual | {SOURCE_CSS} == added and
            not any(p.is_symlink() for p in (site / 'api/source').rglob('*')),
            'unauthorized or missing source publication file')
    require(manifest.get('source_view') == {
        'schema_version': 2, 'mode': SOURCE_VIEW['mode'], 'native_evidence': SOURCE_VIEW,
        'files': files, 'bodies': bodies}, 'presentation source_view record differs')
    require(manifest['counts'] == {**manifest['counts'], **COUNTS} and
            (totals['body_destinations'], totals['omissions']) ==
            (COUNTS['body_operation_links'], COUNTS['body_operation_omissions']),
            'presentation source counts differ from independent totals')
    published = {p.relative_to(site).as_posix() for p in site.rglob('*') if p.is_file()}
    require(manifest['output_sha256'] == {
        name: digest((site / name).read_bytes())
        for name in published - {'api/presentation.json', 'api/gnatdoc.css'}},
        'presentation output inventory/hash mismatch')
    return stripped, added, totals


@contextlib.contextmanager
def disabled_equivalent(site, root=ROOT):
    """Verify every addition, then yield the exact source-disabled publication.

    Only independently reconstructed source links, the source stylesheet
    reference, source files and the source-only metadata are removed; the
    unchanged pre-existing oracle must then accept every remaining byte.
    """
    site = Path(site)
    stripped, added, totals = validate(site, root)
    with tempfile.TemporaryDirectory() as temp:
        copy = Path(temp) / 'site'
        shutil.copytree(site, copy, symlinks=True)
        shutil.rmtree(copy / 'api/source')
        (copy / SOURCE_CSS).unlink()
        for name, text in stripped.items():
            (copy / name).write_text(text)
        manifest = json.loads((site / 'api/presentation.json').read_text())
        del manifest['source_view']
        for name in COUNTS:
            del manifest['counts'][name]
        manifest['output_sha256'] = {name: digest((copy / name).read_bytes())
                                     for name in manifest['output_sha256'] if name not in added}
        (copy / 'api/presentation.json').write_text(json.dumps(manifest, indent=2, sort_keys=True) + '\n')
        yield copy, totals


ENHANCER = {'version': '0.1.11', 'tag_object': 'bc043f2ed428f44983b2f39e8b21890abdc289f9',
            'commit': 'fab97ae8fa546f82cdf2fe3b0e4b59b89f1b0c8e',
            'tree': '5df2841f4abdf8242dfcd07dc9835862c367c69b',
            'wheel_sha256': 'ebe60b3edc7caa1491f58411847633c28dfe8649cb04e271646239f6241d1f1b'}


def acquire(site, root=ROOT):
    """Draft the reviewed record from a candidate; every body line must be ALI-verified.

    Used only for deliberate requalification. The output carries no authority
    until a reviewer pins its SHA-256 in RECORD_SHA; validate() then
    reconstructs every page and destination independently of it.
    """
    from core_doc_requalification import generic as requalified_generic
    site, root = Path(site), Path(root)
    check_inputs(root, requalified_generic(root))
    src = sources(root / 'src')
    manifest = json.loads((site / 'api/presentation.json').read_text())
    released = {f['package'].casefold(): {e['anchor']: e for e in f['declarations']}
                for f in manifest['source_view']['files']}
    packages, pages = {}, {}
    for name, text in sorted(manifest['original_api_html'].items()):
        if name == 'api/index.html':
            continue
        key = re.search(r'<h1>([^<]+)</h1>', text)[1].casefold()
        stem = stem_of(key)
        generic = generic_template(src[key])
        body_file = (root / 'src' / (stem + '.adb')).is_file()
        has_body = body_file and not generic
        ali = ali_bodies(root, stem) if body_file else {}
        body_lines = (root / 'src' / (stem + '.adb')).read_text().splitlines() if has_body else []
        declarations, unlinked = [], []
        for section in SECTION.finditer(text):
            snippet = plain(strip_highlighting(section[3]))
            declaration = src[key].match(snippet)
            kind = snippet.split(None, 1)[0].casefold()
            entry = released[key].get(section[1])
            if entry is None:
                unlinked.append({'anchor': section[1], 'name': declaration['name'],
                                 'reason': unlinked_reason(declaration, kind)})
                continue
            require(entry['line'] == declaration['start'], 'released specification line differs')
            review = {'anchor': section[1], 'line': declaration['start']}
            if kind in ('function', 'procedure'):
                evidence = sorted(ali.get((declaration['start'], declaration['name'].casefold()), ()))
                if 'body_line' in entry:
                    require(entry['body_line'] in evidence, 'released body line not in GNAT ALI')
                    review.update(body_line=entry['body_line'],
                                  body_kind=body_kind(body_lines, entry['body_line'], declaration['name']))
                else:
                    profile = ' '.join(re.sub(r'--[^\n]*', '', '\n'.join(
                        src[key].lines[declaration['start'] - 1:declaration['end']])).split())
                    category, features = omission(body_lines, evidence, has_body, profile, generic)
                    review.update(body_omission=entry['body_omission'], category=category,
                                  features=features)
            declarations.append(review)
        packages[key] = {'declarations': declarations, 'unlinked': unlinked}
        for extension in ('ads', 'adb'):
            page = site / SOURCE_DIR / f'{stem}.{extension}.html'
            if page.is_file():
                pages[f'{stem}.{extension}'] = digest(page.read_bytes())
    callables = [d for p in packages.values() for d in p['declarations'] if 'line' in d]
    totals = {'specifications': len(packages), 'bodies': sum(k.endswith('.adb') for k in pages),
              'backlinks': len(pages), 'spec_destinations': len(callables),
              'body_destinations': sum('body_line' in d for d in callables),
              'expression_bodies': sum(d.get('body_kind') == 'expression' for d in callables),
              'omissions': sum('body_omission' in d for d in callables),
              'unlinked': sum(len(p['unlinked']) for p in packages.values()),
              'reciprocal_pages': 2 * sum(k.endswith('.adb') for k in pages)}
    return {'schema_version': 1, 'task': 'CORE-DEPTH-001-R1', 'enhancer': ENHANCER,
            'packages': dict(sorted(packages.items())), 'pages': dict(sorted(pages.items())),
            'totals': totals}


def unlinked_reason(declaration, kind):
    if declaration['scope'].startswith('generic '):
        return 'generic-formal'
    if declaration['name'].startswith('"'):
        return 'operator-function'
    return 'exception-declaration' if 'exception' in declaration['signature'].casefold() \
        else 'other-declaration'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('site', type=Path)
    parser.add_argument('--acquire', type=Path,
                        help='draft a reviewed record for requalification (grants no authority)')
    args = parser.parse_args()
    if args.acquire:
        args.acquire.write_text(json.dumps(acquire(args.site), indent=2, sort_keys=True) + '\n')
        print(f'Drafted {args.acquire}: {digest(args.acquire.read_bytes())}; review before pinning')
        return
    totals = validate(args.site)[2]
    print('Core source view: {specifications} specifications; {bodies} bodies; {backlinks} API '
          'backlinks; {spec_destinations} specification and {body_destinations} body destinations '
          '({expression_bodies} expression functions); {omissions} categorized body omissions; '
          '{unlinked} native declarations without source destinations'.format(**totals))


if __name__ == '__main__':
    main()
