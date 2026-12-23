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
    fw.add_argument('--board', choices=['cores3','ad35-s3','esp-mosaico'], help='Optional check against the YAML board')
    fw.add_argument('--touch-diag', action='store_true', help='AD35-S3 only, never trace during Wi-Fi setup')
    modes.add_parser('mosaico-self-test', help='Offline Mosaico hardware test, no Wi-Fi or RTC credentials')
    args = cli.parse_args()
    if args.target == 'macos':
        cmd = [sys.executable, '-B', 'macos/build.py', '--app']
        if args.with_tests:
            cmd.append('--with-tests')
        subprocess.run(cmd, cwd=ROOT, check=True)
        return

    if args.target == 'mosaico-self-test':
        if not os.environ.get('IDF_PATH'):
            raise SystemExit('Activate ESP-IDF 6.1.x first.')
        build_firmware('esp-mosaico', self_test=True)
        return

    from setup import check, generate, load, yaml
    try:
        board, _ = check(load(args.config))
        if args.board and args.board != board:
            raise SystemExit('Board does not match config. No build started.')
        if args.touch_diag and board != 'ad35-s3':
            raise SystemExit('Touch tracing is for AD35-S3 only.')
        if not os.environ.get('IDF_PATH'):
            raise SystemExit('Activate ESP-IDF 6.1.x for ESP-Mosaico or 5.4.1 for ESP32-S3.')
        if generate(args.config, ROOT/'build/private') != board:
            raise SystemExit('Configuration changed while preparing the build; retry.')
    except (yaml.YAMLError, UnicodeError, TypeError, KeyError, RecursionError):
        raise SystemExit('Invalid local configuration, see config.example.yaml') from None
    except ValueError as e:
        raise SystemExit(str(e)) from None
    build_firmware(board, touch_diag=args.touch_diag)


def build_firmware(board, *, touch_diag=False, self_test=False):
    project = ROOT/'firmware'
    dest = ROOT/'build'/('fw-'+board+('-self-test' if self_test else ''))
    cmd = ['idf.py']
    if board == 'esp-mosaico':
        if not (Path(os.environ['IDF_PATH'])/'components/soc/esp32s31').is_dir():
            raise SystemExit('ESP-Mosaico requires ESP-IDF 6.1.x with esp32s31 support.')
        if not self_test:
            import mosaico_sdk
            mosaico_sdk.install()
        project = project/'boards'/board
        cmd += ['--preview','-DIDF_TARGET=esp32s31','-DBRIDGE_SELF_TEST='+('ON' if self_test else 'OFF')]
    else:
        import setup_sdk
        setup_sdk.install()
        cmd += ['-DIDF_TARGET=esp32s3','-DBRIDGE_TOUCH_DIAG='+('ON' if touch_diag else 'OFF')]
    cmd += ['-C',str(project),'-B',str(dest),'-DBRIDGE_BOARD='+board]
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
    if self_test:
        print('Local self-test:',dest/'agora_bridge_mosaico_self_test.bin')
    else:
        print('Private firmware:',dest/('agora_bridge_'+board.replace('-','_')+'.bin'))
    print('No flashing performed. Verify the partition table first (docs/firmware.md).')


if __name__ == '__main__':
    try:
        main()
    except (OSError,subprocess.CalledProcessError):
        raise SystemExit('Build failed. Check prerequisites, file permissions and SDK downloads (docs/firmware.md).') from None
