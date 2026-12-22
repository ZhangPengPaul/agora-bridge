"""Fetch only the RTSA Lite 1270872 companion AOSL tree, not the MyBot app."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
URL = 'https://github.com/junlon2006/mybot-esp32.git'
REV = 'a5f5393b664125579a202e0d567a240fc0288dfd'
SUBDIR = 'components/mybot_stack/aosl'
TREE = '757510425d9e4d7a3e196313dc96fecbe7f46e42'
DIGEST = '96733b2bc9ca5d46822bbcc5e290b6cd7e38677169eec15fd8106092b43b8c1f'
DEST = ROOT / 'build/aosl-source'


def sources(base):
    for item in sorted(base.rglob('*')):
        name = item.relative_to(base).as_posix()
        if (name in ('LICENSE', 'cmake/build.cmake', 'test/aosl_test.c') or
            name.startswith(('kernel/', 'lib/', 'mm/', 'net/', 'include/', 'platform/include/',
                             'platform/src/esp32-s3/')) and '/idf-proj/' not in name):
            if item.is_symlink():
                raise SystemExit('Unexpected link in SDK')
            if item.is_file():
                yield name, item


def digest(folder):
    h = hashlib.sha256()
    for name, path in sources(folder):
        h.update(name.encode() + b'\0' + hashlib.sha256(path.read_bytes()).digest())
    return h.hexdigest()


def check(folder):
    if folder.is_symlink() or not folder.is_dir() or digest(folder) != DIGEST:
        raise SystemExit('AOSL mismatch. Check the pinned version; move a modified cache aside before retrying.')


def install(local=None):
    if DEST.exists() or DEST.is_symlink():
        check(DEST)
        return
    DEST.parent.mkdir(exist_ok=True, mode=0o700)
    with tempfile.TemporaryDirectory(dir=DEST.parent) as tmp:
        if local is None:
            repo = Path(tmp) / 'repo'

            def git(*args):
                return subprocess.check_output(['git', '-C', str(repo), *args], text=True).strip()

            repo.mkdir()
            git('init', '-q')
            git('remote', 'add', 'origin', URL)
            git('sparse-checkout', 'set', '--no-cone', '/' + SUBDIR + '/')
            git('config', 'remote.origin.promisor', 'true')
            git('config', 'remote.origin.partialclonefilter', 'blob:none')
            git('fetch', '--quiet', '--depth=1', '--no-tags', '--filter=blob:none', 'origin', REV)
            if git('rev-parse', 'FETCH_HEAD') != REV or git('rev-parse', REV + ':' + SUBDIR) != TREE:
                raise SystemExit('Wrong SDK revision')
            git('checkout', '--detach', '--quiet', REV)
            local = repo / SUBDIR
        check(local)
        stage = Path(tmp) / 'verified'
        for name, src in sources(local):
            path = stage / name
            path.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, path)
        check(stage)
        stage.rename(DEST)


if __name__ == '__main__':
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--local', type=Path, help='Use an existing, unmodified AOSL source directory offline')
    try:
        install(parser.parse_args().local)
    except (OSError, subprocess.CalledProcessError):
        raise SystemExit('AOSL download failed; use --local /path/to/components/mybot_stack/aosl (see docs/firmware.md).') from None
    print('Verified ESP32-S3 AOSL for RTSA Lite 1.10.1 (1270872)')
