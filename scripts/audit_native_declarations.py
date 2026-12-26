#!/usr/bin/env python3
"""Reconcile pristine GNATdoc declarations with Ada source and GNAT ALI evidence.

Read-only diagnostic for requalification. It pins nothing, authorizes nothing
and never reads enhancer output, so it also works on a branch whose publication
is still blocked. Run it after GNATdoc and a library build:

    python3 scripts/audit_native_declarations.py [--root CHECKOUT] [--json FILE]

Every native declaration must match exactly one public source declaration of
its own package, and every public source declaration must be documented. The
exit status is 1 if either fails.
"""
import argparse
import html
import json
import re
from collections import Counter
from pathlib import Path

from link_gnatdoc_types import CrossReferenceError, native_page, sources
from verify_core_source_view import ALI_DIR, ali_bodies

ROOT = Path(__file__).resolve().parent.parent


def kind_of(declaration, raw):
    """Classify by declaration form, independently of GNATdoc's own headings."""
    if declaration['scope'].startswith('generic '):
        word = raw.split(None, 1)[0].lower()
        return {'with': 'formal package', 'type': 'formal type', 'function': 'formal subprogram',
                'procedure': 'formal subprogram'}.get(word, 'formal object')
    word = raw.split(None, 1)[0].lower()
    if word in ('type', 'subtype'):
        return 'type'
    if word in ('function', 'procedure'):
        return 'operator' if declaration['name'].startswith('"') else 'callable'
    return 'instance' if word == 'package' else 'object or exception'


def direct(source):
    """Declarations that need their own native section: no components or literals."""
    for d in source.declarations:
        scope = d['scope'].lower()
        if scope.startswith('generic '):
            yield d
        elif scope == source.package + '.' + d['name'].lower() and not (
                re.match(r'package\s', d['signature'], re.I) and ' is new ' not in d['signature']):
            yield d


def audit(root, ali_dir=ALI_DIR):
    source_map = sources(root / 'src')
    pages, problems = {}, []
    for path in sorted((root / 'obj/docs/native/api').glob('*.html')):
        try:
            result = native_page(path, source_map, pages)
        except CrossReferenceError as error:
            problems.append(str(error))
            continue
        if result is None:
            continue
        key, _, matches, _ = result
        source, rows = source_map[key], []
        stem = source.path.stem
        has_body = source.path.with_suffix('.adb').is_file()
        bodies = ali_bodies(root, stem, ali_dir) if has_body else {}
        required = {(d['start'], d['column']): d for d in direct(source)}
        for location, (section, raw, declaration) in matches.items():
            if location not in required:
                problems.append(f'unexpected native declaration: {declaration["scope"]} '
                                f'({source.path.name}:{location[0]}:{location[1]})')
                continue
            row = {'name': declaration['name'], 'anchor': section[1],
                   'kind': kind_of(declaration, html.unescape(raw)), 'line': declaration['start']}
            if row['kind'] in ('callable', 'operator'):
                row['body_lines'] = sorted(bodies.get(
                    (declaration['start'], declaration['name'].casefold()), ()))
            rows.append(row)
        for location, d in required.items():
            if location not in matches:
                problems.append(f'undocumented public declaration: {d["scope"]} (line {d["start"]})')
        pages[key] = {'title': source.title, 'nested': source.package != source.library,
                      'instance': source.instance, 'specification': source.path.name,
                      'body': stem + '.adb' if has_body else None, 'declarations': rows}
    problems += [f'public package without a native page: {source_map[key].title}'
                 for key in sorted(source_map.keys() - pages.keys())]
    rows = [row for page in pages.values() for row in page['declarations']]
    callables = [row for row in rows if 'body_lines' in row]
    summary = {
        'packages': len(pages), 'nested_packages': sum(p['nested'] for p in pages.values()),
        'instances': sum(p['instance'] for p in pages.values()),
        'specifications': len({p['specification'] for p in pages.values()}),
        'bodies': len({p['body'] for p in pages.values()} - {None}),
        'declarations': len(rows), 'kinds': dict(sorted(Counter(r['kind'] for r in rows).items())),
        'specification_correspondence': len(rows),
        'body_correspondence': sum(len(r['body_lines']) == 1 for r in callables),
        'callables_without_unique_body': sum(len(r['body_lines']) != 1 for r in callables),
        'problems': len(problems)}
    return {'schema_version': 1, 'summary': summary, 'problems': problems,
            'packages': dict(sorted(pages.items()))}


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--json', type=Path)
    args = parser.parse_args()
    report = audit(args.root.resolve())
    if args.json:
        args.json.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    for problem in report['problems']:
        print('problem:', problem)
    print(json.dumps(report['summary'], indent=2))
    raise SystemExit(bool(report['problems']))


if __name__ == '__main__':
    main()
