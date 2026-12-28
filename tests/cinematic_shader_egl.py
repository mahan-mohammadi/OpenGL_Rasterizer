#!/usr/bin/env python3
"""Compile/link cinematic post shader on headless Mesa EGL (Linux, no Python deps)."""
import ctypes as C
import os
from pathlib import Path
os.environ.setdefault('EGL_PLATFORM', 'surfaceless')
os.environ.setdefault('LIBGL_ALWAYS_SOFTWARE', '1')
egl = C.CDLL('libEGL.so.1')
gl = C.CDLL('libGL.so.1')
P, I, U = C.c_void_p, C.c_int, C.c_uint

def fn(lib, name, result, *args):
    f = getattr(lib, name); f.restype = result; f.argtypes = args; return f

def main():
    d = fn(egl,'eglGetDisplay',P,P)(None)
    major, minor = I(), I()
    assert fn(egl,'eglInitialize',U,P,C.POINTER(I),C.POINTER(I))(d,C.byref(major),C.byref(minor)), 'EGL init'
    assert fn(egl,'eglBindAPI',U,U)(0x30A2), 'OpenGL API'
    attrs=(I*5)(0x3040,8,0x3033,1,0x3038)
    cfg=P(); count=I()
    assert fn(egl,'eglChooseConfig',U,P,C.POINTER(I),C.POINTER(P),I,C.POINTER(I))(d,attrs,C.byref(cfg),1,C.byref(count)) and count.value
    ctxattrs=(I*7)(0x3098,3,0x30FB,3,0x30FD,1,0x3038)
    ctx=fn(egl,'eglCreateContext',P,P,P,P,C.POINTER(I))(d,cfg,None,ctxattrs)
    assert ctx and fn(egl,'eglMakeCurrent',U,P,P,P,P)(d,None,None,ctx), 'OpenGL 3.3 core'
    root=Path(__file__).resolve().parents[1]/'assets/shaders'
    create=fn(gl,'glCreateShader',U,U); source=fn(gl,'glShaderSource',None,U,I,C.POINTER(C.c_char_p),C.POINTER(I))
    compile_=fn(gl,'glCompileShader',None,U); get=fn(gl,'glGetShaderiv',None,U,U,C.POINTER(I)); log=fn(gl,'glGetShaderInfoLog',None,U,I,C.POINTER(I),P)
    prog=fn(gl,'glCreateProgram',U)()
    for name,kind in [('fullscreen.vert',0x8B31),('postprocess.frag',0x8B30)]:
        shader=create(kind); src=C.c_char_p((root/name).read_bytes()); source(shader,1,C.byref(src),None); compile_(shader)
        status=I(); get(shader,0x8B81,C.byref(status)); buf=C.create_string_buffer(16384); log(shader,len(buf),None,buf)
        assert status.value, f'{name}: {buf.value.decode()}'
        fn(gl,'glAttachShader',None,U,U)(prog,shader); print('PASS compile',name)
    fn(gl,'glLinkProgram',None,U)(prog); status=I(); fn(gl,'glGetProgramiv',None,U,U,C.POINTER(I))(prog,0x8B82,C.byref(status)); buf=C.create_string_buffer(16384); fn(gl,'glGetProgramInfoLog',None,U,I,C.POINTER(I),P)(prog,len(buf),None,buf)
    assert status.value, buf.value.decode(); print('PASS link cinematic program')
    fn(egl,'eglTerminate',U,P)(d)

if __name__=='__main__': main()
