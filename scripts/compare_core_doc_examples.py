#!/usr/bin/env python3
"""Record the authenticated historical/candidate comparison after reconstruction."""
import json
import re
from pathlib import Path

from link_gnatdoc_types import SECTION, require
from verify_core_enhancer import (validate_publication as validate, digest, record,
                                  HISTORICAL_SHA, EXAMPLE_CHANGES, UNSUMMARIZED)
from verify_core_examples import STYLESHEET
from core_verified_examples import compiler_destinations, staged_config, PUBLIC
from acquire_core_doc_v014 import ARCHIVE_SHA, ARTIFACT, RUN
from verify_core_enhancer import EXAMPLES_SHA
from core_doc_requalification import (PARAGRAPH, comment_text, paragraphs, requalification,
                                      prose_only, publication as requalified_publication,
                                      publication_added, depth_requalification,
                                      r1_requalification)

ROOT = Path(__file__).resolve().parent.parent
DEPTH_COUNTS = {'declaration_snippets': 1311, 'linked_local_types': 2776, 'linked_types': 2776,
                'public_packages': 203, 'unsupported_instances': UNSUMMARIZED}


def compare():
    """CORE-DOC-SOURCE-001-R1: historical gates are applied, unchanged, to the
    verified source-disabled equivalent of the schema-2 publication."""
    from verify_core_source_view import disabled_equivalent
    with disabled_equivalent(ROOT / '_site', ROOT) as (site, totals):
        compare_site(site)
    print('Historical comparisons applied to the verified source-disabled publication; '
          '{backlinks} source pages and the source stylesheet are the only additions'.format(**totals))


def compare_site(site):
    validate(site)
    historical = record('search-publication-inventory.json', HISTORICAL_SHA)
    directory = ROOT / 'obj/docs/historical'
    artifact = json.loads((directory / 'artifact.json').read_text())
    require(artifact['id'] == 13028630518 and
            artifact['workflow_run']['id'] == 41163519341 and
            artifact['digest'] == 'sha256:23d770643d04386fdc199b57e6a8ebd738a95963c253798f699c0e1ed1b98835',
            'historical artifact identity differs')
    require(digest((directory / 'publication.zip').read_bytes()) == artifact['digest'][7:],
            'historical archive digest differs')
    before = {p.relative_to(directory / 'publication').as_posix(): digest(p.read_bytes())
              for p in (directory / 'publication').rglob('*') if p.is_file()}
    require(before == historical, 'authenticated publication differs from reviewed baseline')
    after = {p.relative_to(site).as_posix(): digest(p.read_bytes())
             for p in site.rglob('*') if p.is_file()}
    changed = {name: {'before': before[name], 'after': after[name]}
               for name in sorted(before.keys() & after.keys()) if before[name] != after[name]}
    requalified = requalification()
    # VER-001R1 composed with the CORE-COMPAT-510-001-R1 reviewed delta.
    publication = requalified_publication()
    require(changed.keys() == EXAMPLE_CHANGES | publication.keys() and
            after.keys() - before.keys() == {STYLESHEET} | publication_added().keys()
            and not before.keys() - after.keys(), 'unexpected publication delta')
    for name, change in publication.items():
        # R1 guide pages are also historical example-adoption changes; their
        # frozen "before" is the v0.1.4 examples hash, checked in compare_v014,
        # exactly as verify_core_enhancer exempts EXAMPLE_CHANGES here.
        if name in EXAMPLE_CHANGES:
            continue
        require(changed[name] == {'before': change['before'], 'after': change['after']},
                'requalified publication delta differs from reviewed record: ' + name)
    prose = requalified_native_prose(directory / 'publication', site, requalified)
    result = {
        'historical_run': 41163519341, 'historical_artifact': artifact['id'],
        'historical_archive_sha256': artifact['digest'][7:],
        'baseline_files': len(before), 'candidate_files': len(after),
        'added': sorted(after.keys() - before.keys()), 'removed': [], 'changed': changed,
        'unchanged': {name: before[name] for name in sorted(before) if name not in changed},
        'requalified_native_prose': prose}
    (ROOT / 'obj/docs/examples-publication-comparison.json').write_text(
        json.dumps(result, sort_keys=True, indent=2) + '\n')
    print(f'Historical comparison: {len(before)} -> {len(after)} files; '
          f'{len(changed)} authorized changes; {len(result["unchanged"])} byte-identical resources')
    compare_v014(site)


def requalified_native_prose(previous_site, site, requalified):
    """Independent VER-001R1 and CORE-DEPTH-001-R1 check against authenticated history."""
    previous = json.loads((previous_site / 'api/presentation.json').read_bytes())['original_api_html']
    current = json.loads((site / 'api/presentation.json').read_bytes())['original_api_html']
    depth = depth_requalification()['native']
    require(previous.keys() <= current.keys() and
            {n: digest(current[n].encode()) for n in current.keys() - previous.keys()} == depth['added'],
            'pristine native page inventory changed outside requalification')
    result = {}
    for name, change in sorted(requalified['native'].items()):
        require(digest(previous[name].encode()) == change['before'],
                'authenticated pristine native identity differs: ' + name)
        if name in depth['changed']:
            require(depth['changed'][name]['before'] == change['after'], 'depth native chain differs: ' + name)
            continue
        require(digest(current[name].encode()) == change['after'],
                'requalified pristine native identity differs: ' + name)
        source = (ROOT / change['source']).read_text()
        result[name] = prose_only(previous[name], current[name], source, change['changed_paragraphs'])
    for name, change in sorted(depth['changed'].items()):
        require(digest(current[name].encode()) == change['after'], 'depth native identity differs: ' + name)
    result['depth'] = depth_sections(previous, current, depth['changed'])
    unchanged = previous.keys() - requalified['native'].keys() - depth['changed'].keys()
    require(all(previous[n] == current[n] for n in unchanged),
            'pristine native page changed outside requalification')
    return result


def native_sections(pages):
    """Every declaration section of a set of pristine pages, with its package."""
    result = {}
    for text in pages:
        package = re.search(r'<h1>([^<]+)</h1>', text)
        found = list(SECTION.finditer(text)) if package else []
        for match, end in zip(found, [m.start() for m in found[1:]] + [len(text)]):
            result[f'{package[1]}.{match[2]}#{match[1]}'] = text[match.start():end]
    return result


def depth_sections(previous, current, changed):
    """No historical declaration is lost; each keeps its anchor, heading and profile.

    Apart from the reviewed changed declarations, only paragraph text may
    differ, and then only as verbatim comment text of the current source.
    """
    reviewed = depth_requalification()['declarations']
    before = native_sections(previous[n] for n in changed)
    after = native_sections(current[n] for n in changed)
    added_pages = native_sections(current[n] for n in current.keys() - previous.keys())
    require(before.keys() <= after.keys() and
            sorted((after.keys() - before.keys()) | added_pages.keys()) == reviewed['added'],
            'depth native declaration additions or removals differ from review')
    prose = 0
    for name, text in before.items():
        if text == after[name] or name in reviewed['changed']:
            continue
        require(PARAGRAPH.sub('<p>', text) == PARAGRAPH.sub('<p>', after[name]),
                'historical declaration structure changed: ' + name)
        package = name.split('#')[0].rpartition('.')[0]
        comments = comment_text((ROOT / 'src' / (package.lower().replace('.', '-') + '.ads')).read_text())
        require(all(b in comments for a, b in zip(paragraphs(text), paragraphs(after[name])) if a != b),
                'historical declaration prose is not current source comment text: ' + name)
        prose += 1
    return {'retained': len(before), 'added': len(reviewed['added']),
            'reviewed_changes': len(reviewed['changed']), 'prose_only': prose}


def undo_depth(normalized, previous):
    """Remove exactly the reviewed CORE-DEPTH-001-R1 metadata delta."""
    record = depth_requalification()
    for field, table in (('source_sha256', 'sources'), ('original_api_html', 'native'),
                         ('output_sha256', 'publication')):
        values = normalized[field]
        for name, sha in record[table]['added'].items():
            value = values.pop(name)
            require((digest(value.encode()) if field == 'original_api_html' else value) == sha,
                    f'depth {field} addition differs: {name}')
        if field == 'output_sha256':
            continue  # The composed publication delta restores changed outputs.
        for name, change in record[table]['changed'].items():
            value = digest(values[name].encode()) if field == 'original_api_html' else values[name]
            require(value == change['after'], f'depth {field} change differs: {name}')
            values[name] = previous[field][name] if field == 'original_api_html' else change['before']
    for name, value in DEPTH_COUNTS.items():
        require(normalized['counts'][name] == value, 'depth publication count differs: ' + name)
        normalized['counts'][name] = previous['counts'][name]


def compare_v014(site):
    directory = ROOT / 'obj/docs/v014'
    require(digest((directory / 'publication.zip').read_bytes()) == ARCHIVE_SHA,
            'v0.1.4 authenticated archive changed')
    before = {p.relative_to(directory / 'publication').as_posix(): digest(p.read_bytes())
              for p in (directory / 'publication').rglob('*') if p.is_file()}
    require(before == record('examples-publication-inventory.json', EXAMPLES_SHA),
            'v0.1.4 authenticated publication changed')
    after = {p.relative_to(site).as_posix(): digest(p.read_bytes()) for p in site.rglob('*') if p.is_file()}
    changed = {name for name in before.keys() & after.keys() if before[name] != after[name]}
    requalified = requalification()
    publication = requalified_publication()
    added = publication_added()
    require(before.keys() | added.keys() == after.keys() and not before.keys() & added.keys() and
            all(after[name] == sha for name, sha in added.items()) and
            changed == {'index.html', 'api/presentation.json'} | publication.keys(),
            'unexpected v0.1.4 adoption publication delta')
    for name, change in publication.items():
        require((before[name], after[name]) == (change['before'], change['after']),
                'requalified v0.1.4 publication delta differs from reviewed record: ' + name)
    candidate = (site / 'index.html').read_text()
    for call in compiler_destinations(ROOT, site):
        anchor = f'<a class="ada-api-reference" href="api/{call["href"]}">{call["text"]}</a>'
        require(candidate.count(anchor) == 1, 'missing/duplicate authenticated homepage call')
        candidate = candidate.replace(anchor, call['text'])
    # CORE-COMPAT-510-001-R1: exactly the reviewed support-range sentence.
    landing = r1_requalification()['landing']
    require(candidate.count(landing['after']) == 1, 'R1 homepage support-range text missing')
    candidate = candidate.replace(landing['after'], landing['before'])
    require(candidate.encode() == (directory / 'publication/index.html').read_bytes(),
            'homepage differs beyond four authenticated call wrappers')
    previous = json.loads((directory / 'publication/api/presentation.json').read_bytes())
    current = json.loads((site / 'api/presentation.json').read_bytes())
    require(previous.keys() == current.keys(), 'unexpected presentation metadata fields')
    normalized = json.loads(json.dumps(current))
    normalized['enhancer_version'] = '0.1.4'
    normalized['source_sha256'] = {n.replace(PUBLIC + '/', 'src/', 1): v
                                   for n, v in current['source_sha256'].items()}
    undo_depth(normalized, previous)
    for name, change in requalified['sources'].items():
        require(normalized['source_sha256'][name] == change['after'], 'requalified source identity differs')
        normalized['source_sha256'][name] = change['before']
    require(normalized['source_sha256'] == previous['source_sha256'], 'public export identity drift')
    for name, change in requalified['native'].items():
        restored = name in depth_requalification()['native']['changed']
        require(digest(previous['original_api_html'][name].encode()) == change['before'] and
                (restored or digest(normalized['original_api_html'][name].encode()) == change['after']),
                'requalified original native page differs: ' + name)
        normalized['original_api_html'][name] = previous['original_api_html'][name]
    for name, change in publication.items():
        require((previous['output_sha256'][name], normalized['output_sha256'][name]) ==
                (change['before'], change['after']), 'requalified output hash differs: ' + name)
        normalized['output_sha256'][name] = previous['output_sha256'][name]
    require(current['theme_source']['config_sha256'] == digest(staged_config(ROOT)),
            'staged configuration identity differs')
    # The staged configuration differs by the reviewed [source_view] table only
    # (CORE-DOC-SOURCE-001-R1); its own hash is pinned in verify_core_enhancer.
    normalized['theme_source']['config_sha256'] = previous['theme_source']['config_sha256']
    normalized['output_sha256']['index.html'] = previous['output_sha256']['index.html']
    require(normalized == previous, 'unexplained presentation metadata delta')
    result = {'baseline_run': RUN, 'baseline_artifact': ARTIFACT, 'archive_sha256': ARCHIVE_SHA,
              'baseline_files': len(before), 'candidate_files': len(after),
              'changed': {n: {'before': before[n], 'after': after[n]} for n in sorted(changed)},
              'unchanged_files': len(before) - len(changed), 'added': sorted(added), 'removed': [],
              'requalified': sorted(publication),
              'homepage_change': 'Exactly four independently reconstructed call anchor wrappers',
              'metadata_changes': ['enhancer_version', 'public source path prefix',
                                   'staged configuration hash', 'homepage output hash']}
    (ROOT / 'obj/docs/v015-publication-comparison.json').write_text(json.dumps(result, indent=2) + '\n')
    print(f'v0.1.4 comparison: {len(before)} -> {len(after)} files; 2 adoption changes; {len(publication)} '
          f'CORE-DOC-VER-001R1 + CORE-COMPAT-510-001-R1 + CORE-DEPTH-001-R1 requalified changes; '
          f'{len(before) - len(changed)} byte-identical files')


if __name__ == '__main__':
    compare()
