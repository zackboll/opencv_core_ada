#!/usr/bin/env python3
"""Conservative, source-backed cross-references for pinned GNATdoc HTML.

Only type-mark positions are candidates. Native targets are discovered, never
computed. Source declarations establish scope, order, shadowing and imports;
the HTML alone cannot establish Ada visibility. No third-party dependencies.
"""

import argparse
import copy
import hashlib
import html
import json
import re
from collections import Counter
from pathlib import Path

from compare_gnatdoc_warnings import declaration_index, code_tokens, WarningComparisonError


class CrossReferenceError(ValueError):
    """The pinned input or an integrity invariant was violated."""


IDENT = r"[A-Za-z][A-Za-z0-9_]*"
NAME = IDENT + r"(?:\." + IDENT + r")*"
# CORE-DOC-SOURCE-001-R1: tolerate only the exact released schema-2 source
# links between a native heading and its snippet (non-capturing, so group
# numbers are unchanged). verify_core_source_view reconstructs every such link
# from independent evidence and removes it before the publication oracle runs.
SOURCE_LINKS = (
    r'(?:<a class="view-source" target="_top" href="source/public/[^"<>#]+\.html#L[1-9][0-9]*">'
    r'View specification</a>(?: <a class="view-source" target="_top" '
    r'href="source/public/[^"<>#]+\.html#L[1-9][0-9]*">View body</a>)?)?')
SECTION = re.compile(
    r"<h4 id=([^ >]+)>([^<]+)</h4>" + SOURCE_LINKS +
    r"<pre class=ada-code-snippet><code>(.*?)</code></pre>", re.S)
LINK = re.compile(
    r'<a class="type-reference" href="([^"<>]+)" '
    r'data-type="([A-Za-z0-9_.]+)">([^<>]+)</a>')
TOKEN = re.compile(
    r'--[^\n]*|"(?:[^"\n]|"")*"|' + NAME +
    r"|:=|=>|\.\.|<>|\d[\w.]*|[^\s]", re.I)
MODIFIERS = {"aliased", "in", "out", "not", "null", "access", "constant"}
# A formal package parameter, "with package P is new G (...);", declares no
# package of its compilation unit. A generic actual part has no semicolon.
FORMAL_PACKAGE = re.compile(
    r'\bwith\s+package\s+(' + IDENT + r')\s+is\s+new\s+' + NAME +
    r'(?:\s*\([^;]*\))?\s*;', re.I)
STANDARD = {
    "integer", "natural", "positive", "boolean", "float", "long_float",
    "long_long_float", "character", "wide_character", "wide_wide_character",
    "string", "wide_string", "wide_wide_string", "duration"}


def require(condition, message):
    if not condition:
        raise CrossReferenceError(message)


def tokens(text):
    return [(m.group().lower(), m.start(), m.end()) for m in TOKEN.finditer(text)
            if not m.group().startswith(('--', '"'))]


def words(text):
    return [t[0] for t in tokens(text)]


def plain(raw):
    """Remove only our exact markup; reject other or malformed snippet tags."""
    stripped = LINK.sub(lambda m: m[3], raw)
    require('<' not in stripped,
            "unexpected/nested/malformed HTML in Ada snippet")
    return stripped


def decoded_offsets(raw):
    """Keep byte-for-byte entity spelling when wrapping decoded token spans."""
    text, starts, ends = [], [], []
    for match in re.finditer(r"&(?:#[0-9]+|#x[0-9a-fA-F]+|[A-Za-z0-9]+);|.", raw, re.S):
        for char in html.unescape(match.group()):
            text.append(char)
            starts.append(match.start())
            ends.append(match.end())
    return ''.join(text), starts, ends


def unit_code(lines):
    """Code without comments, literals or formal package parameters.

    Formal packages are blanked in place, preserving offsets, and their names
    are returned so that lookup can still treat them as generic formals.
    """
    code = '\n'.join(code_tokens(line) for line in lines)
    names = {m[1].lower() for m in FORMAL_PACKAGE.finditer(code)}
    return FORMAL_PACKAGE.sub(lambda m: re.sub(r'[^\n]', ' ', m[0]), code), names


PACKAGE_LINE = re.compile(r'\s*(?:private\s+)?package\s+(' + NAME + r')\s+is\b(?!\s*new\b)', re.I)


def package_units(code):
    """Every package specification of one file: the library unit, then nested ones.

    `code` has comments, literals and formal packages blanked. Lines are
    1-based. `start` includes a nested generic formal part; `private` is the
    unit's own private part, never that of a package nested in it. Packages
    inside a private part are not public. Instances declare no unit here.
    """
    lines = code.split('\n')
    found, stack, generic = [], [], None
    for number, line in enumerate(lines, 1):
        text = line.strip().lower()
        joined = line + ' ' + ' '.join(lines[number:number + 2])
        header = PACKAGE_LINE.match(line) or (
            PACKAGE_LINE.match(joined) if re.match(r'\s*package\b', line, re.I) else None)
        if header and not PACKAGE_LINE.match(joined):
            header = None  # "is" ends this line and "new" starts the next.
        if text == 'generic':
            generic = number
        elif header:
            unit = {'name': header[1], 'header': number, 'private': None, 'end': None,
                    'start': generic or number, 'parent': stack[-1] if stack else None}
            unit['public'] = not stack or (stack[-1]['public'] and stack[-1]['private'] is None)
            unit['qualified'] = (stack[-1]['qualified'] + '.' if stack else '') + header[1]
            found.append(unit)
            stack.append(unit)
        elif stack and text == 'private':
            stack[-1]['private'] = stack[-1]['private'] or number
        elif stack and (end := re.match(r'end(?:\s+(' + NAME + r'))?\s*;', text)):
            if end[1] in (None, stack[-1]['name'].lower()):
                stack.pop()['end'] = number
        if re.match(r'(?:package|procedure|function)\b', text):
            generic = None
    require(not stack, 'unclosed package specification')
    return found


def abbreviated_enumeration(source):
    """Words GNATdoc 26 prints for an enumeration of more than ten literals.

    Its snippet keeps the first eight literals and the last one, with a single
    ellipsis between them. Every other declaration is returned unchanged.
    """
    literals, commas = source[4:-2:2], source[5:-2:2]
    if (source[:1] != ['type'] or source[2:4] != ['is', '('] or source[-2:] != [')', ';'] or
            len(literals) <= 10 or len(commas) != len(literals) - 1 or set(commas) != {','}):
        return source
    return source[:20] + ['…', ','] + source[-3:]


class Source:
    """One public package specification: a library unit or a nested package.

    `nested` holds the public packages declared inside a library unit; each has
    its own native GNATdoc page and only its own declarations.
    """

    def __init__(self, path):
        self.lines = path.read_text(encoding="utf-8").splitlines()
        self.code, formal_packages = unit_code(self.lines)
        package = re.search(r"\bpackage\s+(" + NAME + r")\s+is\b", self.code, re.I)
        require(package is not None, f"no library package in {path}")
        self.title = package[1]
        self.package = self.title.lower()
        self.path, self.library, self.nested = path, self.package, []
        self.instance = bool(re.match(r"\s+new\b", self.code[package.end():], re.I))
        self.imports = set()
        # Only context-clause withs establish external qualified visibility.
        # Formal subprograms ("with function ...") follow the word generic.
        context = re.split(r'\bgeneric\b', self.code[:package.start()], flags=re.I)[0]
        for match in re.finditer(r"(?:^|(?<=;))\s*with\s+([^;]+);", context, re.I):
            self.imports.update(n.strip().lower() for n in match[1].split(','))
        self.uses = set()
        for match in re.finditer(r"\buse\s+(?!type\b|all\b)(" + NAME +
                                 r"(?:\s*,\s*" + NAME + r")*)\s*;", self.code, re.I):
            self.uses.update(n.strip().lower() for n in match[1].split(','))
        # Nested packages, renamings, local use clauses and task/protected
        # scopes require a fuller resolver. Do not infer their visibility.
        self.supported = not re.search(
            r"\brenames\b|\b(task|protected)\b", self.code, re.I)
        self.supported &= len(re.findall(r'\bpackage\s+' + NAME + r'\s+is\b',
                                         self.code, re.I)) == 1
        self.supported &= not re.search(r'\buse\s+(?!type\b|all\b)' + NAME,
                                        self.code[package.end():], re.I)
        units = [] if self.instance else package_units(self.code)
        require(self.instance or units and units[0]['name'] == self.title,
                f'library package is not the first package of {path.name}')
        indexed = {} if self.instance else declaration_index(self.lines)
        declarations = [d for values in indexed.values() for d in values]
        self._own(declarations, units, units[0] if units else None, formal_packages)
        for unit in units[1:]:
            if unit['public']:
                self.nested.append(self._nested(declarations, units, unit))

    def _nested(self, declarations, units, unit):
        """The view of one nested package; type visibility stays unresolved."""
        view = copy.copy(self)
        view.title = unit['qualified']
        view.package, view.supported, view.nested = view.title.lower(), False, []
        view._own(declarations, units, unit, ())
        return view

    def _own(self, declarations, units, unit, formal_packages):
        """Keep the public declarations whose innermost package is this one."""
        def innermost(line):
            # A nested package's own header is declared by its parent.
            return next((u if u['header'] != line or u is units[0] else u['parent']
                         for u in reversed(units) if u['start'] <= line <= u['end']), units[0])

        self.declarations = [d for d in declarations if innermost(d['start']) is unit and
                             (unit['private'] is None or d['start'] < unit['private'])]
        # The warning index reports generic formal types both while scanning
        # the header and while attaching formals. Deduplicate identical source
        # locations, not distinct declarations or HTML identities.
        self.declarations = list({(d['start'], d['column'], d['scope'], d['signature']): d
                                  for d in self.declarations}.values())
        self.members = {}
        self.formals = set(formal_packages)
        for d in self.declarations:
            scope = d['scope'].lower()
            if scope.startswith('generic '):
                self.formals.add(d['name'].lower())
            elif scope.rpartition('.')[0] == self.package:
                self.members.setdefault(d['name'].lower(), []).append(d)
            elif scope.startswith(self.package + '.'):
                # Enumeration literals are package-visible. Conservatively
                # also treat deeper component names as blockers; never infer
                # a parent type through a possible source-level shadow.
                self.members.setdefault(d['name'].lower(), []).append(d)

    def match(self, raw):
        text = html.unescape(raw)
        profile = words(text)
        require(profile, "empty Ada declaration")
        # words() drops string literals, and with them operator designators.
        # Compare those by name: "+" and "-" may have the same profile.
        operator = re.match(r'\s*function\s+("[^"]+")', text, re.I)
        named = (operator[1].lower() if operator else profile[1]
                 if len(profile) > 1 and profile[0] in {'type', 'subtype', 'function', 'procedure'}
                 else None)
        matches = []
        for d in self.declarations:
            if named is not None and d['name'].lower() != named:
                continue
            source = words('\n'.join(self.lines[d['start'] - 1:d['end']]))
            # GNATdoc prints a subprogram's profile only: no "with" of a formal,
            # no overriding indicator, renaming, aspect or final semicolon.
            for prefix in (['with'], ['not', 'overriding'], ['overriding']):
                if source[:len(prefix)] == prefix and source[len(prefix):len(prefix) + 1] in (
                        ['function'], ['procedure']):
                    source = source[len(prefix):]
            if '…' in profile:
                source = abbreviated_enumeration(source)
            # Other profiles are emitted intact, including record bodies.
            remainder = source[len(profile):]
            complete = not remainder or (
                profile[0] in {'function', 'procedure'} and
                remainder[0] in {';', 'with', 'is', 'renames'})
            if source[:len(profile)] == profile and complete:
                matches.append(d)
        require(len(matches) == 1, f"source profile not unique in {self.package}: {raw[:100]}")
        return matches[0]


def sources(root):
    """Every public package GNATdoc gives a page: library units and nested packages."""
    result = {}
    for path in sorted(root.glob('*.ads')):
        library = Source(path)
        for source in (library, *library.nested):
            require(source.package not in result, "duplicate source package")
            result[source.package] = source
    return result


def native_page(path, source_map, pages):
    """Validate one page before publishing any of its matches or type targets."""
    from highlight_gnatdoc_ada import strip_highlighting

    text = path.read_text(encoding="utf-8")
    if path.name == 'index.html':
        require(not re.search(r'</?(?:h1|h4|pre|code)\b', text, re.I),
                'unexpected package or declaration in index.html')
        return None
    headings = re.findall(r"<h1>(" + NAME + r")</h1>", text)
    require(len(headings) == 1 and len(re.findall(r'</?h1\b', text, re.I)) == 2,
            f"unexpected package heading: {path.name}")
    package = headings[0].lower()
    require('internal' not in package.split('.'), f"internal package published: {package}")
    require(package in source_map and package not in pages,
            f"unknown/duplicate public package: {package} ({path.name})")

    sections = list(SECTION.finditer(text))
    # A changed wrapper must not make an extra declaration invisible. Plain
    # <pre><code> examples in GNATdoc prose are not declaration snippets.
    prose = SECTION.sub('', text)
    prose = re.sub(r'<pre><code>[^<]*</code></pre>', '', prose)
    require(len(sections) == text.count('<pre class=ada-code-snippet>') and
            not re.search(r'</?(?:h4|pre|code)\b', prose, re.I),
            f"unexpected snippet structure: {package} ({path.name})")
    ids = set()
    for value in re.findall(r'''\bid\s*=\s*("[^"]*"|'[^']*'|[^\s>]+)''', text, re.I):
        anchor = html.unescape(value.strip('"\''))
        require(anchor not in ids, f"duplicate native anchor: {package}#{anchor}")
        ids.add(anchor)

    source = source_map[package]
    documented, targets = {}, {}
    for section in sections:
        require(re.fullmatch(r'[A-Za-z0-9_-]+', section[1]),
                f'invalid native anchor: {package}.{section[2]}#{section[1]}')
        try:
            raw = plain(strip_highlighting(section[3]))
            declaration = source.match(raw)
        except CrossReferenceError as error:
            raise CrossReferenceError(f'{package}.{section[2]}#{section[1]}: {error}') from error
        require(declaration['name'].lower() == html.unescape(section[2]).lower(),
                f"heading/declaration mismatch: {package}.{section[2]} "
                f"declares {declaration['name']}")
        type_header = re.match(r"\s*(type|subtype)\s+(" + IDENT + r")\b",
                               html.unescape(raw), re.I)
        if type_header and not declaration['scope'].startswith('generic '):
            require(type_header[2].lower() == section[2].lower(),
                    f"type heading/profile mismatch: {package}.{section[2]}")
            identity = package + '.' + type_header[2].lower()
            require(identity not in targets, f"conflicting type identity: {identity}")
            targets[identity] = (path.name, section[1])
        # Package-local: overloads have distinct defining source positions.
        location = declaration['start'], declaration['column']
        require(location not in documented,
                f"one declaration for two native sections: {package}.{section[2]} "
                f"({source.path.name}:{location[0]}:{location[1]})")
        documented[location] = (section, raw, declaration)
    return package, text, documented, targets


def pages_and_targets(api, source_map):
    pages, targets = {}, {}
    for path in sorted(api.glob('*.html')):
        result = native_page(path, source_map, pages)
        if result is None:
            continue
        package, text, matches, local = result
        pages[package] = (path, text, [section for section, _, _ in matches.values()])
        targets.update(local)
    return pages, targets


def type_positions(text, formal=False):
    """Recognize type marks, not arbitrary identifiers or expressions.

    Colon profiles (including nested access-to-subprogram profiles), return
    profiles, array component definitions, subtype bases and derived bases.
    Constraints/defaults/attributes are never scanned as type references.
    `formal` marks a declaration of the generic formal part, where an object
    "Name : Mark;" without mode, default or constraint also has a type mark.
    """
    ts = tokens(text)
    ws = [t[0] for t in ts]
    require(bool(ws), "missing declaration")
    depth = 0
    for word in ws:
        depth += (word == '(') - (word == ')')
        require(depth >= 0, "unbalanced Ada profile")
    require(depth == 0, "unbalanced Ada profile")
    if (formal and len(ws) == 4 and re.fullmatch(IDENT, ws[0]) and ws[1] == ':' and
            re.fullmatch(NAME, ws[2]) and ws[3] == ';'):
        return [ts[2]]
    if ws[0] not in {'function', 'procedure', 'type', 'subtype'}:
        return []
    positions = set()
    for i, word in enumerate(ws):
        candidate = word in {':', 'return'}
        if ws[0] in {'type', 'subtype'}:
            candidate |= word == 'of' and 'array' in ws[:i]
            candidate |= word == 'is' and ws[0] == 'subtype'
            candidate |= word == 'new' and i > 1 and ws[i - 1] == 'is'
            candidate |= word == 'is' and ws[0] == 'type' and ws[i + 1:i + 2] == ['access']
        if not candidate:
            continue
        j = i + 1
        while j < len(ws) and ws[j] in MODIFIERS:
            j += 1
        if j < len(ws) and re.fullmatch(NAME, ws[j]) and ws[j] not in {
                'procedure', 'function', 'array', 'record', 'range', 'digits', 'delta'}:
            positions.add(j)
    return [ts[i] for i in sorted(positions)]


def instance_targets(api, source_root, source_map, pages, targets):
    """Verify explanatory destinations independently before using any of them.

    Import lazily: the summary enhancer uses native discovery, never this
    additional target set. Its complete reconstruction checks metadata, source
    actuals, template declarations, original introductions and section anchors.
    """
    if not (api / 'generic-instances.json').exists():
        return
    from enhance_gnatdoc_instances import (process as check_instances,
                                           qualified_instances, SUMMARY_ANCHOR,
                                           VECTORS)
    instances, _ = check_instances(api, source_root, check=True)
    baseline = qualified_instances()
    for package, instance in instances.items():
        if package not in baseline:
            continue
        require(instance == baseline[package],
                f'generic instance source association mismatch: {package}')
        member = 'vector' if instance[0] == VECTORS else 'matrix'
        require(instance[0] + '.' + member in targets,
                f'missing verified template member: {package}.{member}')
        path, text, _ = pages[package]
        require(text.count('id="' + SUMMARY_ANCHOR + '"') == 1,
                f'missing/duplicate instance summary anchor: {package}')
        targets[package + '.' + member] = (path.name, SUMMARY_ANCHOR)


def resolve(name, package, declaration, source_map, targets):
    source = source_map[package]
    if not source.supported or name in source.formals:
        return None, 'unsupported'
    # Parameters/discriminants may hide outer declarations in nested profiles.
    full = '\n'.join(source.lines[declaration['start'] - 1:declaration['end']])
    parameter_names = set()
    for match in re.finditer(r'\b(' + IDENT + r'(?:\s*,\s*' + IDENT + r')*)\s*:(?!=)', full):
        parameter_names.update(n.strip().lower() for n in match[1].split(','))
    if name.split('.')[0] in parameter_names:
        return None, 'unsupported'
    scopes = []
    scope = package
    while scope:
        scopes.append(scope)
        scope = scope.rpartition('.')[0]
    if '.' in name:
        for scope in scopes:
            if scope not in source_map or not source_map[scope].supported:
                return None, 'unsupported'
            if scope in source_map and (
                    name.split('.')[0] in source_map[scope].formals or
                    any(d['start'] < declaration['start'] or scope != package
                        for d in source_map[scope].members.get(name.split('.')[0], []))):
                return None, 'unsupported'
        owner = name.rpartition('.')[0]
        # Selected instance names may use the package's directly visible short
        # name. Resolve in lexical ancestor order and demand the exact with;
        # a suffix match never establishes visibility. A nearer namesake blocks
        # outer candidates even if it is not an approved instance.
        if '.' not in owner:
            for scope in scopes:
                candidate = scope + '.' + name
                candidate_owner = scope + '.' + owner
                if candidate_owner in source_map and candidate_owner in source.imports:
                    return ((candidate, 'linked') if source_map[candidate_owner].instance
                            and candidate in targets
                            else (None, 'unsupported'))
        if owner not in scopes and owner not in source.imports:
            return None, 'unsupported'
        return (name, 'linked') if name in targets else (None, 'unsupported')
    for scope in scopes:
        if scope not in source_map:
            return None, 'unsupported'
        parent = source_map[scope]
        if not parent.supported:
            return None, 'unsupported'
        if name in parent.formals:
            return None, 'unsupported'
        members = [d for d in parent.members.get(name, [])
                   if scope != package or d['start'] < declaration['start']]
        # Non-type declarations also block lookup into enclosing scopes.
        if members:
            identity = scope + '.' + name
            if len(members) == 1 and identity in targets:
                return identity, 'linked'
            return None, 'ambiguous'
    if name in STANDARD:
        return None, 'unsupported'
    candidates = []
    for owner in sorted(source.uses):
        if (owner not in source.imports or owner not in source_map or
                not source_map[owner].supported):
            return None, 'unsupported'
        if name in source_map[owner].members or name in source_map[owner].formals:
            candidates.append(owner + '.' + name)
    if len(candidates) == 1 and candidates[0] in targets:
        return candidates[0], 'linked'
    return None, 'ambiguous' if candidates else 'unsupported'


def render(raw, package, declaration, source_map, targets, filename, counts, families):
    text, starts, ends = decoded_offsets(raw)
    inserts = []
    formal = declaration['scope'].startswith('generic ')
    for name, start, end in type_positions(text, formal):
        identity, status = resolve(name, package, declaration, source_map, targets)
        counts[status] += 1
        if not identity:
            continue
        target_file, anchor = targets[identity]
        href = ('' if target_file == filename else target_file) + '#' + anchor
        label = raw[starts[start]:ends[end - 1]]
        inserts.append((starts[start], ends[end - 1],
                        f'<a class="type-reference" href="{href}" '
                        f'data-type="{identity}">{label}</a>'))
        families[identity.rsplit('.', 1)[1]] += 1
    result = raw
    for start, end, markup in reversed(inserts):
        result = result[:start] + markup + result[end:]
    require(plain(result) == raw, "Ada text preservation failure")
    return result


def outside_hash(text):
    return hashlib.sha256(SECTION.sub(lambda m: m[0].replace(m[3], '', 1), text)
                          .encode('utf-8')).hexdigest()


def process(api, source_root, check=False, minimum_links=0, minimum_pages=0,
            highlight=False):
    from highlight_gnatdoc_ada import highlight as color, strip_highlighting
    api = api.resolve()
    require(api.name == 'api', "cross-references must operate in a generated api directory")
    source_map = sources(source_root)
    pages, targets = pages_and_targets(api, source_map)
    instance_targets(api, source_root, source_map, pages, targets)
    manifest_path = api / 'type-crossrefs.json'
    existing = manifest_path.exists()
    require(existing or not check, "missing cross-reference integrity manifest")
    manifest = json.loads(manifest_path.read_text()) if existing else {
        'version': 1, 'pages': {}}
    require(manifest.get('version') == 1, "unexpected cross-reference manifest version")
    colored = manifest.get('highlighting', 0)
    require(colored in (0, 1), "unexpected highlighting contract version")
    require(not highlight or existing, "highlighting requires qualified type links")
    if existing:
        require(set(manifest['pages']) == set(pages), "manifest package coverage mismatch")
    require(set(pages) == set(source_map), "public source/page coverage mismatch")
    counts, families, changed = Counter(), Counter(), {}
    snippets = enhanced = 0
    for package, (path, text, sections) in sorted(pages.items()):
        entry = manifest['pages'].get(package)
        if existing:
            require(entry['file'] == path.name and entry['outside'] == outside_hash(text),
                    f"non-snippet HTML changed: {package}")
            require(len(entry['snippets']) == len(sections), "snippet count changed")
        else:
            require('type-reference' not in text, "linked HTML lacks integrity manifest")
            entry = {'file': path.name, 'outside': outside_hash(text), 'snippets': []}
            manifest['pages'][package] = entry
        replacements = []
        before = counts['linked']
        for i, section in enumerate(sections):
            snippets += 1
            raw = entry['snippets'][i] if existing else section[3]
            current = strip_highlighting(section[3]) if colored else section[3]
            require(plain(current) == raw, "original Ada declaration text changed")
            declaration = source_map[package].match(raw)
            expected = render(raw, package, declaration, source_map, targets,
                              path.name, counts, families)
            if existing:
                require(section[3] == (color(expected) if colored else expected),
                        f"type identity/destination/markup mismatch: {package}.{section[2]}")
            else:
                entry['snippets'].append(raw)
            if colored or highlight:
                expected = color(expected)
            replacements.append((section.start(3), section.end(3), expected))
        enhanced += counts['linked'] > before
        result = text
        for start, end, replacement in reversed(replacements):
            result = result[:start] + replacement + result[end:]
        require(outside_hash(result) == entry['outside'], "HTML outside snippets changed")
        if result != text:
            changed[path] = result
    require(counts['linked'] >= minimum_links and enhanced >= minimum_pages,
            f"insufficient safe coverage: {counts['linked']} links on {enhanced} pages")
    # All input and output integrity checks complete before any site writes.
    if not check and (not existing or (highlight and not colored)):
        if highlight:
            manifest['highlighting'] = 1
        for path, result in changed.items():
            path.write_text(result, encoding="utf-8")
        manifest_path.write_text(json.dumps(manifest, sort_keys=True, indent=2) + '\n',
                                 encoding="utf-8")
    print('Type cross-references:')
    for label, value in (
            ('Public package pages inspected', len(pages)),
            ('Declaration snippets inspected', snippets),
            ('Resolved type links', counts['linked']),
            ('Package pages enhanced', enhanced),
            ('Ambiguous references skipped', counts['ambiguous']),
            ('Unsupported references skipped', counts['unsupported']),
            ('Invalid targets', 0), ('Structural errors', 0)):
        print(f'  {label}: {value}')
    print('  Links by type family: ' + ', '.join(f'{k}={v}' for k, v in sorted(families.items())))
    if colored or highlight:
        print(f'  Highlighted snippets verified: {snippets}; Ada text/markup errors: 0')
    return counts, enhanced


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('api', type=Path)
    parser.add_argument('--sources', type=Path,
                        default=Path(__file__).resolve().parent.parent / 'src')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    try:
        process(args.api, args.sources, args.check, minimum_links=500, minimum_pages=100)
    except (CrossReferenceError, ValueError, KeyError, WarningComparisonError) as error:
        raise SystemExit(f'error: type cross-references: {error}') from error


if __name__ == '__main__':
    main()