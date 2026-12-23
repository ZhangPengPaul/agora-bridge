"""Fetch the pinned ESP32-S31 RTSA + companion AOSL components, not the MyBot firmware."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

URL = 'https://github.com/junlon2006/mybot-esp32s31.git'
REV = '81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb'
STACK = 'components/mybot_stack'
PARTS = ('agora_rtc', 'aosl')
SHA256 = '5849919ae64b434f41ebfd52ea6f4f0d7da4445f221ee24a719a558d386c9f76'
DEST = Path(__file__).resolve().parents[1] / 'build' / 'mosaico-sdk'


def verify(root):
    # The digest includes the build scripts and S31 port, not just the static archive.
    digest = hashlib.sha256()
    if root.is_symlink():
        raise SystemExit('Refusing a linked SDK directory')
    for part in PARTS:
        folder = root / part
        if not folder.is_dir() or folder.is_symlink():
            raise SystemExit('Missing S31 SDK component: ' + part)
        for item in sorted(folder.rglob('*')):
            if item.is_symlink():
                raise SystemExit('Unexpected link in S31 SDK')
            if item.is_file():
                name = item.relative_to(root).as_posix()
                digest.update(name.encode() + b'\0' + hashlib.sha256(item.read_bytes()).digest())
    if digest.hexdigest() != SHA256:
        raise SystemExit('S31 SDK mismatch. Check the pinned revision; move a modified cache aside.')


def install(local=None):
    if DEST.exists() or DEST.is_symlink():
        verify(DEST)
        return
    DEST.parent.mkdir(mode=0o700, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=DEST.parent) as tmp:
        if local is None:
            repo = Path(tmp) / 'repo'
            repo.mkdir()

            def git(*args):
                return subprocess.check_output(['git', '-C', str(repo), *args], text=True).strip()

            git('init', '-q')
            git('remote', 'add', 'origin', URL)
            git('sparse-checkout', 'set', '--no-cone', *('/' + STACK + '/' + p + '/' for p in PARTS))
            git('config', 'remote.origin.promisor', 'true')
            git('config', 'remote.origin.partialclonefilter', 'blob:none')
            git('fetch', '--quiet', '--depth=1', '--no-tags', '--filter=blob:none', 'origin', REV)
            if git('rev-parse', 'FETCH_HEAD') != REV:
                raise SystemExit('Unexpected S31 SDK revision')
            git('checkout', '--detach', '--quiet', REV)
            local = repo / STACK
        verify(local)
        stage = Path(tmp) / 'verified'
        for part in PARTS:
            shutil.copytree(local / part, stage / part, symlinks=True)
        verify(stage)
        stage.rename(DEST)


if __name__ == '__main__':
    os.umask(0o077)
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--local', type=Path, help='Offline path to the pinned components/mybot_stack')
    cli.add_argument('--check', action='store_true', help='Only verify the existing cache')
    args = cli.parse_args()
    try:
        if args.check:
            verify(DEST)
        else:
            install(args.local)
    except (OSError, subprocess.CalledProcessError):
        raise SystemExit('Could not prepare the S31 SDK; see docs/mosaico.md for --local usage.') from None
    print('Verified ESP32-S31 RTSA Lite 1.10.1 (1366494) and matching AOSL')
