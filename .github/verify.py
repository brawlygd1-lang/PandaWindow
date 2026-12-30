import hashlib, json, pathlib, struct, zipfile
for platform in ['Android64','Win64']:
    modid='lukas.panda-pulse'
    dest=pathlib.Path('downloads',platform)
    f=dest/(modid+'.geode')
    with zipfile.ZipFile(f) as z:
        assert not z.testzip()
        assert 'logo.png' in z.namelist()
        meta=json.loads(z.read('mod.json'))
        assert meta['id']==modid and meta['version']=='v1.0.0' and meta['geode']=='6.1.0'
        if platform=='Android64':
            b=z.read(modid+'.android64.so')
            assert b[:5]==b'\x7fELF\x02' and struct.unpack_from('<H',b,18)[0]==183
        else:
            b=z.read(modid+'.dll')
            pe=struct.unpack_from('<I',b,60)[0]
            assert b[:2]==b'MZ' and b[pe:pe+6]==b'PE\0\0d\x86'
        assert b'dev.pulsoid.net' in b and b'data:heart_rate:read' in b
    print(platform, hashlib.sha256(f.read_bytes()).hexdigest())
    with zipfile.ZipFile(dest.parent/('PandaPulse_'+platform+'.zip'),'w') as z:
        z.write(f, f.name)
