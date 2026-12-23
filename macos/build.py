"""Build the CLI, optional menu bar app and two-process screen sharing test."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess as sp
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--with-tests', action='store_true')
parser.add_argument('--app', action='store_true', help='Also build the standalone app')
parser.add_argument('--install', action='store_true', help='Install without overwriting an existing app')
args = parser.parse_args()

base = Path(__file__).resolve().parents[1]
src = base/'macos'
output = base/'build'
# Keep both ZIPs and extracted frameworks separate from pre-migration builds.
sdk = output/'rtc'/'agora'
sdk.mkdir(mode=0o700, parents=True, exist_ok=True)
flags, rpaths, frameworks = [], [], []
for name, url, expected in json.loads((src/'sdk.json').read_text()):
    if not url.startswith('https://download.agora.io/swiftpm/'):
        raise SystemExit('Expected the official Agora SDK distribution')
    archive = sdk/(name+'.zip')
    # An interrupted download must not become a cache hit on the next build.
    with tempfile.TemporaryDirectory(dir=sdk) as tmp:
        candidate = archive
        if not archive.is_file():
            candidate = Path(tmp)/archive.name
            sp.run(['curl', '--proto', '=https', '--proto-redir', '=https', '-fsSL', '--max-time',
                    '160', '--retry', '2', url, '-o', str(candidate)], check=True)
        if hashlib.sha256(candidate.read_bytes()).hexdigest() != expected:
            raise SystemExit('SDK checksum mismatch: '+name)
        if candidate != archive:
            candidate.replace(archive)
    framework = sdk/(name+'.xcframework')/'macos-arm64_x86_64'
    if not (framework/(name+'.framework')/name).is_file():
        sp.run(['ditto', '-x', '-k', str(archive), str(sdk)], check=True)
    frameworks.append(framework/(name+'.framework'))
    rpaths.append('-Wl,-rpath,@executable_path/'+str(framework.relative_to(output)))
    # dlopen only when the user explicitly enables screen capture.
    if name != 'AgoraScreenCaptureExtension':
        flags.extend(['-F', str(framework), '-framework', name])
compiler = ['xcrun', 'clang++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror',
            '-Wno-unused-parameter', '-Wno-deprecated-declarations',
            '-framework', 'CoreFoundation', '-framework', 'CoreGraphics', '-framework', 'ImageIO', *flags]
sp.run([*compiler, *rpaths, str(src/'bridge.cpp'), '-framework', 'CoreAudio', '-framework', 'AudioToolbox',
        '-o', str(output/'agora-bridge-cli')], check=True)
if args.with_tests:
    sp.run([*compiler, *rpaths, '-fobjc-arc', str(src.parent/'tests/screen_peer.mm'),
            '-framework', 'AppKit', '-o', str(output/'screen-peer')], check=True)
if args.app or args.install:
    from app_bundle import build_bundle, install
    app = build_bundle(src/'menu', output, compiler, frameworks)
    if args.install:
        install(app)
