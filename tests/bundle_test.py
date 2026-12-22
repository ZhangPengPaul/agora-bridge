"""Check the app is self-contained, signed and has no embedded pairing material."""
from pathlib import Path
import json
import plistlib
import subprocess as sp
import unittest
import sys
import tempfile
from unittest.mock import patch

root = Path(__file__).resolve().parents[1]
app = root / 'build/Agora Bridge.app'
manifest = json.loads((root / 'macos/sdk.json').read_text())


class Bundle(unittest.TestCase):
    def test_install_without_a_board(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(Path, 'home', return_value=Path(tmp)):
            sys.path.insert(0, str(root/'macos'))
            try:
                from app_bundle import install
                install(app)
            finally:
                sys.path.pop(0)
            self.assertTrue((Path(tmp)/'Applications'/app.name).is_dir())
            self.assertFalse((Path(tmp)/'Library/Application Support/CoreS3 Bridge/room').exists())

    def test_app(self):
        self.assertTrue(app.is_dir(), 'Build with --app before running bundle tests')
        contents = app / 'Contents'
        info = plistlib.loads((contents/'Info.plist').read_bytes())
        self.assertEqual(info['CFBundleName'], 'Agora Bridge')
        self.assertEqual(info['CFBundleDisplayName'], 'Agora Bridge')
        self.assertEqual(info['CFBundleExecutable'], 'AgoraBridge')
        self.assertTrue(info['LSUIElement'] and info['LSMultipleInstancesProhibited'])
        self.assertTrue((contents/'Resources'/info['CFBundleIconFile']).stat().st_size > 1024)
        exe = contents / 'MacOS' / info['CFBundleExecutable']
        self.assertTrue(exe.is_file())
        self.assertFalse(any(p.name in ('room', 'mic_local.h', 'settings.conf') for p in contents.rglob('*')))
        for name, _, _ in manifest:
            path = contents / 'Frameworks' / (name+'.framework') / name
            self.assertTrue(path.resolve().is_relative_to(contents.resolve()) and path.is_file(), name)
        rpaths = sp.check_output(['otool', '-l', exe], text=True)
        self.assertIn('ScreenCaptureKit.framework', rpaths)
        self.assertIn('智能跟随', info['NSScreenCaptureUsageDescription'])
        self.assertIn('@executable_path/../Frameworks', rpaths)
        self.assertNotIn('@executable_path/rtc/', rpaths)
        sp.run(['codesign', '--verify', '--deep', '--strict', app], check=True)
        syms = exe.read_bytes()
        for pair in (root/'build/private').glob('*/mac.agorapair'):
            items = pair.read_bytes().split()
            self.assertFalse(any(v in syms for v in (items[7], items[8], items[11]) if len(v) >= 16))
        self.assertFalse(any(contents.rglob('*.agorapair')))
        self.assertFalse(any(contents.rglob('*.local.yaml')))


if __name__ == '__main__':
    unittest.main()
