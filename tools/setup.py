"""Generate matching private RTC credentials without modifying tracked source."""
import argparse
import getpass
import json
import os
from pathlib import Path
import re
import secrets
import sys
import tempfile

try:
    import yaml
except ImportError:
    raise SystemExit('Use the ESP-IDF Python environment or install PyYAML (python3 -m pip install PyYAML).')

ROOT = Path(__file__).resolve().parents[1]
BOARDS = {'cores3': (320, 208), 'ad35-s3': (480, 288), 'esp-mosaico': (480, 416)}
TOKEN = re.compile(r'00[67][A-Za-z0-9+/=_-]{29,509}')


class ConfigLoader(yaml.SafeLoader):
    def construct_mapping(self, node, deep=False):
        result = super().construct_mapping(node, deep)
        require(len(result) == len(node.value), 'Duplicate fields are not allowed')
        return result


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def mapping(obj, keys):
    require(type(obj) is dict and set(obj) == set(keys.split()), 'Expected exactly: ' + keys)
    return obj


def number(v, limit):
    return type(v) is int and 1 <= v <= limit


def channel():
    return 'mic_' + secrets.token_hex(16)


def check(data, *, renewing=False):
    mapping(data, 'device agora video')
    b = mapping(data['device'], 'board')['board']
    require(isinstance(b,str) and b in BOARDS, 'Select cores3, ad35-s3 or esp-mosaico')
    a = mapping(data['agora'], 'app_id auth_mode channel device_uid mac_uid device_token mac_token')
    require(all(isinstance(a[k], str) for k in ('app_id','channel','device_token','mac_token')),
            'Quote the App ID, channel and token fields')
    require(re.fullmatch('[0-9a-fA-F]{32}',a['app_id']), 'Invalid App ID')
    require(re.fullmatch('[a-zA-Z0-9_.-]{1,63}',a['channel']), 'Invalid channel')
    require(all(number(a[k], 0xffffffff) for k in ('mac_uid','device_uid')) and a['mac_uid'] != a['device_uid'],
            'UIDs must be distinct non-zero uint32 values')
    if a['auth_mode'] == 'token':
        require(a['channel'] != 'auto', 'Specify the channel used to issue the tokens or run --init first')
        require(renewing or (TOKEN.fullmatch(a['mac_token']) and TOKEN.fullmatch(a['device_token'])),
                'Both RTC tokens are required (006/007, 32-512 bytes). Never use an App Certificate.')
    else:
        require(a['auth_mode'] == 'app_id_only' and not a['device_token'] and not a['mac_token'],
                'Use token or explicitly choose app_id_only with empty tokens')
    video = mapping(data['video'], 'enabled fps resolution')
    require(type(video['enabled']) is bool and number(video['fps'],15), 'Use a boolean enabled and 1-15 fps')
    box = video['resolution']
    if box == 'auto':
        box = list(BOARDS[b])
    require(type(box) is list and len(box) == 2 and all(
        number(v,maximum) and v>=64 and v%2==0 for v,maximum in zip(box,BOARDS[b])),
        'Resolution must be even, at least 64 x 64 and fit the board preview')
    return b, box


def private(path):
    return not path.is_symlink() and path.stat().st_uid == os.getuid() and not path.stat().st_mode & 0o077


def load(path):
    require(path.is_file() and private(path) and path.stat().st_size<=8192, 'Require private config file (chmod 600)')
    return yaml.load(path.read_text(encoding='utf-8'), Loader=ConfigLoader)


def write(path, contents):
    require(not path.is_symlink() and (not path.exists() or (path.is_file() and private(path))),
            'Refusing unsafe output file')
    if path.exists() and path.read_text(encoding='utf-8') == contents:
        return
    with tempfile.NamedTemporaryFile(mode='w', encoding='utf-8', dir=path.parent, delete=False) as temp:
        temp.write(contents)
    os.replace(temp.name, path)


def tokens(a):
    require(sys.stdin.isatty(), 'Use an interactive terminal or edit the private YAML file')
    print('Issue RTC tokens for this channel:',a['channel'])
    print('Mac UID:',a['mac_uid'],'  Device UID:',a['device_uid'])
    print('Agora Console: https://console.agora.io/ (Manage credentials → Generate Temp Token)')
    print('Use this channel twice: once for the Mac UID and once for the device UID.')
    print('Temporary tokens: https://docs.agora.io/en/introduction/account')
    print('Token server: https://docs.agora.io/en/realtime-media/rtc/build/authenticate-users/deploy-token-server')
    a['mac_token'] = getpass.getpass('Mac RTC token: ').strip()
    a['device_token'] = getpass.getpass('Device RTC token (repeat only if explicitly UID-independent): ').strip()


def wizard():
    data = yaml.safe_load((ROOT/'config.example.yaml').read_text())
    data['device']['board'] = input('Board [cores3 / ad35-s3 / esp-mosaico] (cores3): ').strip() or 'cores3'
    a = data['agora']
    a['app_id'] = input('Agora App ID: ').strip()
    a['auth_mode'] = input('Authentication [token / app_id_only] (token): ').strip() or 'token'
    a['channel'] = input('Channel (empty = generate a private channel): ').strip() or channel()
    if a['auth_mode']=='token':
        tokens(a)
    return data


def generate(path, out, init=False, refresh=False):
    require(path.resolve() != ROOT/'config.example.yaml', 'Copy the example to a private *.local.yaml file first')
    if init:
        require(not path.is_symlink() and not path.exists(), 'Config already exists. Use --refresh or a different --config.')
        data = wizard()
    else:
        data = load(path)
    b, (w,h) = check(data, renewing=refresh)
    a = data['agora']
    if refresh:
        require(isinstance(a,dict) and a.get('auth_mode')=='token', 'Only token profiles can be refreshed')
        tokens(a)
        check(data)
    auto = a['channel']=='auto'
    if auto:
        a['channel']=channel()
    if init or auto or refresh:
        write(path, yaml.safe_dump(data, sort_keys=False))
    for directory in (out,out/b):
        require(not directory.is_symlink(), 'Refusing linked output directory')
        directory.mkdir(mode=0o700, parents=True, exist_ok=True)
        require(directory.is_dir() and private(directory), 'Require a private directory (0700)')
    dest=out/b
    protected=a['auth_mode']=='token'
    if not protected:
        print('WARNING: App ID only; do not share sensitive screens or voice.',file=sys.stderr)
    fields = {'APP_ID':a['app_id'], 'CHANNEL':a['channel'], 'BOARD_UID':a['device_uid'],
              'MAC_UID':a['mac_uid'], 'USE_TOKEN':int(protected)}
    header = '#pragma once\n' + ''.join('#define MIC_'+k+' '+json.dumps(v)+'\n' for k,v in fields.items())
    header += '#define MIC_TOKEN ' + (json.dumps(a['device_token']) if protected else 'NULL') + '\n'
    v = data['video']
    lines = ['agora-pair-v2', b, a['auth_mode'], 'screen' if v['enabled'] else 'voice', f"{w} {h} {v['fps']}",
             a['app_id'], a['channel'], a['device_uid'], a['mac_uid'], a['mac_token'] or '-']
    write(dest/'mic_local.h',header)
    write(dest/'mac.agorapair','\n'.join(str(x) for x in lines)+'\n')
    print('Configured', b, a['auth_mode'], f'{w}x{h}', 'Mac import:',dest/'mac.agorapair')
    return b


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--config', type=Path, default=ROOT/'config.local.yaml')
    p.add_argument('--out', type=Path, default=ROOT/'build/private')
    g=p.add_mutually_exclusive_group()
    g.add_argument('--init',action='store_true',help='Create a new private YAML configuration interactively')
    g.add_argument('--refresh',action='store_true',help='Replace only the two tokens, keeping channel and UIDs')
    args=p.parse_args()
    generate(args.config,args.out,args.init,args.refresh)


if __name__=='__main__':
    os.umask(0o077)
    try:
        main()
    except (yaml.YAMLError,UnicodeError,TypeError,KeyError,RecursionError):
        raise SystemExit('Invalid YAML; check config.example.yaml') from None
    except ValueError as exc:
        raise SystemExit(str(exc)) from None
    except (OSError, EOFError,KeyboardInterrupt):
        raise SystemExit('Cannot read/write private configuration or input cancelled') from None
