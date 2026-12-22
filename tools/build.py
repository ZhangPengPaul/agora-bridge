"""Build locally only. Never auto-flash, open the app or change system inputs."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    os.umask(0o077)
    cli = argparse.ArgumentParser(description=__doc__)
    modes = cli.add_subparsers(dest='target', required=True)
    mac = modes.add_parser('macos')
    mac.add_argument('--with-tests', action='store_true')
    fw = modes.add_parser('firmware')
    fw.add_argument('--config', type=Path, default=ROOT/'config.local.yaml')
    fw.add_argument('--board', choices=['cores3','ad35-s3'], help='Optional check against the YAML board')
    fw.add_argument('--touch-diag', action='store_true', help='AD35-S3 only, never trace during Wi-Fi setup')
    args = cli.parse_args()
    if args.target == 'macos':
        cmd = [sys.executable, '-B', 'macos/build.py', '--app']
        if args.with_tests:
            cmd.append('--with-tests')
        subprocess.run(cmd, cwd=ROOT, check=True)
        return

    from setup import check, generate, load, yaml
    import setup_sdk
    try:
        board, _ = check(load(args.config))
        if args.board and args.board != board:
            raise SystemExit('Board does not match config. No build started.')
        if args.touch_diag and board != 'ad35-s3':
            raise SystemExit('Touch tracing is for AD35-S3 only.')
        if not os.environ.get('IDF_PATH'):
            raise SystemExit('Activate ESP-IDF 5.4.1 first (source .../export.sh).')
        if generate(args.config, ROOT/'build/private') != board:
            raise SystemExit('Configuration changed while preparing the build; retry.')
    except (yaml.YAMLError, UnicodeError, TypeError, KeyError, RecursionError):
        raise SystemExit('Invalid local configuration, see config.example.yaml') from None
    except ValueError as e:
        raise SystemExit(str(e)) from None
    setup_sdk.install()
    dest = ROOT/'build'/('fw-'+board)
    cmd = ['idf.py','-C',str(ROOT/'firmware'),'-B',str(dest),'-DIDF_TARGET=esp32s3',
           '-DBRIDGE_BOARD='+board, '-DBRIDGE_TOUCH_DIAG='+('ON' if args.touch_diag else 'OFF')]
    # A developer must explicitly choose a port and verify the installed partition
    # table first. Do not print IDF's generic full-flash suggestion as our next step.
    proc = subprocess.Popen([*cmd,'build'],cwd=ROOT,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    summary = False
    for line in proc.stdout:
        if 'Project build complete.' in line:
            summary = True
        if not summary:
            print(line, end='')
    if proc.wait():
        raise SystemExit('Firmware build failed')
    print('Private firmware:',dest/('agora_bridge_'+board.replace('-','_')+'.bin'))
    print('No flashing performed. Verify the partition table first (docs/firmware.md).')


if __name__ == '__main__':
    try:
        main()
    except (OSError,subprocess.CalledProcessError):
        raise SystemExit('Build failed. Check prerequisites, file permissions and SDK downloads (tools/setup_sdk.py --local).') from None
