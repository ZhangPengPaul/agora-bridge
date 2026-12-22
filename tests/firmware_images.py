"""Verify local image/layout and credential isolation. Never print private values."""
import json
from pathlib import Path
import re
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]


def partitions(folder):
    raw = (folder/'partition_table/partition-table.bin').read_bytes()
    result = {}
    for entry in struct.iter_unpack('<HBBII16sI', raw):
        magic, kind, subtype, start, size, label, _ = entry
        if magic != 0x50aa:
            break
        result[label.rstrip(b'\0')] = (kind, subtype, start, size)
    return result


class Images(unittest.TestCase):
    def test_boards(self):
        for board, psram, capacity in (('cores3','QUAD',0x800000),('ad35-s3','OCT',0x177000)):
            with self.subTest(board=board):
                priv = ROOT/'build/private'/board
                fields = (priv/'mac.agorapair').read_bytes().split()
                self.assertTrue(len(fields)==12 and fields[0]==b'agora-pair-v2' and fields[1]==board.encode())
                app,channel,mac_token=fields[7],fields[8],fields[11]
                header=(priv/'mic_local.h').read_bytes()
                folder=ROOT/'build'/('fw-'+board)
                project=json.loads((folder/'project_description.json').read_text())
                self.assertEqual(project['app_bin'],'agora_bridge_'+board.replace('-','_')+'.bin')
                self.assertEqual(project['target'],'esp32s3')
                cfg=(folder/'sdkconfig').read_text()
                for option in [f'CONFIG_SPIRAM_MODE_{psram}=y','CONFIG_LV_USE_KEYBOARD=y','CONFIG_LV_USE_TEXTAREA=y']:
                    self.assertTrue(option in cfg)
                self.assertFalse('CONFIG_ESP_WIFI_NVS_ENABLED=y' in cfg)
                entries=partitions(folder)
                self.assertEqual(entries[b'factory'], (0,0,0x10000,capacity))
                self.assertEqual(entries[b'nvs'], (1,2,0x9000,0x6000))
                image=(folder/project['app_bin']).read_bytes()
                self.assertLessEqual((len(image)+4095)&~4095,capacity)
                self.assertTrue(app in image and channel in image)
                match=re.search(rb'#define MIC_TOKEN "([^"]+)"',header)
                if fields[2]==b'token':
                    self.assertTrue(match is not None and match[1] in image and len(mac_token)>=32)
                    if match[1]!=mac_token:
                        self.assertFalse(mac_token in header or mac_token in image)
                        self.assertFalse(match[1] in (priv/'mac.agorapair').read_bytes())
                else:
                    self.assertTrue(fields[2]==b'app_id_only' and not match and b'MIC_TOKEN NULL' in header)
                self.assertEqual(b'desk_wifi' in image,board=='cores3')
                self.assertTrue(b'agora_bridge' in image and b'Change Wi-Fi' in image)
                sources=[Path(x['file']) for x in json.loads((folder/'compile_commands.json').read_text())]
                self.assertEqual({p.parent.name for p in sources if '/firmware/boards/' in str(p)}, {board})
                names={p.name for p in sources if '/firmware/' in str(p)}
                self.assertTrue({'sender.c','viewer.c','network.c','codec_input.c','wifi_setup.c','wifi_store.c'} <= names)


if __name__=='__main__':
    unittest.main()
