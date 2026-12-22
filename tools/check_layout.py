"""Offline guard only. No serial I/O or flash writes. Exact expected factory layouts only."""
from pathlib import Path
import argparse
import struct

ROOT = Path(__file__).resolve().parents[1]
CAPACITY = {'cores3': 0x800000, 'ad35-s3': 0x177000}


def check(board, raw):
    folder = ROOT/'build'/('fw-'+board)
    table = (folder/'partition_table/partition-table.bin').read_bytes()
    app = folder/('agora_bridge_'+board.replace('-','_')+'.bin')
    if len(raw)!=3072 or raw!=table:
        raise ValueError('Partition table differs. Stop; do not change the table or erase anything.')
    records = list(struct.iter_unpack('<HBBII16sI', table))
    slots = [r for r in records if r[0]==0x50aa and r[1]==0]
    if len(slots)!=1 or slots[0][2:5]!=(0,0x10000,CAPACITY[board]) or slots[0][6]!=0:
        raise ValueError('Expected an unencrypted single factory slot. Stop.')
    binary=app.read_bytes()
    if not binary or binary[0]!=0xe9 or ((len(binary)+4095)&~4095) > CAPACITY[board]:
        raise ValueError('Missing or oversized application for this partition.')
    return app


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('board',choices=CAPACITY)
    p.add_argument('table',type=Path,help='3072 bytes read at the verified partition table offset')
    a=p.parse_args()
    try:
        print('Table and size match:',check(a.board,a.table.read_bytes()))
        print('Not a device ID, security, bootloader or backup check. Nothing written.')
    except (ValueError,OSError) as error:
        raise SystemExit(str(error))
