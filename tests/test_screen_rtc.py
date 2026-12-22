"""Opt-in, billable RTC test. Use a color chart, or synthetic JPEGs only for board-control."""
import argparse
import os
import re
import secrets
import subprocess as sp
import tempfile
import time
from pathlib import Path


def run(source, aspect):
    build = Path(__file__).resolve().parents[1] / 'build'
    if (source.is_symlink() or not source.is_file() or source.stat().st_uid != os.getuid()
            or source.stat().st_mode & 0o077 or source.stat().st_size > 2048):
        raise SystemExit('Require local private pairing file')
    parts = source.read_text().split()
    if parts and parts[0]=='agora-pair-v2':
        if len(parts)!=12 or parts[2]!='app_id_only' or parts[11]!='-':
            raise SystemExit('The synthetic viewer requires an isolated App ID only project')
        app=parts[7]
    else:
        app=parts[0] if len(parts)==4 else ''
    if not re.fullmatch('[a-fA-F0-9]{32}', app):
        raise SystemExit('Invalid test project')
    board = aspect == 'board-control'
    os.umask(0o077)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        # Never reuse the hardware channel, even if a board is online.
        pair = tmp/'room'
        pair.write_text(f'{app}\nmic_{secrets.token_hex(16)}\n321654\n1010234\n')
        rx, tx = tmp/'peer', tmp/'sender'
        children = []

        def launch(cmd, dest):
            with dest.open('wb') as out:
                p = sp.Popen(cmd, stdout=out, stderr=sp.STDOUT, cwd=tmp)
            children.append(p)
            return p

        try:
            peer = launch([build/'screen-peer', pair, aspect], rx)
            deadline = time.monotonic() + 6
            while peer.poll() is None and time.monotonic() < deadline:
                ready = r'^viewer ready$' if board else r'^window=([1-9]\d*)$'
                m = re.search(ready, rx.read_text(errors='ignore'), re.M)
                if m:
                    break
                time.sleep(.1)
            else:
                raise SystemExit('Missing RTC viewer/test window')
            args = ['--board-probe', pair, '11'] if board else ['--probe', pair, '11', '--jpeg-window', m[1]]
            sender = launch([build/'agora-bridge-cli', *args], tx)
            sender.wait(timeout=15)
            peer.wait(timeout=19)
        finally:
            for p in children:
                if p.poll() is None:
                    p.terminate()
                    try:
                        p.wait(timeout=3)
                    except sp.TimeoutExpired:
                        p.kill()
                        p.wait()
            for log in [tx, rx]:
                if not log.exists():
                    continue
                for line in log.read_text(errors='ignore').splitlines():
                    if re.match(r'^(Audio probe|RTC |Paired device |screen |Screen publication|summary:|Unexpected |'
                                r'Stopped:|viewer|remote |publisher |Unpaired |JPEG |capture |window=|rx=)', line):
                        print(line[:220])
        if sender.returncode or peer.returncode:
            raise SystemExit(f'FAIL: sender={sender.returncode} viewer={peer.returncode}')
        if board:
            print('PASS: Mac control decoded both JPEG sizes and both color patterns with the board probe')
            return
        audio = tx.read_text(errors='ignore')
        if ('invalid=0 drain_errors=0' not in audio or re.search(r'overflow=[1-9]', audio)
                or sum(int(p) > 100 for p in re.findall(r'peak=(\d+)', audio)) < 3):
            raise SystemExit('FAIL: missing simultaneous audio or bridge errors')
        print(f'PASS: {aspect}, both JPEG patterns AND non-silent reverse RTC audio')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('pair', type=Path)
    cli.add_argument('--aspect', choices=['wide', 'retina', 'board-control'], default='wide')
    args = cli.parse_args()
    run(args.pair, args.aspect)
