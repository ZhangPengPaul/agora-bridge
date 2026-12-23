"""Offline tests against real CLI input/output with synthetic credentials."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import yaml

root = Path(__file__).resolve().parents[1]
app = 'a'*32
mac = '007'+'m'*160
device = '007'+'d'*160


class Config(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.path = self.folder/'test.local.yaml'
        self.out = self.folder/'generated'
        self.values = yaml.safe_load((root/'config.example.yaml').read_text())
        self.a = self.values['agora']
        self.a.update(app_id=app, channel='private-test', mac_token=mac, device_token=device)

    def generate(self, ok=True, mode=0o600):
        self.path.write_text(yaml.safe_dump(self.values))
        self.path.chmod(mode)
        p = subprocess.run([sys.executable, '-B', str(root/'tools/setup.py'),
                            '--config', str(self.path), '--out', str(self.out)], capture_output=True, text=True)
        for secret in (app, mac, device):
            self.assertNotIn(secret, p.stdout+p.stderr)
        self.assertEqual(p.returncode==0, ok, p.stderr if ok else 'unexpected success')

    def test_isolation_and_rotation(self):
        self.generate()
        header = self.out/'cores3/mic_local.h'
        pair = self.out/'cores3/mac.agorapair'
        self.assertIn(mac,pair.read_text())
        self.assertNotIn(device,pair.read_text())
        self.assertIn(device,header.read_text())
        self.assertNotIn(mac,header.read_text())
        self.assertNotIn("PASSWORD",header.read_text())
        self.assertEqual(pair.stat().st_mode & 0o777,0o600)
        self.assertEqual(header.parent.stat().st_mode & 0o777,0o700)
        self.assertIn('320 208 3',pair.read_text())
        before=header.read_text()
        self.a['device_token']='007'+'x'*509
        self.generate()
        self.assertEqual(before.replace(device,self.a['device_token']),header.read_text())
        self.a['device_token']='007'+'x'*510
        self.generate(False)
        self.assertIn('007'+'x'*509,header.read_text())

    def test_auto_channel_and_explicit_debug(self):
        self.a.update(channel='auto')
        self.generate(False)
        self.a.update(auth_mode='app_id_only')
        self.generate(False)
        self.a.update(mac_token='',device_token='')
        self.values['device']['board']='ad35-s3'
        self.generate()
        c = yaml.safe_load(self.path.read_text())['agora']['channel']
        self.assertRegex(c,'^mic_[0-9a-f]{32}$')
        self.assertIn('480 288 3',(self.out/'ad35-s3/mac.agorapair').read_text())
        header=self.out/'ad35-s3/mic_local.h'
        self.assertIn(c,header.read_text())
        self.assertIn('MIC_TOKEN NULL',header.read_text())
        self.values = yaml.safe_load(self.path.read_text())  # reuse the resolved local file
        self.generate()
        self.assertIn(c,header.read_text())

    def test_mosaico(self):
        self.values['device']['board']='esp-mosaico'
        self.generate()
        folder=self.out/'esp-mosaico'
        pair=(folder/'mac.agorapair').read_text()
        self.assertEqual(pair.split()[:7],['agora-pair-v2','esp-mosaico','token','screen','480','416','3'])
        self.assertNotIn(device,pair)
        self.assertNotIn(mac,(folder/'mic_local.h').read_text())
        for resolution in ([480,418],[482,416],[480,480]):
            self.values['video']['resolution']=resolution
            self.generate(False)
        self.assertEqual(pair,(folder/'mac.agorapair').read_text())
        self.values['video'].update(enabled=False, resolution=[480,312])
        self.a.update(auth_mode='app_id_only',mac_token='',device_token='')
        self.generate()
        self.assertIn('voice', (folder/'mac.agorapair').read_text())
        self.assertIn('MIC_TOKEN NULL',(folder/'mic_local.h').read_text())

    def test_reject_invalid(self):
        self.generate(False,0o644)
        for key,value in [('app_id','bad'),('device_uid',0),('device_uid',1001),('mac_uid',True),
                          ('mac_uid',4294967296),('mac_token',''),('device_token',''),
                          ('device_token','c'*32),('channel','bad name'),('auth_mode',''),
                          ('app_certificate','not-a-secret')]:
            old=self.a.copy()
            self.a[key]=value
            self.generate(False)
            self.a.clear()
            self.a.update(old)
        self.values['video']['resolution']=[480,288]
        self.generate(False)
        self.assertFalse(self.out.exists())

    def test_no_symlink(self):
        os.symlink(self.folder,self.out)
        self.generate(False)
        self.assertFalse((self.folder/'cores3').exists())


if __name__=='__main__':
    unittest.main()
