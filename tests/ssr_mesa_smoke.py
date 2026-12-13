#!/usr/bin/env python3
# Run from the repository root: python3 tests/ssr_mesa_smoke.py
import ctypes as C, pathlib, os
os.environ['EGL_PLATFORM']='surfaceless'
os.environ['MESA_GL_VERSION_OVERRIDE']='3.3'
E=C.CDLL('libEGL.so.1'); G=C.CDLL('libGL.so.1')
P=C.c_void_p; I=C.c_int; U=C.c_uint; F=C.c_float; S=C.c_char_p

def fn(lib,n,rest,args):
 f=getattr(lib,n); f.restype=rest; f.argtypes=args; return f
getdisplay=fn(E,'eglGetDisplay',P,[P]); init=fn(E,'eglInitialize',U,[P,P,P]); bindapi=fn(E,'eglBindAPI',U,[U]); choose=fn(E,'eglChooseConfig',U,[P,P,P,I,P]); ctx=fn(E,'eglCreateContext',P,[P,P,P,P]); surface=fn(E,'eglCreatePbufferSurface',P,[P,P,P]); current=fn(E,'eglMakeCurrent',U,[P,P,P,P]);
d=getdisplay(None); assert init(d,None,None); assert bindapi(0x30A2)
a=(I*13)(0x3033,1,0x3040,8,0x3024,8,0x3023,8,0x3022,8,0x3025,24,0x3038); config=P(); count=I(); assert choose(d,a,C.byref(config),1,C.byref(count)) and count.value
ca=(I*7)(0x3098,3,0x30FB,3,0x30FD,1,0x3038); c=ctx(d,config,None,ca); assert c
sa=(I*5)(0x3057,64,0x3056,64,0x3038); s=surface(d,config,sa); assert s and current(d,s,s,c)
getstr=fn(G,'glGetString',S,[U]); print('GL:',getstr(0x1F02),getstr(0x1F01))
create=fn(G,'glCreateShader',U,[U]); source=fn(G,'glShaderSource',None,[U,I,P,P]); compile=fn(G,'glCompileShader',None,[U]); get=fn(G,'glGetShaderiv',None,[U,U,P]); log=fn(G,'glGetShaderInfoLog',None,[U,I,P,P]); cp=fn(G,'glCreateProgram',U,[]); attach=fn(G,'glAttachShader',None,[U,U]); link=fn(G,'glLinkProgram',None,[U]); gp=fn(G,'glGetProgramiv',None,[U,U,P]); plog=fn(G,'glGetProgramInfoLog',None,[U,I,P,P]);
root=pathlib.Path('assets/shaders'); shaders=[]
for name,typ in [('scene.vert',0x8B31),('scene.frag',0x8B30)]:
 sh=create(typ); src=S((root/name).read_bytes()); source(sh,1,C.byref(src),None); compile(sh); ok=I(); get(sh,0x8B81,C.byref(ok)); buf=C.create_string_buffer(8192); log(sh,8192,None,buf); print(name,ok.value,buf.value.decode()); assert ok.value; shaders.append(sh)
p=cp(); [attach(p,sh) for sh in shaders]; link(p); ok=I(); gp(p,0x8B82,C.byref(ok)); buf=C.create_string_buffer(8192); plog(p,8192,None,buf); print('link',ok.value,buf.value.decode()); assert ok.value
# exercise exact HDR/depth snapshot operations on a matching framebuffer
err=fn(G,'glGetError',U,[]); genfb=fn(G,'glGenFramebuffers',None,[I,P]); bindfb=fn(G,'glBindFramebuffer',None,[U,U]); gentex=fn(G,'glGenTextures',None,[I,P]); bt=fn(G,'glBindTexture',None,[U,U]); tex=fn(G,'glTexImage2D',None,[U,I,I,I,I,I,U,U,P]); tp=fn(G,'glTexParameteri',None,[U,U,I]); ft=fn(G,'glFramebufferTexture2D',None,[U,U,U,U,I]); genrb=fn(G,'glGenRenderbuffers',None,[I,P]); br=fn(G,'glBindRenderbuffer',None,[U,U]); rs=fn(G,'glRenderbufferStorage',None,[U,U,I,I]); fr=fn(G,'glFramebufferRenderbuffer',None,[U,U,U,U]); status=fn(G,'glCheckFramebufferStatus',U,[U]); read=fn(G,'glReadBuffer',None,[U]); copy=fn(G,'glCopyTexSubImage2D',None,[U,I,I,I,I,I,I,I]); mip=fn(G,'glGenerateMipmap',None,[U]); clear=fn(G,'glClear',None,[U]);
fb=U(); genfb(1,C.byref(fb)); bindfb(0x8D40,fb.value); ids=(U*3)(); gentex(3,ids); bt(0x0DE1,ids[0]); tex(0x0DE1,0,0x881A,64,64,0,0x1908,0x1406,None); ft(0x8D40,0x8CE0,0x0DE1,ids[0],0); rb=U(); genrb(1,C.byref(rb)); br(0x8D41,rb.value); rs(0x8D41,0x88F0,64,64); fr(0x8D40,0x821A,0x8D41,rb.value); assert status(0x8D40)==0x8CD5; clear(0x4100); read(0x8CE0)
bt(0x0DE1,ids[1]); tex(0x0DE1,0,0x881A,64,64,0,0x1908,0x1406,None); copy(0x0DE1,0,0,0,0,0,64,64); mip(0x0DE1); assert err()==0
bt(0x0DE1,ids[2]); tex(0x0DE1,0,0x81A6,64,64,0,0x1902,0x1405,None); copy(0x0DE1,0,0,0,0,0,64,64); assert err()==0
print('HDR color copy, mip generation, packed depth-stencil to depth texture copy: PASS')
# Exercise the exact SSR function in a synthetic view-space scene: a red
# opaque plane at eye depth 5, a green IBL fallback and a ray from depth 2.
frag=(root/'scene.frag').read_text(); body=frag[frag.index('float ssrLinearDepth('):frag.index('vec3 evalIBL(')]
vs='''#version 330 core
void main(){ vec2 p=vec2((gl_VertexID==1)?3.0:-1.0,(gl_VertexID==2)?3.0:-1.0);gl_Position=vec4(p,0,1); }'''
fs='''#version 330 core
out vec4 FragColor;
uniform sampler2D uTransmissionDepth,uTransmissionColor;
uniform mat4 uView,uProjection;
uniform int uUseSSR,uSSRSteps;
uniform float testRoughness;
uniform vec3 testRay;
const vec3 vWorldPos=vec3(0,0,-2);
'''+body+'''\nvoid main(){FragColor=vec4(screenReflection(vec3(0,0,1),testRay,testRoughness,vec3(0,1,0)),1);}'''
q=cp()
for code,typ in [(vs,0x8B31),(fs,0x8B30)]:
 sh=create(typ); src=S(code.encode()); source(sh,1,C.byref(src),None); compile(sh); ok=I();get(sh,0x8B81,C.byref(ok));buf=C.create_string_buffer(8192);log(sh,8192,None,buf);assert ok.value,buf.value;attach(q,sh)
link(q);gp(q,0x8B82,C.byref(ok));assert ok.value
use=fn(G,'glUseProgram',None,[U]); loc=fn(G,'glGetUniformLocation',I,[U,S]); ui=fn(G,'glUniform1i',None,[I,I]); uf=fn(G,'glUniform1f',None,[I,F]); u3=fn(G,'glUniform3f',None,[I,F,F,F]); um=fn(G,'glUniformMatrix4fv',None,[I,I,U,P]); at=fn(G,'glActiveTexture',None,[U]); va=fn(G,'glGenVertexArrays',None,[I,P]); bv=fn(G,'glBindVertexArray',None,[U]); draw=fn(G,'glDrawArrays',None,[U,I,I]); vp=fn(G,'glViewport',None,[I,I,I,I]); rp=fn(G,'glReadPixels',None,[I,I,I,I,U,U,P]);
use(q); bindfb(0x8D40,0); vp(0,0,64,64); vao=U();va(1,C.byref(vao));bv(vao.value)
A=-(80.0+0.1)/(80.0-0.1);B=-2*80.0*0.1/(80.0-0.1)
proj=(F*16)(1,0,0,0,0,1,0,0,0,0,A,-1,0,0,B,0); ident=(F*16)(1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1)
for name,mat in [(b'uView',ident),(b'uProjection',proj)]:um(loc(q,name),1,0,mat)
for name,value in [(b'uTransmissionColor',0),(b'uTransmissionDepth',1),(b'uUseSSR',1),(b'uSSRSteps',32)]:ui(loc(q,name),value)
t=(U*2)();gentex(2,t);at(0x84C0);bt(0x0DE1,t[0]);red=(F*(16*16*4))(*([1,0,0,1]*256));tex(0x0DE1,0,0x881A,16,16,0,0x1908,0x1406,red);mip(0x0DE1);tp(0x0DE1,0x2801,0x2703);tp(0x0DE1,0x2800,0x2601)
at(0x84C1);bt(0x0DE1,t[1]);tp(0x0DE1,0x2801,0x2600);tp(0x0DE1,0x2800,0x2600)
def plane(depth):
 data=(F*256)(*([depth]*256));tex(0x0DE1,0,0x81A6,16,16,0,0x1902,0x1406,data)
def check(name,roughness,ray,expected):
 uf(loc(q,b'testRoughness'),roughness);u3(loc(q,b'testRay'),*ray);draw(4,0,3);pixel=(C.c_ubyte*4)();rp(32,32,1,1,0x1908,0x1401,pixel);assert err()==0;print(name,list(pixel));assert pixel[expected]>230 and pixel[1-expected]<25
plane((-A+B/5)*.5+.5);check('Known depth crossing',.1,(.1,0,-1),0);check('Rough surface fallback',.8,(.1,0,-1),1);check('Offscreen fallback',.1,(1,0,0),1)
plane(1);check('Sky depth fallback',.1,(.1,0,-1),1)
