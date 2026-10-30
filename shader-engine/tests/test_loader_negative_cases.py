#!/usr/bin/env python3
"""M0 negative fixtures. Runs each scenario in a new JVM due to immutable pack snapshot."""
from pathlib import Path
import io
import shutil
import subprocess
import tempfile
import warnings
from zipfile import ZipFile, ZIP_DEFLATED

root=Path(__file__).resolve().parents[1]
baseline=root/'dist/PrismaNative-Natural-v0.3.zip'
with ZipFile(baseline) as z:
    original={n:z.read(n) for n in z.namelist()}

def make_zip(path, entries):
    with ZipFile(path,'w',ZIP_DEFLATED) as z:
        for n,v in entries:
            z.writestr(n,v)

with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp)
    classes=tmp/'classes'
    classes.mkdir()
    subprocess.run(['javac','--release','21','-d',str(classes),
                    str(root/'src/main/java/org/pad7/prismanative/NativePackSource.java'),
                    str(root/'tests/NativePackSourceTest.java')],check=True)
    def run_case(name, config=None, entries=None, zip_corrupt=False, expected='disabled'):
        game=tmp/name
        (game/'config').mkdir(parents=True)
        (game/'shaderpacks').mkdir()
        if config is not None:
            (game/'config/prismanative.properties').write_bytes(config)
        if entries is not None:
            path=game/'shaderpacks/test.zip'
            if zip_corrupt:
                path.write_bytes(b'not a zip at all')
            else:
                make_zip(path,entries)
        result=subprocess.run(['java','-cp',str(classes),
                               'org.pad7.prismanative.NativePackSourceTest',
                               str(game),expected],
                              capture_output=True,text=True)
        if result.returncode:
            raise RuntimeError(f'{name}: {result.stdout}\n{result.stderr}')
        print('PASS loader case:',name)
    valid=b'enabled=true\npack=test.zip\n'
    run_case('missing-config')
    run_case('explicitly-disabled',b'enabled=false\npack=test.zip\n',list(original.items()))
    run_case('valid-pack',valid,list(original.items()),expected='enabled')
    bad=original.copy()
    bad['prisma-pack.properties']=b'format=1\ntarget=wrong-backend\n'
    run_case('bad-manifest',valid,list(bad.items()))
    bad=original.copy()
    bad['shaders/basic/terrain/terrain.fsh']=b'\n#version 450\nvoid main(){}'
    run_case('leading-blank-before-version',valid,list(bad.items()))
    bad=original.copy()
    bad['shaders/basic/terrain/terrain.fsh']=b'#version 450\n' + b'a'*((256*1024)+50)
    run_case('oversized-shader',valid,list(bad.items()))
    bad=original.copy()
    bad['shaders/basic/terrain/terrain.fsh']=b'#version 450\n\xff\xf0\n'
    run_case('malformed-utf8',valid,list(bad.items()))
    run_case('malformed-unicode-property',b'enabled=true\npack=\\uZZZZ.zip\n',list(original.items()))
    run_case('oversized-config',b'enabled=true\n'+b'x'*10000,list(original.items()))
    run_case('corrupt-zip',valid,list(original.items()),zip_corrupt=True)
    run_case('path-traversal',valid,[*original.items(),('../escape.txt',b'X')])
    run_case('missing-stage',valid,[(n,v) for n,v in original.items() if not n.endswith('.fsh')])
    with warnings.catch_warnings():
        warnings.simplefilter('ignore')
        run_case('duplicate-entry',valid,[*original.items(),('shaders/basic/terrain/terrain.vsh',original['shaders/basic/terrain/terrain.vsh'])])
print('PASS all M0 loader negative cases')
