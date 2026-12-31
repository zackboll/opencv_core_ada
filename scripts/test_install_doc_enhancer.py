"""Exercise the installer's provenance assertion against the published schema."""
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent


class Provenance(unittest.TestCase):
    def setUp(self):
        line = next(line for line in (ROOT / 'scripts/install_doc_enhancer.sh').read_text().splitlines()
                    if line.startswith('"$python" -c ') and 'release_version' in line)
        self.assertion = shlex.split(line)[2]
        self.record = {
            'release_version': '0.1.11',
            'expected_source_commit': 'fab97ae8fa546f82cdf2fe3b0e4b59b89f1b0c8e',
            'expected_source_tree': '5df2841f4abdf8242dfcd07dc9835862c367c69b',
        }

    def check(self, expected):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'release-provenance.json'
            path.write_text(json.dumps(self.record))
            result = subprocess.run([sys.executable, '-c', self.assertion, str(path)],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode == 0, expected, result.stderr)

    def test_published_schema(self):
        self.check(True)

    def test_wrong_version_commit_or_tree(self):
        for key in self.record:
            with self.subTest(key=key):
                original = self.record[key]
                self.record[key] = 'unqualified'
                self.check(False)
                self.record[key] = original

    def test_historical_and_blocked_releases_rejected(self):
        # v0.1.5 and v0.1.10 were earlier adoptions; v0.1.9 lacked source backlinks.
        for version, commit, tree in (
                ('0.1.10', '9dbc8bc91a0f916d033c62a5f2e106bf44036e2a',
                 '75b4918e6a66670fd7ce1181ed208ca6f93043b9'),
                ('0.1.5', '0120bee2f2455e4c832d1d5ddae0a4cb03cb9477',
                 '01900ddb099c801eeb92fba718f4c528f87d865f'),
                ('0.1.9', '39198ef71aa15b1b237c26742cd2bcf98d1ba008',
                 '706f983f337fbb53949f264e2bad897f836d0610')):
            with self.subTest(version=version):
                self.record = {'release_version': version, 'expected_source_commit': commit,
                               'expected_source_tree': tree}
                self.check(False)

    def test_missing_provenance_fields(self):
        original = dict(self.record)
        for key in original:
            with self.subTest(key=key):
                self.record = {name: value for name, value in original.items() if name != key}
                self.check(False)

    def test_unpublished_field_names_are_not_authority(self):
        self.record['source_commit'] = self.record.pop('expected_source_commit')
        self.record['source_tree'] = self.record.pop('expected_source_tree')
        self.check(False)


class Acquisition(unittest.TestCase):
    """Execute the real acquisition gate with isolated transport substitutions."""
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.assets = self.root / 'assets'
        self.assets.mkdir()
        for name in ['ada_gnatdoc_enhancer-0.1.11-py3-none-any.whl',
                     'SHA256SUMS', 'release-provenance.json']:
            shutil.copyfile(ROOT / '.doc-tools/enhancer-release' / name, self.assets / name)
        scripts = self.root / 'scripts'
        scripts.mkdir()
        script = (ROOT / 'scripts/install_doc_enhancer.sh').read_text()
        # No installation is needed to test transport/integrity rejection.
        (scripts / 'install_doc_enhancer.sh').write_text(script.split('"$python" -m venv')[0])
        bin_dir = self.root / 'bin'
        bin_dir.mkdir()
        curl = bin_dir / 'curl'
        curl.write_text('#!/bin/sh\nset -eu\ncp "$ASSET_FIXTURE/${5##*/}" "$4"\n')
        curl.chmod(0o755)
        self.env = {**os.environ, 'PATH': str(bin_dir) + os.pathsep + os.environ['PATH'],
                    'ASSET_FIXTURE': str(self.assets), 'DOC_BOOTSTRAP_PYTHON': sys.executable}

    def check(self, expected):
        result = subprocess.run(['sh', str(self.root / 'scripts/install_doc_enhancer.sh')],
                                env=self.env, capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, expected, result.stdout + result.stderr)

    def test_official_published_assets(self):
        self.check(True)

    def test_incorrect_assets_rejected(self):
        for path in self.assets.iterdir():
            with self.subTest(asset=path.name):
                original = path.read_bytes()
                path.write_bytes(original + b'forged')
                self.check(False)
                path.write_bytes(original)

    def test_missing_assets_rejected(self):
        for path in self.assets.iterdir():
            with self.subTest(asset=path.name):
                original = path.read_bytes()
                path.unlink()
                self.check(False)
                path.write_bytes(original)

    def test_substituted_provenance_with_self_consistent_checksums(self):
        provenance = self.assets / 'release-provenance.json'
        data = json.loads(provenance.read_text())
        data['expected_source_tree'] = '0' * 40
        provenance.write_text(json.dumps(data))
        import hashlib
        sums = self.assets / 'SHA256SUMS'
        sums.write_text(''.join(hashlib.sha256(p.read_bytes()).hexdigest() + '  ' + p.name + '\n'
                                for p in self.assets.iterdir() if p != sums))
        self.check(False)


class InstalledOrigin(unittest.TestCase):
    def setUp(self):
        script = (ROOT / 'scripts/install_doc_enhancer.sh').read_text()
        line = next(line for line in script.splitlines() if 'direct_url.json' in line)
        self.assertion = shlex.split(line)[2]
        self.version = '0.1.11'
        self.origin = {
            'url': 'file:///qualified/ada_gnatdoc_enhancer-0.1.11-py3-none-any.whl',
            'archive_info': {'hashes': {'sha256':
                'ebe60b3edc7caa1491f58411847633c28dfe8649cb04e271646239f6241d1f1b'}}}

    def check(self, expected):
        distribution = SimpleNamespace(version=self.version,
                                       read_text=lambda _: json.dumps(self.origin))
        with patch('importlib.metadata.distribution', return_value=distribution):
            if expected:
                exec(self.assertion, {})
            else:
                with self.assertRaises((AssertionError, KeyError, TypeError)):
                    exec(self.assertion, {})

    def test_official_noneditable_wheel(self):
        self.check(True)

    def test_wrong_installed_version(self):
        for version in ('0.1.3', '0.1.5', '0.1.9', '0.1.10', '0.1.1', '0.1.110'):
            with self.subTest(version=version):
                self.version = version
                self.check(False)

    def test_prefix_wheel_name_not_accepted(self):
        # '...-0.1.1' is a prefix of '...-0.1.11'; only the exact filename counts.
        self.origin['url'] = 'file:///qualified/ada_gnatdoc_enhancer-0.1.1-py3-none-any.whl'
        self.check(False)

    def test_editable_install(self):
        self.origin['dir_info'] = {'editable': True}
        self.check(False)

    def test_development_directory_install(self):
        self.origin['url'] = 'file:///development-checkout'
        self.check(False)

    def test_substituted_wheel_hash(self):
        self.origin['archive_info']['hashes']['sha256'] = '0' * 64
        self.check(False)

    def test_missing_archive_identity(self):
        del self.origin['archive_info']
        self.check(False)

    def test_wrong_wheel_filename(self):
        self.origin['url'] = 'file:///qualified/substitute.whl'
        self.check(False)

    def test_wrong_cli_version(self):
        line = next(line for line in (ROOT / 'scripts/install_doc_enhancer.sh').read_text().splitlines()
                    if line.startswith('test ') and '--version' in line)
        for version in ('0.1.3', '0.1.5', '0.1.9', '0.1.10', '0.1.1', '0.1.11.dev1', '0.1.110', '0.1.11'):
            command = line.replace('$(.doc-tools/enhancer/bin/gnatdoc-enhancer --version)', version)
            self.assertEqual(subprocess.run(['sh', '-c', command]).returncode == 0, version == '0.1.11')


if __name__ == '__main__':
    unittest.main()