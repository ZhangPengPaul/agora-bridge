"""Offline guard only. No serial I/O or flash writes. Exact project layouts only; never selects a slot."""
from pathlib import Path
import argparse
import struct

ROOT = Path(__file__).resolve().parents[1]
CAPACITY = {'cores3': 0x800000, 'ad35-s3': 0x177000, 'esp-mosaico': 0x500000}


def check(board, raw, *, self_test=False):
    square = board == 'esp-mosaico'
    if self_test and not square:
        raise ValueError('Local self-test is for ESP-Mosaico only.')
    folder = ROOT/'build'/('fw-'+board+('-self-test' if self_test else ''))
    table = (folder/'partition_table/partition-table.bin').read_bytes()
    app = folder/('agora_bridge_'+board.replace('-','_')+'.bin')
    if self_test:
        app = folder/'agora_bridge_mosaico_self_test.bin'
    if len(raw)!=3072 or raw!=table:
        raise ValueError('Partition table differs. Stop; do not change the table or erase anything.')
    records = list(struct.iter_unpack('<HBBII16sI', table))
    slots = [r for r in records if r[0]==0x50aa and r[1]==0]
    if square:
        expected = [(16, 0x20000, 0x500000, b'ota_0', 0), (17, 0x520000, 0x500000, b'ota_1', 0)]
        if [(r[2], r[3], r[4], r[5].rstrip(b'\0'), r[6]) for r in slots] != expected:
            raise ValueError('Expected the ESP-Mosaico dual OTA layout. Stop.')
    elif len(slots)!=1 or slots[0][2:5]!=(0,0x10000,CAPACITY[board]) or slots[0][6]!=0:
        raise ValueError('Expected an unencrypted single factory slot. Stop.')
    binary=app.read_bytes()
    if len(binary) < 24 or binary[0] != 0xe9 or int.from_bytes(binary[12:14], 'little') != (32 if square else 9):
        raise ValueError('Unexpected image target. Stop.')
    if ((len(binary)+4095)&~4095) > CAPACITY[board]:
        raise ValueError('Missing or oversized application for this partition.')
    return app


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('board',choices=CAPACITY)
    p.add_argument('table',type=Path,help='3072 bytes read at the verified partition table offset')
    p.add_argument('--self-test', action='store_true', help='Check the offline Mosaico test image')
    a=p.parse_args()
    try:
        print('Table and size match:',check(a.board,a.table.read_bytes(),self_test=a.self_test))
        if a.board == 'esp-mosaico':
            print('Dual OTA: active slot NOT verified. Do not infer an address or run app-flash.')
        print('Not a device ID, security, bootloader or backup check. Nothing written.')
    except (ValueError,OSError) as error:
        raise SystemExit(str(error))
