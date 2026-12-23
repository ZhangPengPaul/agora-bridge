"""Offline checks for Agora's developer entry points and macOS SDK pins."""
import json
from pathlib import Path
import re
import unittest

root = Path(__file__).resolve().parents[1]


class Agora(unittest.TestCase):
    def test_sdk_distribution(self):
        manifest = json.loads((root / 'macos/sdk.json').read_text())
        names = [name for name, _, _ in manifest]
        self.assertEqual(len(names), len(set(names)))
        self.assertIn('AgoraRtcKit', names)
        self.assertIn('AgoraScreenCaptureExtension', names)
        self.assertIn('aosl', names)
        for name, url, digest in manifest:
            with self.subTest(framework=name):
                package = 'AgoraInfra_macOS' if name == 'aosl' else 'AgoraRtcEngine_macOS'
                self.assertRegex(url, rf'^https://download\.agora\.io/swiftpm/{package}/'
                                      rf'\d+\.\d+\.\d+/{re.escape(name)}\.xcframework\.zip$')
                self.assertRegex(digest, '^[0-9a-f]{64}$')

    def test_global_branding(self):
        # Only first-party docs and entry points, never generated configs or SDK internals.
        regional = re.compile(r'[声聲][网網]|sheng[ ._-]*wang|agora(?:io)?\.cn\b', re.I)
        for pattern in ('*.md', 'docs/*.md', 'firmware/README*.md', 'macos/menu/App.mm',
                        'tools/setup.py', 'macos/build.py', 'macos/sdk.json'):
            for path in root.glob(pattern):
                with self.subTest(file=path.name):
                    self.assertNotRegex(path.read_text(), regional)

    def test_developer_links(self):
        for filename in ('docs/rtc.md', 'docs/rtc.zh-CN.md', 'tools/setup.py'):
            with self.subTest(file=filename):
                content = (root / filename).read_text()
                self.assertIn('https://console.agora.io/', content)
                self.assertIn('https://docs.agora.io/en/introduction/account', content)
                self.assertIn('https://docs.agora.io/en/realtime-media/rtc/build/'
                              'authenticate-users/deploy-token-server', content)


if __name__ == '__main__':
    unittest.main()
