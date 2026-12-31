"""CORE-DOC-SOURCE-001-R1 source-navigation regression and mutation tests.

Every mutation that a consumer could plausibly ship -- including ones that
rehash api/presentation.json -- must be rejected by the independent oracle.
"""
import contextlib
import io
import json
import re
import shutil
import tempfile
import unittest
from pathlib import Path

import verify_core_source_view as view
from link_gnatdoc_types import CrossReferenceError
from verify_core_enhancer import validate as validate_publication, digest

ROOT = Path(__file__).resolve().parent.parent
SITE = ROOT / '_site'
SOURCE = SITE / view.SOURCE_DIR


def built():
    return (SITE / 'api/presentation.json').is_file() and SOURCE.is_dir()


@unittest.skipUnless(built(), 'run sh scripts/generate_docs.sh first')
class SourceView(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.site = Path(self.temp.name) / 'site'
        shutil.copytree(SITE, self.site)

    def check(self):
        with contextlib.redirect_stdout(io.StringIO()):
            return view.validate(self.site)

    def rejected(self, name, mutate, *, rehash=True):
        path = self.site / name
        original = path.read_text()
        changed = mutate(original)
        self.assertNotEqual(changed, original, 'mutation must change published markup')
        path.write_text(changed)
        if rehash:
            manifest = self.site / 'api/presentation.json'
            data = json.loads(manifest.read_text())
            if name in data['output_sha256']:
                data['output_sha256'][name] = digest(path.read_bytes())
            manifest.write_text(json.dumps(data, indent=2, sort_keys=True) + '\n')
        with self.assertRaises((CrossReferenceError, ValueError, KeyError, OSError)):
            self.check()
        path.write_text(original)

    def core_page(self):
        data = json.loads((self.site / 'api/presentation.json').read_text())
        return next(n for n, t in data['original_api_html'].items() if '<h1>OpenCV.Core</h1>' in t)

    # Positive regression -------------------------------------------------
    def test_complete_reconstruction_and_coverage(self):
        totals = self.check()[2]
        self.assertEqual(totals['specifications'], 203)
        self.assertEqual(totals['bodies'], 167)
        self.assertEqual(totals['backlinks'], 370)
        self.assertEqual(totals['spec_destinations'], 1303)
        self.assertEqual(totals['unlinked'], 8)
        self.assertEqual(totals['body_destinations'], 725)
        self.assertEqual(totals['omissions'], 355)

    def test_record_order_is_case_folded_and_exact(self):
        manifest = self.site / 'api/presentation.json'
        data = json.loads(manifest.read_text())
        files = data['source_view']['files']
        names = [f['package'] for f in files]
        self.assertEqual(names, sorted(names, key=str.casefold))
        first = names.index('OpenCV.Core.Float8_E4M3FN_Access')
        self.assertEqual(names[first + 1], 'OpenCV.Core.Float8_E4M3FNUZ_Access')
        files[first], files[first + 1] = files[first + 1], files[first]
        manifest.write_text(json.dumps(data, indent=2, sort_keys=True) + '\n')
        with self.assertRaisesRegex(CrossReferenceError, 'source_view record differs'):
            self.check()

    def test_every_source_page_returns_to_its_package(self):
        data = json.loads((self.site / 'api/presentation.json').read_text())
        pages = {re.search(r'<h1>([^<]+)</h1>', t)[1]: n.removeprefix('api/')
                 for n, t in data['original_api_html'].items() if n != 'api/index.html'}
        count = 0
        for record in data['source_view']['files'] + data['source_view']['bodies']:
            text = (self.site / record['page']).read_text()
            self.assertIn(f'<a href="../../{pages[record["package"]]}">Back to API documentation</a>', text)
            count += 1
        self.assertEqual(count, 370)

    def test_both_body_forms_and_reciprocal_navigation(self):
        core = (SOURCE / 'opencv-core.adb.html').read_text()
        spec = (SOURCE / 'opencv-core.ads.html').read_text()
        # Clone (Mat) is an ordinary body; Create (Size) is an expression function.
        api = (self.site / self.core_page()).read_text()
        self.assertIn('href="source/public/opencv-core.adb.html#L2982">View body</a>', api)
        self.assertIn('href="source/public/opencv-core.adb.html#L540">View body</a>', api)
        self.assertIn('<a href="opencv-core.ads.html#L1269">View specification at line 1269</a>', core)
        self.assertIn('<a href="opencv-core.adb.html#L2982">View body at line 2982</a>', spec)

    def test_physical_lines_are_bookmarkable(self):
        raw = (ROOT / 'src/opencv-core.adb').read_bytes()
        text = (SOURCE / 'opencv-core.adb.html').read_text()
        lines = raw.count(b'\n') + (not raw.endswith(b'\n'))
        self.assertIn(f'id="L{lines}"', text)
        self.assertNotIn(f'id="L{lines + 1}"', text)

    def test_internal_dependencies_and_tests_not_published(self):
        published = {p.name for p in SOURCE.iterdir()}
        self.assertFalse(any('internal' in n for n in published))
        self.assertEqual({p.relative_to(self.site / 'api/source').parts[0]
                          for p in (self.site / 'api/source').rglob('*')}, {'public'})
        self.assertFalse(any(n.startswith(('test', 'opencv_core_config')) for n in published))

    def test_no_script_or_external_resource_on_source_pages(self):
        for page in SOURCE.iterdir():
            text = page.read_text()
            self.assertNotIn('<script', text)
            self.assertIsNone(re.search(r'(?:href|src)="(?:https?:)?//', text), page.name)

    # Mutations of published source pages --------------------------------
    def test_missing_backlink_rejected(self):
        self.rejected(view.SOURCE_DIR + '/opencv-core.ads.html',
                      lambda t: re.sub(r'<p><a href="[^"]+">Back to API documentation</a></p>', '', t))

    def test_backlink_to_wrong_existing_package_rejected(self):
        other = self.core_page().removeprefix('api/')
        self.rejected(view.SOURCE_DIR + '/opencv-core-uint8_access.adb.html',
                      lambda t: re.sub(r'href="\.\./\.\./[0-9a-f]{64}\.html">Back',
                                       f'href="../../{other}">Back', t))

    def test_absolute_or_hosted_backlink_rejected(self):
        self.rejected(view.SOURCE_DIR + '/opencv.ads.html',
                      lambda t: t.replace('href="../../', 'href="/opencv_core_ada/api/', 1))

    def test_bodyless_specification_backlink_required(self):
        self.rejected(view.SOURCE_DIR + '/opencv-core-vectors.ads.html',
                      lambda t: t.replace('Back to API documentation', 'API', 1))

    def test_altered_source_text_rejected(self):
        self.rejected(view.SOURCE_DIR + '/opencv-core.adb.html',
                      lambda t: t.replace('Validate', 'Va1idate', 1))

    def test_shifted_physical_line_rejected(self):
        self.rejected(view.SOURCE_DIR + '/opencv-core.ads.html',
                      lambda t: t.replace('id="L2"', 'id="L3"', 1))

    def test_dropped_highlighting_rejected(self):
        self.rejected(view.SOURCE_DIR + '/opencv-core.ads.html',
                      lambda t: re.sub(r'<span class="ada-keyword">(package)</span>', r'\1', t, count=1))

    def test_misclassified_token_rejected(self):
        self.rejected(view.SOURCE_DIR + '/opencv-core.ads.html',
                      lambda t: t.replace('<span class="ada-keyword">package</span>',
                                          '<span class="ada-string">package</span>', 1))

    def test_injected_script_rejected(self):
        self.rejected(view.SOURCE_DIR + '/opencv.ads.html',
                      lambda t: t.replace('</h1>', '</h1><script>alert(1)</script>', 1))

    def test_wrong_reciprocal_line_rejected(self):
        self.rejected(view.SOURCE_DIR + '/opencv-core.adb.html',
                      lambda t: t.replace('opencv-core.ads.html#L1269', 'opencv-core.ads.html#L1270'))

    def test_unauthorized_source_page_rejected(self):
        path = SOURCE.parent / 'internal' / 'opencv-internal-c_api.ads.html'
        target = self.site / path.relative_to(SITE)
        target.parent.mkdir(parents=True)
        target.write_text('<!DOCTYPE html>')
        with self.assertRaises(ValueError):
            self.check()

    def test_missing_body_page_rejected(self):
        (self.site / view.SOURCE_DIR / 'opencv-core-sparse.adb.html').unlink()
        with self.assertRaises((ValueError, OSError)):
            self.check()

    def test_symlinked_source_page_rejected(self):
        page = self.site / view.SOURCE_DIR / 'opencv.ads.html'
        page.unlink()
        page.symlink_to(self.site / view.SOURCE_DIR / 'opencv-core.ads.html')
        with self.assertRaises(ValueError):
            self.check()

    # Mutations of API-page source links -----------------------------------
    def test_wrong_existing_body_line_rejected(self):
        self.rejected(self.core_page(), lambda t: t.replace('opencv-core.adb.html#L2982',
                                                            'opencv-core.adb.html#L2332', 1))

    def test_swapped_overload_specification_rejected(self):
        self.rejected(self.core_page(), lambda t: t.replace('opencv-core.ads.html#L1269',
                                                            'opencv-core.ads.html#L539', 1))

    def test_fabricated_body_link_rejected(self):
        # Make_Scalar is a specification expression function with no .adb.
        page = next(n for n, t in json.loads((self.site / 'api/presentation.json').read_text())
                    ['original_api_html'].items() if '<h1>OpenCV</h1>' in t)
        self.rejected(page, lambda t: re.sub(
            r'(opencv\.ads\.html#L193">View specification</a>)',
            r'\1 <a class="view-source" target="_top" href="source/public/opencv.adb.html#L1">View body</a>', t))

    def test_removed_body_link_rejected(self):
        self.rejected(self.core_page(), lambda t: re.sub(
            r' <a class="view-source" target="_top" href="source/public/opencv-core\.adb\.html#L2982">View body</a>',
            '', t))

    def test_missing_source_stylesheet_reference_rejected(self):
        self.rejected(self.core_page(),
                      lambda t: t.replace('<link rel="stylesheet" href="gnatdoc-source.css">', ''))

    def test_rehashed_source_stylesheet_rejected(self):
        self.rejected('api/gnatdoc-source.css', lambda t: t + '\n.source-view{display:none}\n')

    def test_source_stylesheet_is_official_wheel_bytes(self):
        import zipfile
        wheel = ROOT / '.doc-tools/enhancer-release/ada_gnatdoc_enhancer-0.1.11-py3-none-any.whl'
        if not wheel.is_file():
            self.skipTest('run sh scripts/install_doc_enhancer.sh first')
        with zipfile.ZipFile(wheel) as archive:
            css = archive.read('ada_gnatdoc_enhancer/assets/gnatdoc-source.css')
        self.assertEqual(digest(css), view.SOURCE_CSS_SHA)
        self.assertEqual(css, (self.site / view.SOURCE_CSS).read_bytes())

    # Metadata cannot authorize --------------------------------------------
    def test_forged_presentation_destinations_rejected(self):
        path = self.site / 'api/presentation.json'
        data = json.loads(path.read_text())
        entry = next(e for f in data['source_view']['files'] for e in f['declarations'] if 'body_line' in e
                     and e['anchor'])
        entry['body_line'] += 1
        path.write_text(json.dumps(data, indent=2, sort_keys=True) + '\n')
        with self.assertRaises(ValueError):
            self.check()

    def test_forged_source_counts_rejected(self):
        path = self.site / 'api/presentation.json'
        data = json.loads(path.read_text())
        data['counts']['body_operation_links'] += 1
        path.write_text(json.dumps(data, indent=2, sort_keys=True) + '\n')
        with self.assertRaises(ValueError):
            self.check()

    def test_full_publication_oracle_accepts_and_composes(self):
        with contextlib.redirect_stdout(io.StringIO()):
            validate_publication(self.site)


class Authorization(unittest.TestCase):
    """Stale or substituted source/native authorization is rejected before rendering."""

    def setUp(self):
        from core_doc_requalification import GENERIC, AUTHORED, RECORD, DEPTH_RECORD, DEPTH_GENERIC
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        names = [view.CONFIG_SOURCE, view.MANIFEST, RECORD, DEPTH_RECORD, DEPTH_GENERIC[0],
                 *(name for pair in (GENERIC, AUTHORED) for name, _ in pair)]
        for name in names:
            target = self.root / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / name, target)
        shutil.copytree(ROOT / 'src', self.root / 'src')
        from core_doc_requalification import generic
        self.acquisition = generic(self.root)

    def check(self):
        return view.check_inputs(self.root, self.acquisition)

    def test_current_inputs_accepted(self):
        manifest = self.check()
        self.assertEqual((len(manifest['sources']), len(manifest['bodies']), len(manifest['files'])),
                         (203, 167, 205))

    def test_unreviewed_generic_body_rejected(self):
        body = self.root / 'src/opencv-core-channel_access.adb'
        body.write_bytes(body.read_bytes() + b'\n')
        with self.assertRaisesRegex(CrossReferenceError, 'unreviewed generic package body'):
            self.check()

    def test_previously_qualified_destinations_are_preserved(self):
        old = json.loads((ROOT / view.PREDECESSOR_RECORD).read_text())
        new = json.loads((ROOT / view.RECORD).read_text())
        view.preserved(old, new)
        for mutate in (lambda d: d['packages'].pop('opencv.core.sparse'),
                       lambda d: d['pages'].pop('opencv-core.adb'),
                       lambda d: d['packages']['opencv.core']['declarations'].pop(0),
                       lambda d: next(e for e in d['packages']['opencv.core']['declarations']
                                      if 'body_line' in e and e['line'] == 1269).pop('body_line')):
            changed = json.loads(json.dumps(new))
            mutate(changed)
            with self.assertRaises(CrossReferenceError):
                view.preserved(old, changed)

    def test_changed_body_rejected(self):
        body = self.root / 'src/opencv-core.adb'
        body.write_bytes(body.read_bytes() + b'\n')
        with self.assertRaises(ValueError):
            self.check()

    def test_changed_specification_rejected(self):
        spec = self.root / 'src/opencv.ads'
        spec.write_bytes(spec.read_bytes().replace(b'--', b'-- ', 1))
        with self.assertRaises(ValueError):
            self.check()

    def test_added_unreviewed_body_rejected(self):
        shutil.copyfile(self.root / 'src/opencv-core.adb', self.root / 'src/opencv-core-vectors.adb')
        with self.assertRaises(ValueError):
            self.check()

    def test_removed_body_rejected(self):
        (self.root / 'src/opencv-core-sparse.adb').unlink()
        with self.assertRaises(ValueError):
            self.check()

    def test_stale_native_inventory_rejected(self):
        changed = json.loads(json.dumps(self.acquisition))
        name = next(iter(changed['native_sha256']))
        changed['native_sha256'][name] = '0' * 64
        with self.assertRaises(ValueError):
            view.check_inputs(self.root, changed)

    def test_rehashed_authorization_not_accepted(self):
        path = self.root / view.MANIFEST
        data = json.loads(path.read_text())
        data['bodies']['public/opencv-core.adb']['sha256'] = '0' * 64
        path.write_text(json.dumps(data, indent=2))
        config = self.root / view.CONFIG_SOURCE
        config.write_text(config.read_text().replace(view.MANIFEST_SHA, digest(path.read_bytes())))
        with self.assertRaises(ValueError):
            self.check()

    def test_source_view_mode_or_schema_change_rejected(self):
        config = self.root / view.CONFIG_SOURCE
        original = config.read_text()
        for old, new in (('schema_version = 2\nmode', 'schema_version = 1\nmode'),
                         ('"public-specifications-and-bodies"', '"public-specifications"'),
                         ('syntax_highlighting = true', 'syntax_highlighting = false')):
            with self.subTest(change=new):
                config.write_text(original.replace(old, new, 1))
                self.assertNotEqual(config.read_text(), original)
                with self.assertRaises(ValueError):
                    self.check()
        config.write_text(original.split('\n[source_view]')[0] + '\n')
        with self.assertRaises(ValueError):
            self.check()


if __name__ == '__main__':
    unittest.main()
