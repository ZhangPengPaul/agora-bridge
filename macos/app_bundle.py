"""Assemble a locally signed, relocatable app. Pairing is never bundled."""
from pathlib import Path
import shutil
import subprocess as sp
import tempfile


def sign(path):
    sp.run(['codesign', '--force', '--sign', '-', '--timestamp=none', path], check=True)


def build_bundle(source, output, compiler, frameworks):
    target = output/'Agora Bridge.app'
    with tempfile.TemporaryDirectory(dir=output) as dirname:
        staging = Path(dirname)
        app = staging/target.name
        contents = app/'Contents'
        resources = contents/'Resources'
        libs = contents/'Frameworks'
        for directory in (resources, libs, contents/'MacOS'):
            directory.mkdir(parents=True)
        shutil.copyfile(source/'Info.plist', contents/'Info.plist')
        sp.run(['plutil', '-lint', contents/'Info.plist'], check=True)
        sp.run([*compiler, '-mmacosx-version-min=14.2', '-fobjc-arc',
                '-Wl,-rpath,@executable_path/../Frameworks', source/'App.mm', source/'DisplayCapture.mm',
                '-framework', 'ScreenCaptureKit', '-framework', 'CoreVideo', '-framework', 'CoreMedia',
                '-framework', 'Security',
                '-framework', 'AppKit', '-framework', 'CoreAudio', '-framework', 'AudioToolbox',
                '-o', contents/'MacOS/AgoraBridge'], check=True)
        icons = staging/'Bridge.iconset'
        icons.mkdir()
        sp.run(['xcrun', 'swift', '-module-cache-path', output/'swift-cache',
                source/'Icon.swift', icons], check=True)
        sp.run(['iconutil', '-c', 'icns', icons, '-o', resources/'Bridge.icns'], check=True)
        for framework in frameworks:
            dst = libs/framework.name
            shutil.copytree(framework, dst, symlinks=True,
                            ignore=shutil.ignore_patterns('Headers', 'Modules', 'PrivateHeaders'))
            sign(dst)
        sign(app)
        sp.run(['codesign', '--verify', '--deep', '--strict', app], check=True)
        if target.is_symlink() or (target.exists() and not (target/'Contents/MacOS/AgoraBridge').is_file()):
            raise SystemExit('Refusing to replace unexpected path in build/')
        if target.exists():
            target.rename(staging/'old.app')
        app.rename(target)
        print('Built:', target)
    return target


def install(app):
    applications = Path.home()/'Applications'
    target = applications/app.name
    if (applications/'CoreS3 Bridge.app').exists() or target.is_symlink() or target.exists():
        raise SystemExit('Already installed. Quit the app and move the old copy aside to upgrade.')
    applications.mkdir(mode=0o700, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=applications) as dirname:
        stage = Path(dirname)/app.name
        shutil.copytree(app, stage, symlinks=True)
        sp.run(['codesign', '--verify', '--deep', '--strict', stage], check=True)
        stage.rename(target)
    print('Installed:', target)
