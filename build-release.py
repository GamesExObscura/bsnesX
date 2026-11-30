"""Full native Windows release build with fresh objects and a build receipt."""
from pathlib import Path
import argparse
import concurrent.futures
import hashlib
import json
import os
import re
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument('--toolchain', default=r'C:\msys64\mingw64\bin')
parser.add_argument('--jobs', type=int, default=2)
args = parser.parse_args()
source = Path(__file__).resolve().parent
cwd = source / 'bsnes'
toolchain = Path(args.toolchain)
obj = cwd / 'obj-release-clean'
assert not obj.exists(), 'Fresh build required; choose a clean source extraction'
obj.mkdir()
(cwd / 'out').mkdir(exist_ok=True)
logs = obj / 'logs'
logs.mkdir()
env = os.environ.copy()
env['PATH'] = str(toolchain) + os.pathsep + env['PATH']
for name in list(env):
    if name.startswith('BSNESX_NETPLAY_'): del env[name]
units = {'hiro-windows': '../hiro/hiro.cpp', 'ruby': '../ruby/ruby.cpp'}
for makefile in ['GNUmakefile', 'sfc/GNUmakefile', 'gb/GNUmakefile', 'processor/GNUmakefile', 'target-bsnes/GNUmakefile']:
    for line in (cwd / makefile).read_text().splitlines():
        match = re.match(r'^obj/([\w-]+)\.o:\s+(\S+\.(?:cpp|c))', line)
        if not match: continue
        name, unit = match.groups()
        if re.match(r'^gb-(debugger|sm83_disassembler|symbol_hash)$', name): continue
        if name.startswith('processor-') and name not in ['processor-arm7tdmi', 'processor-spc700', 'processor-wdc65816']: continue
        units[name] = unit.replace('$(ui)', 'target-bsnes')
gb_version = re.search(r'^VERSION\s*:=\s*(.*)$', (cwd / 'gb/version.mk').read_text(), re.MULTILINE)[1].strip()
flags = ['-I.', '-I..', '-O2', '-DBUILD_RELEASE', '-fopenmp', '-fno-strict-aliasing', '-fwrapv',
         '-Wno-trigraphs', '-DGB_INTERNAL', '-DGB_DISABLE_DEBUGGER', '-DGB_DISABLE_CHEATS',
         '-D_GNU_SOURCE', '-DGB_VERSION="' + gb_version + '"', '-DNDEBUG', '-Wno-multichar']
commands = {}
def compile_unit(item):
    name, unit = item
    language = ['-x', 'c', '-std=c11'] if unit.endswith('.c') else ['-x', 'c++', '-std=gnu++17']
    extra = ['-DHIRO_WINDOWS'] if name == 'hiro-windows' else []
    if name == 'ruby':
        extra = ['-D' + value for value in ['VIDEO_WGL', 'VIDEO_DIRECT3D', 'VIDEO_DIRECTDRAW', 'VIDEO_GDI',
                  'AUDIO_ASIO', 'AUDIO_WASAPI', 'AUDIO_XAUDIO2', 'AUDIO_DIRECTSOUND', 'AUDIO_WAVEOUT', 'INPUT_WINDOWS']]
    command = [str(toolchain / 'g++.exe'), *language, *flags, *extra, '-c', unit, '-o', f'obj-release-clean/{name}.o']
    commands[name] = command
    with (logs / (name + '.log')).open('w') as log:
        subprocess.run(command, cwd=cwd, env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    print('Compiled ' + name, flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, min(args.jobs, 4))) as pool:
    list(pool.map(compile_unit, units.items()))
resource = [str(toolchain / 'windres.exe'), 'target-bsnes/resource/bsnes.rc', 'obj-release-clean/hiro-resource.o']
subprocess.run(resource, cwd=cwd, env=env, check=True)
objects = [f'obj-release-clean/{name}.o' for name in units] + ['obj-release-clean/hiro-resource.o']
libraries = ['kernel32', 'user32', 'gdi32', 'advapi32', 'ole32', 'comctl32', 'comdlg32', 'uxtheme', 'msimg32',
             'shlwapi', 'dwmapi', 'd3d9', 'ddraw', 'opengl32', 'dsound', 'uuid', 'avrt', 'winmm', 'bcrypt',
             'dinput8', 'dxguid', 'ws2_32', 'shell32', 'winhttp', 'pthread']
link = [str(toolchain / 'g++.exe'), '-o', 'out/bsnesX.exe', *objects, '-fopenmp', '-mthreads',
        '-static', '-static-libgcc', '-static-libstdc++', '-mwindows', *['-l' + lib for lib in libraries]]
subprocess.run(link, cwd=cwd, env=env, check=True)
exe = cwd / 'out/bsnesX.exe'
sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
for token in [b'BSNESX_NETPLAY_TEST', b'BSNESX_NETPLAY_LATENCY', b'netplayTestTick']:
    assert token not in exe.read_bytes(), 'Test automation present in release'
receipt = {'version': '1.2.0', 'fresh_objects': True, 'translation_units': len(units),
           'compiler_version': subprocess.check_output([str(toolchain / 'g++.exe'), '--version'], env=env).decode().splitlines()[0],
           'compiler_sha256': sha(toolchain / 'g++.exe'), 'resource_compiler_sha256': sha(toolchain / 'windres.exe'),
           'compiler_flags': flags, 'commands': commands, 'resource_command': resource, 'link_command': link,
           'test_automation_present': False, 'exe_sha256': sha(exe)}
(source / 'build-receipt.json').write_text(json.dumps(receipt, indent=2))
print(json.dumps({'result': 'release build succeeded', 'fresh_units': len(units), 'sha256': sha(exe)}, indent=2), flush=True)
