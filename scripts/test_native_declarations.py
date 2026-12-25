#!/usr/bin/env python3
"""Declaration identities on authentic GNATdoc output of compiled Ada sources.

The mutations below start from that output, never from invented HTML.
"""
import filecmp
import html
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

import audit_native_declarations as native_audit
import compare_gnatdoc_warnings as warnings
import verify_core_source_view as source_view
from link_gnatdoc_types import (CrossReferenceError, SECTION, Source, pages_and_targets,
                                plain, sources)

ROOT = Path(__file__).resolve().parent.parent
FIXTURE = ROOT / 'scripts/fixtures/native_declarations'
SRC = FIXTURE / 'src'
NATIVE = FIXTURE / 'native'
GNATDOC = Path(os.environ.get('GNATDOC_PREFIX', ROOT / '.doc-tools/gnatdoc-26.0.0'))
OUTER, TURNS, ANGLES = 'demo.kernels', 'demo.kernels.turns', 'demo.kernels.angles'


def line_of(filename, text, occurrence=1):
    found = [i for i, line in enumerate((SRC / filename).read_text().splitlines(), 1)
             if text in line]
    return found[occurrence - 1]


class Temporary(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.temp = Path(temp.name)

    def write(self, name, text):
        path = self.temp / name
        path.write_text(text)
        return path


class Identities(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sources = sources(SRC)
        cls.pages, cls.targets = pages_and_targets(NATIVE / 'api', cls.sources)

    def declared(self, package):
        """{(heading, profile): source line} for one native page."""
        return {(html.unescape(s[2]), ' '.join(html.unescape(plain(s[3])).split())):
                self.sources[package].match(s[3])['start'] for s in self.pages[package][2]}

    def test_library_unit_is_not_a_formal_or_commented_package(self):
        self.assertEqual(Source(SRC / 'demo-kernels.ads').package, OUTER)
        self.assertEqual(Source(SRC / 'demo-kernels.ads').imports, {'demo.vectors'})

    def test_every_public_package_has_exactly_one_native_page(self):
        self.assertEqual(set(self.pages), {
            'demo', 'demo.vectors', 'demo.lengths', 'demo.instances', 'demo.operators',
            'demo.groups', 'demo.groups.inner', OUTER, TURNS, ANGLES})
        self.assertEqual([s.title for s in Source(SRC / 'demo-kernels.ads').nested],
                         ['Demo.Kernels.Turns', 'Demo.Kernels.Angles'])

    def test_operator_overloads_keep_distinct_source_lines(self):
        found = self.declared('demo.operators')
        lines = {key: line for key, line in found.items() if key[0].startswith('"')}
        self.assertEqual(len(lines), 9)
        self.assertEqual(len(set(lines.values())), 9)
        source = (SRC / 'demo-operators.ads').read_text().splitlines()
        for (name, _), line in lines.items():
            self.assertIn('function ' + name, ' '.join(source[line - 1:line + 1]))
        # Equal profiles that differ only in designator.
        self.assertEqual(found['"+"', 'function "+" (Left, Right : Metre) return Metre'],
                         line_of('demo-operators.ads', '"+" (Left, Right : Metre)'))
        self.assertEqual(found['"-"', 'function "-" (Left, Right : Metre) return Metre'],
                         line_of('demo-operators.ads', '"-" (Left, Right : Metre)'))

    def test_renaming_and_overriding_forms(self):
        found = self.declared('demo.operators')
        self.assertIn(('Scaled', 'function Scaled (Left : Float; Right : Metre) return Metre'), found)
        self.assertEqual(sum(key[0] == '"="' for key in found), 2)

    def test_formal_packages_and_subprograms_are_formals(self):
        source = self.sources[OUTER]
        self.assertLessEqual({'real', 'lengths', 'boxed', '"*"', 'report', 'tolerance'},
                             source.formals)
        self.assertFalse(source.formals & set(source.members))
        self.assertEqual(self.sources[ANGLES].formals, {'angle', 'quantity', 'one'})

    def test_same_profile_in_outer_and_nested_packages(self):
        profile = 'function Scale (Value : Item) return Item'
        lines = [self.declared(p)['Scale', profile] for p in (OUTER, TURNS, ANGLES)]
        self.assertEqual(lines, [line_of('demo-kernels.ads', profile, n) for n in (1, 2, 3)])

    def test_nested_private_part_does_not_end_the_outer_public_part(self):
        self.assertIn(('Last', 'function Last (Value : Item) return Real'), self.declared(OUTER))
        names = {d['name'] for s in self.sources.values() for d in s.declarations}
        self.assertFalse({'Hidden', 'Secret'} & names)

    def test_nested_declarations_are_not_outer_declarations(self):
        outer = {d['name'] for d in self.sources[OUTER].declarations}
        self.assertFalse({'Angle', 'One', 'Quantity', 'Rotation', 'Turn'} & outer)
        self.assertIn('demo.kernels.angles.rotation', self.targets)
        self.assertNotIn('demo.kernels.rotation', self.targets)

    def test_visibility_across_nested_packages_stays_unresolved(self):
        for package in (OUTER, TURNS, ANGLES, 'demo.groups', 'demo.groups.inner'):
            self.assertFalse(self.sources[package].supported, package)

    def test_audit_accounts_for_every_declaration(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            shutil.copytree(SRC, root / 'src')
            shutil.copytree(NATIVE / 'api', root / 'obj/docs/native/api')
            shutil.copytree(NATIVE / 'ali', root / 'ali')
            report = native_audit.audit(root, 'ali')
            self.assertEqual(report['problems'], [])
            self.assertEqual(report['summary'], {
                'packages': 10, 'nested_packages': 3, 'instances': 2, 'specifications': 7,
                'bodies': 3, 'declarations': 40, 'specification_correspondence': 40,
                'body_correspondence': 19, 'callables_without_unique_body': 1, 'problems': 0,
                'kinds': {'callable': 9, 'formal object': 3, 'formal package': 4,
                          'formal subprogram': 2, 'formal type': 3, 'instance': 1,
                          'operator': 11, 'type': 7}})
            # A section GNATdoc lost, or one from nowhere, is reported.
            page = root / 'obj/docs/native/api' / self.pages['demo.operators'][0].name
            text = page.read_text()
            section = next(s for s in SECTION.finditer(text) if s[2] == '"abs"')
            page.write_text(text.replace(section[0], ''))
            self.assertEqual([p for p in native_audit.audit(root, 'ali')['problems']],
                             ['undocumented public declaration: Demo.Operators."abs" (line '
                              f'{line_of("demo-operators.ads", chr(34) + "abs" + chr(34))})'])


class NativeMutations(Temporary):
    """Altered copies of the authentic pages must be rejected."""

    def reject(self, package, change, message):
        api = self.temp / 'api'
        shutil.copytree(NATIVE / 'api', api)
        page = next(p for p in api.glob('*.html')
                    if f'<h1>{package}</h1>' in p.read_text())
        text = page.read_text()
        changed = change(text)
        self.assertNotEqual(changed, text)
        page.write_text(changed)
        with self.assertRaisesRegex(CrossReferenceError, message):
            pages_and_targets(api, sources(SRC))

    def test_unknown_operator(self):
        self.reject('Demo.Operators', lambda t: t.replace('function "/"', 'function "**"'),
                    'source profile not unique')

    def test_heading_of_another_operator(self):
        self.reject('Demo.Operators', lambda t: re.sub(
            r'(<h4 id=[^ >]+>)"/"(</h4>)', r'\1"*"\2', t), 'heading/declaration mismatch')

    def test_operator_swapped_for_one_with_the_same_profile(self):
        self.reject('Demo.Operators', lambda t: re.sub(
            r'>"\+"(</h4><pre class=ada-code-snippet><code>function )"\+"( \(Left, Right : Metre\))',
            r'>"-"\1"-"\2', t), 'one declaration for two native sections')

    def test_nested_declaration_on_the_outer_page(self):
        self.reject('Demo.Kernels', lambda t: t.replace(
            'function Last (Value : Item) return Real',
            'function Turn (Value : Quantity.Vector) return Rotation'), 'source profile not unique')

    def test_nested_page_under_another_name(self):
        self.reject('Demo.Kernels.Turns', lambda t: t.replace(
            '<h1>Demo.Kernels.Turns</h1>', '<h1>Demo.Turns</h1>'), 'unknown/duplicate public package')

    def test_changed_formal_package(self):
        self.reject('Demo.Kernels', lambda t: t.replace(
            'with package Boxed is new Demo.Vectors (&lt;>)',
            'with package Boxed is new Demo.Lengths (&lt;>)'), 'source profile not unique')


class Diagnostics(unittest.TestCase):
    def test_every_authentic_warning_has_one_declaration(self):
        log = (NATIVE / 'gnatdoc.log').read_text()
        found = warnings.identities_from_log(log, SRC, 'fixture')
        self.assertEqual(len(found), log.count('warning:'))
        self.assertEqual(len(found), len(set(found)))
        self.assertIn('demo-operators.ads: Demo.Operators."/": function "/" (Left : Metre; '
                      'Right : Float) return Metre;: warning: entity `"/"` is not documented', found)
        # Two nested units with a formal of the same name.
        self.assertEqual(sum('.Quantity: with package Quantity' in f for f in found), 2)
        self.assertIn('demo-kernels.ads: generic "*": with function "*" (Left, Right : Real) '
                      'return Real is <>;: warning: generic formal `"*"` is not documented', found)

    def test_a_string_literal_is_not_an_operator(self):
        line = '   Name : String := "+";'
        self.assertIsNone(warnings.name_at(line, line.index('"') + 1))
        self.assertIsNone(warnings.name_at('   --  function "+"', 15))


class Bodies(Temporary):
    def test_library_body_with_nested_bodies(self):
        self.assertEqual(source_view.body_package(SRC / 'demo-kernels.adb'), (1, 'Demo.Kernels'))

    def test_two_library_bodies_are_rejected(self):
        path = self.write('two.adb', 'package body One is\nend One;\npackage body Two is\nend Two;\n')
        with self.assertRaisesRegex(CrossReferenceError, 'ambiguous package body'):
            source_view.body_package(path)

    def test_commented_body_is_not_a_body(self):
        path = self.write('one.adb', '--  package body Zero is\npackage body One is\nend One;\n')
        self.assertEqual(source_view.body_package(path), (2, 'One'))

    def test_operator_bodies_have_compiler_evidence(self):
        for stem in ('demo-operators', 'demo-kernels'):
            bodies = source_view.ali_bodies(FIXTURE, stem, 'native/ali')
            lines = (SRC / (stem + '.adb')).read_text().splitlines()
            operators = {k: v for k, v in bodies.items() if k[1].startswith('"')}
            self.assertTrue(operators)
            for (_, name), found in operators.items():
                self.assertEqual(len(found), 1)
                line = next(iter(found))
                kind = source_view.body_kind(lines, line, name)
                self.assertIn(kind, ('ordinary', 'expression'))
        with self.assertRaisesRegex(CrossReferenceError, 'does not declare'):
            source_view.body_kind(lines, line, '"/"')

    def test_specification_renaming_is_a_reviewed_omission(self):
        self.assertEqual(source_view.omission([], [], True, 'function A return B renames C;'),
                         ('specification-renaming', []))
        with self.assertRaisesRegex(CrossReferenceError, 'absent from GNAT ALI'):
            source_view.omission([], [], True, 'function A return B;')


    def test_body_without_entities_of_its_own_keeps_its_evidence(self):
        data = (NATIVE / 'ali/demo-operators.ali').read_text()
        self.assertNotRegex(data, r'(?m)^X \d+ demo-operators\.adb$')
        self.assertIn((line_of('demo-operators.ads', 'function Image'), 'image'),
                      source_view.ali_bodies(FIXTURE, 'demo-operators', 'native/ali'))

    def test_inconsistent_file_numbers_are_rejected(self):
        data = (NATIVE / 'ali/demo-kernels.ali').read_text()
        self.write('demo-kernels.ali', re.sub(r'(?m)^D \S+', 'D other.ads', data, count=1))
        with self.assertRaisesRegex(CrossReferenceError, 'inconsistent GNAT ALI file numbers'):
            source_view.ali_bodies(self.temp, 'demo-kernels', '.')


class Structure(Temporary):
    def test_package_in_a_private_part_is_not_public(self):
        source = Source(self.write('p.ads', '''package P is
private
   package Hidden is
      type T is (A);
   end Hidden;
end P;
'''))
        self.assertEqual(source.nested, [])
        self.assertFalse([d for d in source.declarations if d['name'] in ('Hidden', 'T')])

    def test_generic_subprogram_formals_do_not_leak(self):
        source = Source(self.write('p.ads', '''package P is
   generic
      type T is private;
      with function "+" (Left, Right : T) return T;
   function Sum (Left, Right : T) return T;
   type After is (A);
end P;
'''))
        self.assertEqual(set(source.members) & {'t', 'sum', 'after'}, {'sum', 'after'})
        self.assertLessEqual({'t', '"+"'}, source.formals)

    def test_unclosed_package_is_rejected(self):
        with self.assertRaises((CrossReferenceError, warnings.WarningComparisonError)):
            Source(self.write('p.ads', 'package P is\n   package Q is\nend P;\n'))

    def test_nested_package_cannot_collide_with_a_child_unit(self):
        self.write('p.ads', 'package P is\n   package Q is\n   end Q;\nend P;\n')
        self.write('p-q.ads', 'package P.Q is\nend P.Q;\n')
        with self.assertRaisesRegex(CrossReferenceError, 'duplicate source package'):
            sources(self.temp)


@unittest.skipUnless((GNATDOC / 'bin/gnatdoc').is_file() and shutil.which('alr'),
                     'pinned GNATdoc 26.0.0 and Alire are required to regenerate the fixture')
class Regeneration(Temporary):
    def test_committed_output_is_the_generator_output(self):
        out = self.temp / 'out'
        subprocess.run(['alr', 'exec', '--', 'sh', str(FIXTURE / 'regenerate.sh'), str(out)],
                       cwd=ROOT, check=True, capture_output=True,
                       env={**os.environ, 'GNATDOC_PREFIX': str(GNATDOC)})
        names = sorted(p.name for p in (NATIVE / 'api').iterdir())
        self.assertEqual(names, sorted(p.name for p in (out / 'native/api').iterdir()))
        _, changed, errors = filecmp.cmpfiles(NATIVE / 'api', out / 'native/api', names, shallow=False)
        self.assertEqual((changed, errors), ([], []))
        self.assertEqual((NATIVE / 'gnatdoc.log').read_bytes(),
                         (out / 'native/gnatdoc.log').read_bytes())
        # ALI files hold timestamps; compare the evidence taken from them.
        for path in SRC.glob('*.adb'):
            self.assertEqual(source_view.ali_bodies(FIXTURE, path.stem, 'native/ali'),
                             source_view.ali_bodies(out, path.stem, 'native/ali'))


if __name__ == '__main__':
    unittest.main()
