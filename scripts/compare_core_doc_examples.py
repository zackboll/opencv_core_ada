#!/usr/bin/env python3
"""Record the authenticated historical/candidate comparison after reconstruction."""
import json
from pathlib import Path

from link_gnatdoc_types import require
from verify_core_enhancer import (validate_publication as validate, digest, record,
                                  HISTORICAL_SHA, EXAMPLE_CHANGES)
from verify_core_examples import STYLESHEET
from core_verified_examples import compiler_destinations, staged_config, PUBLIC
from acquire_core_doc_v014 import ARCHIVE_SHA, ARTIFACT, RUN
from verify_core_enhancer import EXAMPLES_SHA
from core_doc_requalification import (requalification, prose_only,
                                      r1_publication as requalified_publication,
                                      r1_requalification, addition, without_addition,
                                      TENSORS, TENSOR_SPEC, API_INDEX, SEARCH_INDEX)

ROOT = Path(__file__).resolve().parent.parent
# Publication accounting of the added package, checked in total by validate.
ADDED_COUNTS = {'declaration_snippets': 8, 'linked_local_types': 11, 'linked_types': 11,
                'public_packages': 1}


def compare():
    """CORE-DOC-SOURCE-001-R1: historical gates are applied, unchanged, to the
    verified source-disabled equivalent of the schema-2 publication."""
    from verify_core_source_view import disabled_equivalent
    with disabled_equivalent(ROOT / '_site', ROOT) as (site, totals):
        validate(site)
        remove_addition(site)
        compare_site(site)
    print('Historical comparisons applied to the verified source-disabled publication without '
          f'{TENSORS}; that package, its entries in two files, '
          '{backlinks} source pages and the source stylesheet are the only additions'.format(**totals))


def remove_addition(site):
    """CORE-TENSOR-001-R1: turn a validated disposable copy into its predecessor.

    without_addition requires the historical hash of every file it changes.
    The unchanged historical gates then apply to every remaining byte.
    """
    delta = addition(ROOT)
    path = site / 'api/presentation.json'
    data = json.loads(path.read_bytes())
    (site / delta['page']).unlink()
    del data['original_api_html'][delta['page']], data['output_sha256'][delta['page']]
    del data['source_sha256'][PUBLIC + '/' + Path(TENSOR_SPEC).name]
    data['original_api_html'][API_INDEX] = without_addition(
        API_INDEX, data['original_api_html'][API_INDEX].encode(), delta, native=True).decode()
    for name in (API_INDEX, SEARCH_INDEX):
        payload = without_addition(name, (site / name).read_bytes(), delta)
        (site / name).write_bytes(payload)
        data['output_sha256'][name] = digest(payload)
    for name, count in ADDED_COUNTS.items():
        data['counts'][name] -= count
    path.write_text(json.dumps(data, indent=2, sort_keys=True, ensure_ascii=False) + '\n')


def compare_site(site):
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
            after.keys() - before.keys() == {STYLESHEET}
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
    """Independent CORE-DOC-VER-001R1 check against authenticated pristine history."""
    previous = json.loads((previous_site / 'api/presentation.json').read_bytes())['original_api_html']
    current = json.loads((site / 'api/presentation.json').read_bytes())['original_api_html']
    result = {}
    for name, change in sorted(requalified['native'].items()):
        require(digest(previous[name].encode()) == change['before'] and
                digest(current[name].encode()) == change['after'],
                'requalified pristine native identity differs: ' + name)
        source = (ROOT / change['source']).read_text()
        result[name] = prose_only(previous[name], current[name], source, change['changed_paragraphs'])
    unchanged = previous.keys() - requalified['native'].keys()
    require(previous.keys() == current.keys() and all(previous[n] == current[n] for n in unchanged),
            'pristine native page changed outside requalification')
    return result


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
    require(before.keys() == after.keys() and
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
    for name, change in requalified['sources'].items():
        require(normalized['source_sha256'][name] == change['after'], 'requalified source identity differs')
        normalized['source_sha256'][name] = change['before']
    require(normalized['source_sha256'] == previous['source_sha256'], 'public export identity drift')
    for name, change in requalified['native'].items():
        require(digest(previous['original_api_html'][name].encode()) == change['before'] and
                digest(normalized['original_api_html'][name].encode()) == change['after'],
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
              'unchanged_files': len(before) - len(changed), 'added': [], 'removed': [],
              'requalified': sorted(publication),
              'homepage_change': 'Exactly four independently reconstructed call anchor wrappers',
              'metadata_changes': ['enhancer_version', 'public source path prefix',
                                   'staged configuration hash', 'homepage output hash']}
    (ROOT / 'obj/docs/v015-publication-comparison.json').write_text(json.dumps(result, indent=2) + '\n')
    print(f'v0.1.4 comparison: 210 files; 2 adoption changes; {len(publication)} '
          f'CORE-DOC-VER-001R1 + CORE-COMPAT-510-001-R1 requalified changes; '
          f'{len(before) - len(changed)} byte-identical files')


if __name__ == '__main__':
    compare()
