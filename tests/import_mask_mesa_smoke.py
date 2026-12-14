#!/usr/bin/env python3
# Reuse the EGL setup from the reflection smoke test, without executing its cases.
from pathlib import Path
setup = Path('tests/ssr_mesa_smoke.py').read_text().split("root=pathlib.Path('assets/shaders')")[0]
exec(setup)
for name in ('depth', 'point_depth', 'depth_normal'):
    program=cp()
    for suffix, typ in (('vert',0x8B31),('frag',0x8B30)):
        shader=create(typ)
        src=S(Path(f'assets/shaders/{name}.{suffix}').read_bytes())
        source(shader,1,C.byref(src),None); compile(shader)
        ok=I(); get(shader,0x8B81,C.byref(ok)); buf=C.create_string_buffer(8192); log(shader,8192,None,buf)
        assert ok.value,buf.value
        attach(program,shader)
    link(program); gp(program,0x8B82,C.byref(ok)); buf=C.create_string_buffer(8192); plog(program,8192,None,buf)
    assert ok.value,buf.value
    print(name,'mask shader compile/link: PASS')
