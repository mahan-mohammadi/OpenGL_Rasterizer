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
frag=(root/'scene.frag').read_text(); body=frag[frag.index('float ssrLinearDepth('):frag.index('vec3 localReflection(')]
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
# At the known hit (pixel x=8), a large depth discontinuity in a
# neighboring pixel should no longer contribute a spurious HDR reflection.
near_depth=(-A+B/5)*.5+.5
far_depth=(-A+B/10)*.5+.5
def cliff(left_depth):
 data=(F*256)(*[left_depth if x<8 else near_depth for y in range(16) for x in range(16)])
 tex(0x0DE1,0,0x81A6,16,16,0,0x1902,0x1406,data)
cliff(far_depth);check('Depth silhouette fallback',.1,(.1,0,-1),1)
cliff(1);check('Sky silhouette fallback',.1,(.1,0,-1),1)
# A small, continuous depth slope must not be mistaken for a silhouette.
data=(F*256)(*[(-A+B/(5.0+0.01*(x-8)))*.5+.5 for y in range(16) for x in range(16)])
tex(0x0DE1,0,0x81A6,16,16,0,0x1902,0x1406,data)
check('Continuous sloped surface hit',.1,(.1,0,-1),0)
# The clipped projected segment must retain intersections before leaving the
# screen, even when the endpoint itself is outside the viewport.
plane(near_depth)
for steps in (8,16,32,64):
 ui(loc(q,b'uSSRSteps'),steps)
 check(f'Projected ray, {steps} steps',.1,(.1,0,-1),0)
# This ray exits the screen after intersecting the depth-5 plane.
ui(loc(q,b'uSSRSteps'),32)
plane((-A+B/3.2)*.5+.5)
check('Hit before offscreen endpoint',.1,(1.4,0,-1),0)
# A depth cliff three pixels away should yield a soft confidence reduction,
# not the binary full-strength reflection of a one-pixel neighborhood.
data=(F*256)(*[far_depth if x<6 else near_depth for y in range(16) for x in range(16)])
tex(0x0DE1,0,0x81A6,16,16,0,0x1902,0x1406,data)
uf(loc(q,b'testRoughness'),.1);u3(loc(q,b'testRay'),.1,0,-1);draw(4,0,3)
pixel=(C.c_ubyte*4)();rp(32,32,1,1,0x1908,0x1401,pixel)
print('Wide silhouette feather',list(pixel));assert err()==0 and 30<pixel[0]<180 and 70<pixel[1]<225

# Planar reflection: the production vertex shader clips the wrong half-space,
# and a reflected view reverses winding. Test rasterization and projective
# sampling using an HDR target, not a pre-populated reflection image.
def program(vsource, fsource):
 p=cp()
 for code,typ in [(vsource,0x8B31),(fsource,0x8B30)]:
  sh=create(typ); src=S(code.encode()); source(sh,1,C.byref(src),None); compile(sh)
  ok=I();get(sh,0x8B81,C.byref(ok));buf=C.create_string_buffer(8192);log(sh,8192,None,buf);assert ok.value,buf.value;attach(p,sh)
 link(p);gp(p,0x8B82,C.byref(ok));assert ok.value
 return p
capture=program((root/'scene.vert').read_text(),'''#version 330 core
in vec3 vWorldPos; out vec4 FragColor;
void main(){FragColor=vec4(vWorldPos.y>0.0?vec3(1,0,0):vec3(0,0,1),1);}''')
# Two CCW triangles: above and below y=0. Only the upper one is reflected.
verts=(F*18)(-.6,.2,0,.6,.2,0,0,.8,0, -.6,-.8,0,.6,-.8,0,0,-.2,0)
gb=fn(G,'glGenBuffers',None,[I,P]); bb=fn(G,'glBindBuffer',None,[U,U]); bd=fn(G,'glBufferData',None,[U,C.c_ssize_t,P,U]); attr=fn(G,'glVertexAttribPointer',None,[U,I,U,U,I,P]); ena=fn(G,'glEnableVertexAttribArray',None,[U]); enable=fn(G,'glEnable',None,[U]); disable=fn(G,'glDisable',None,[U]); front=fn(G,'glFrontFace',None,[U]); cc=fn(G,'glClearColor',None,[F,F,F,F]); cull=fn(G,'glCullFace',None,[U]);
vbo=U();gb(1,C.byref(vbo));bb(0x8892,vbo.value);bd(0x8892,C.sizeof(verts),verts,0x88E4);attr(0,3,0x1406,0,0,None);ena(0)
mirror=(F*16)(1,0,0,0,0,-1,0,0,0,0,1,0,0,0,0,1)
use(capture)
for name,mat in [(b'uModel',ident),(b'uView',mirror),(b'uProjection',ident)]:um(loc(capture,name),1,0,mat)
ui(loc(capture,b'uCaptureClip'),1)
bindfb(0x8D40,fb.value);vp(0,0,64,64);cc(0,0,0,1);clear(0x4100)
enable(0x3000);enable(0x0B44);cull(0x0405);front(0x0900);draw(4,0,6)
def sample(x,y):
 pixel=(C.c_ubyte*4)();rp(x,y,1,1,0x1908,0x1401,pixel);return list(pixel)
assert sample(32,18)[0]>230, sample(32,18)
assert sample(32,46)[:3]==[0,0,0], sample(32,46)
disable(0x3000);disable(0x0B44);front(0x0901);bindfb(0x8D40,0)
at(0x84C0);bt(0x0DE1,ids[0]);mip(0x0DE1);tp(0x0DE1,0x2801,0x2703);tp(0x0DE1,0x2800,0x2601)
print('Planar mirrored winding, world-plane clip, HDR capture: PASS')
planar_body=frag[frag.index('vec3 planarReflection('):frag.index('float ssrLinearDepth(')]
planar=program(vs,'''#version 330 core
out vec4 FragColor;
uniform sampler2D uTransmissionColor;
uniform int uUsePlanar;
uniform mat4 uPlanarVP;
uniform float uPlanarMaxLod;
uniform vec3 vWorldPos;
'''+planar_body+'''\nvoid main(){FragColor=vec4(planarReflection(vec3(0,1,0),0.04),1);}''')
use(planar);ui(loc(planar,b'uTransmissionColor'),0);ui(loc(planar,b'uUsePlanar'),1);um(loc(planar,b'uPlanarVP'),1,0,ident);uf(loc(planar,b'uPlanarMaxLod'),6)
u3(loc(planar,b'vWorldPos'),0,-.45,0);draw(4,0,3);assert sample(32,32)[0]>230
u3(loc(planar,b'vWorldPos'),2,0,0);draw(4,0,3);assert sample(32,32)[1]>230
ui(loc(planar,b'uUsePlanar'),0);u3(loc(planar,b'vWorldPos'),0,-.45,0);draw(4,0,3);assert sample(32,32)[1]>230
assert err()==0
print('Planar projective sampling, out-of-bounds and disabled fallbacks: PASS')

# Probe sampling: six distinct HDR face colors. An off-center surface ray
# must select +Z after box correction, rather than the uncorrected +X face.
probe_body=frag[frag.index('vec3 localReflection('):frag.index('vec3 evalIBL(')]
probe=program(vs,'''#version 330 core
out vec4 FragColor;
uniform samplerCube uPointShadowMap3;
uniform int uUseProbe;
uniform vec3 uProbeCenter,uProbeMin,uProbeMax,testPosition,testDirection;
uniform float uProbeBlend,testRoughness;
const float MAX_REFLECTION_LOD=4.0;
'''+probe_body+'''
void main(){FragColor=vec4(localReflection(testPosition,testDirection,testRoughness,vec3(0,1,0)),1);}
''')
cube=U();gentex(1,C.byref(cube));at(0x84C0);bt(0x8513,cube.value)
colors=[(1,0,0,1),(1,1,0,1),(0,1,1,1),(1,0,1,1),(0,0,1,1),(.2,.2,.2,1)]
for face,color in enumerate(colors):
 data=(F*(16*16*4))(*(color*256));tex(0x8515+face,0,0x881A,16,16,0,0x1908,0x1406,data)
for axis in (0x2802,0x2803,0x8072):tp(0x8513,axis,0x812F)
tp(0x8513,0x2801,0x2703);tp(0x8513,0x2800,0x2601);mip(0x8513)
use(probe);ui(loc(probe,b'uPointShadowMap3'),0);ui(loc(probe,b'uUseProbe'),1)
u3(loc(probe,b'uProbeCenter'),1.5,0,0);u3(loc(probe,b'uProbeMin'),-2,-2,-2);u3(loc(probe,b'uProbeMax'),2,2,2)
u3(loc(probe,b'testPosition'),0,0,1.5);u3(loc(probe,b'testDirection'),1,0,0);uf(loc(probe,b'uProbeBlend'),.5);uf(loc(probe,b'testRoughness'),0)
draw(4,0,3);px=sample(32,32);assert px[2]>230 and px[0]<25,px
u3(loc(probe,b'testPosition'),0,0,2.1);draw(4,0,3);assert sample(32,32)[1]>230
u3(loc(probe,b'testPosition'),0,0,1.75);draw(4,0,3);px=sample(32,32);assert 100<px[1]<155 and 100<px[2]<155,px
ui(loc(probe,b'uUseProbe'),0);u3(loc(probe,b'testPosition'),0,0,1.5);draw(4,0,3);assert sample(32,32)[1]>230
assert err()==0
print('Probe box projection, boundary blend and disabled/outside fallback: PASS')
# Exercise the exact GGX filter shader, using a constant HDR environment.
filter_vs='''#version 330 core
out vec3 vWorldPos;
void main(){vec2 p=vec2(gl_VertexID==1?3.0:-1.0,gl_VertexID==2?3.0:-1.0);gl_Position=vec4(p,0,1);vWorldPos=vec3(1,0,0);}
'''
filter_program=program(filter_vs,(root/'prefilter_env.frag').read_text())
for face in range(6):
 data=(F*(16*16*4))(*([2.0,.5,.25,1.0]*256));tex(0x8515+face,0,0x881A,16,16,0,0x1908,0x1406,data)
mip(0x8513);use(filter_program);ui(loc(filter_program,b'uEnvironmentMap'),0);ui(loc(filter_program,b'uProbeFilter'),1);uf(loc(filter_program,b'uResolution'),16)
bindfb(0x8D40,fb.value);vp(0,0,64,64)
for rough in (0,.25,.5,.75,1):
 uf(loc(filter_program,b'uRoughness'),rough);draw(4,0,3);pixel=(F*4)();rp(32,32,1,1,0x1908,0x1406,pixel)
 assert all(abs(pixel[i]-v)<.02 for i,v in enumerate((2,.5,.25,1))),list(pixel)
assert err()==0
print('GGX probe filtering preserves constant HDR radiance at all five roughness levels: PASS')

# Dedicated raster SSR: real reduction passes (including odd-size padding),
# trace radiance/confidence, and replacement of only the fallback specular.
import math
fullscreen=(root/'fullscreen.vert').read_text()
reduce_p=program(fullscreen,(root/'ssr_hiz.frag').read_text())
trace_p=program(fullscreen,(root/'ssr_trace.frag').read_text())
compose_p=program(fullscreen,(root/'ssr_composite.frag').read_text())
w,h=33,35; pw,ph=64,64; levels=7
textures=(U*8)();gentex(8,textures)
def upload(index,width,height,values=None,fmt=0x881A,level=0):
 at(0x84C0);bt(0x0DE1,textures[index]);channels=1 if fmt==0x822E else 4
 values=(F*(width*height*channels))(*values) if values is not None else None
 tex(0x0DE1,level,fmt,width,height,0,0x1903 if channels==1 else 0x1908,0x1406,values)
 tp(0x0DE1,0x2801,0x2600);tp(0x0DE1,0x2800,0x2600);tp(0x0DE1,0x2802,0x812F);tp(0x0DE1,0x2803,0x812F)
def unit(i,index):at(0x84C0+i);bt(0x0DE1,textures[index])
def depth_at(z):return (-A+B/z)*.5+.5
# Receiver near left of center, normal chosen to reflect into a red far plane.
rx,ry=13,17
u=((rx+.5)/w*2-1); v=((ry+.5)/h*2-1)
def norm(p):
 l=math.sqrt(sum(x*x for x in p));return tuple(x/l for x in p)
incoming=norm((u,v,-1)); outgoing=norm((.65,0,-1)); receiver=norm(tuple(a-b for a,b in zip(outgoing,incoming)))
# Choose the hemisphere facing the eye.
if sum(a*b for a,b in zip(receiver,incoming))>0:receiver=tuple(-x for x in receiver)
def is_receiver(x,y):return abs(x-rx)<=1 and abs(y-ry)<=1
upload(0,w,h,[depth_at(2 if is_receiver(x,y) else 5) for y in range(h) for x in range(w)],0x822E)
upload(1,w,h,[c for y in range(h) for x in range(w) for c in ((*receiver,.08) if is_receiver(x,y) else (0,0,1,-.3))])
upload(2,w,h,[c for y in range(h) for x in range(w) for c in ((.1,.5,.1,1) if is_receiver(x,y) else (2,0,0,1))]);unit(0,2);mip(0x0DE1);tp(0x0DE1,0x2801,0x2703)
for i in range(levels):upload(3,max(1,pw>>i),max(1,ph>>i),fmt=0x822E,level=i)
unit(0,3);tp(0x0DE1,0x813D,levels-1);tp(0x0DE1,0x2801,0x2700)
upload(4,pw,ph,fmt=0x822E);upload(5,(w+1)//2,(h+1)//2)
upload(6,w,h,[0,.4,0,0]*(w*h));upload(7,w,h,[.5,.5,.5,0]*(w*h))
work=U();genfb(1,C.byref(work));bindfb(0x8D40,work.value)
ft(0x8D40,0x8CE0,0x0DE1,textures[4],0);assert status(0x8D40)==0x8CD5
use(reduce_p);ui(loc(reduce_p,b'uSource'),0)
for level in range(levels):
 lw,lh=max(1,pw>>level),max(1,ph>>level);vp(0,0,lw,lh);unit(0,0 if level==0 else 3);ui(loc(reduce_p,b'uLevel'),level-1);draw(4,0,3)
 if level==0:
  px=F();rp(w,h,1,1,0x1903,0x1406,C.byref(px));assert abs(px.value-1)<1e-6
 if level==levels-1:
  px=F();rp(0,0,1,1,0x1903,0x1406,C.byref(px));assert abs(px.value-depth_at(2))<1e-5,px.value
 unit(0,3);copy(0x0DE1,level,0,0,0,0,lw,lh)
assert err()==0
print('Dedicated Hi-Z: conservative min reduction and odd-size sky padding: PASS')
# Inverse projection, column-major, matching the test's perspective matrix.
inv=(F*16)(1,0,0,0,0,1,0,0,0,0,0,1/B,0,0,-1,A/B)
ft(0x8D40,0x8CE0,0x0DE1,textures[5],0);assert status(0x8D40)==0x8CD5
vp(0,0,(w+1)//2,(h+1)//2);use(trace_p)
for i,name in enumerate((b'uDepth',b'uNormal',b'uHDR',b'uHiZ')):unit(i,i);ui(loc(trace_p,name),i)
um(loc(trace_p,b'uProjection'),1,0,proj);um(loc(trace_p,b'uInvProjection'),1,0,inv);ui(loc(trace_p,b'uMaxLevel'),levels-1);ui(loc(trace_p,b'uSteps'),32)
draw(4,0,3);px=(F*4)();rp(rx//2,ry//2,1,1,0x1908,0x1406,px);print('Dedicated trace receiver:',list(px));assert px[0]>.3 and px[3]>.3
rp(0,0,1,1,0x1908,0x1406,px);assert all(abs(x)<1e-5 for x in px),list(px)
assert err()==0
print('Dedicated trace: valid HDR hit and excluded planar/rough receiver: PASS')
# Compose into independent MRTs, not any of the sampled textures.
outputs=(U*2)();gentex(2,outputs)
for i in range(2):
 at(0x84C0);bt(0x0DE1,outputs[i]);tex(0x0DE1,0,0x881A,w,h,0,0x1908,0x1406,None);ft(0x8D40,0x8CE0+i,0x0DE1,outputs[i],0)
draw_buffers=fn(G,'glDrawBuffers',None,[I,P]);draw_buffers(2,(U*2)(0x8CE0,0x8CE1));assert status(0x8D40)==0x8CD5
use(compose_p);vp(0,0,w,h)
for i,(name,index) in enumerate(zip((b'uHDR',b'uDepth',b'uNormal',b'uFallback',b'uFactor',b'uReflection'),(2,0,1,6,7,5))):unit(i,index);ui(loc(compose_p,name),i)
um(loc(compose_p,b'uProjection'),1,0,proj);uf(loc(compose_p,b'uBloomThreshold'),.1);draw(4,0,3)
rp(rx,ry,1,1,0x1908,0x1406,px);print('Dedicated composite receiver:',list(px));assert px[0]>.2 and px[1]<.5 and abs(px[2]-.1)<.01
rp(0,0,1,1,0x1908,0x1406,px);assert abs(px[0]-2)<.01 and px[1]<.01
assert err()==0
print('Dedicated composite: replacement, preserved direct color and planar exclusion: PASS')

# Temporal pass: use independent HDR history and geometry outputs, as the
# production ping-pong pass does. A flat receiver makes expected blending exact.
temporal_p=program(fullscreen,(root/'ssr_temporal.frag').read_text())
w,h=9,9; hw,hh=5,5
upload(0,w,h,[depth_at(2)]*(w*h),0x822E)
upload(1,w,h,[0,0,1,.4]*(w*h))
current_values=[.4,.2,.1,.5]*(hw*hh)
# A compatible neighbor widens the local envelope to admit valid history.
current_values[4*(2*hw+3):4*(2*hw+3)+4]=[.8,.4,.2,.5]
upload(5,hw,hh,current_values)
upload(6,hw,hh,[.7,.35,.175,.5]*(hw*hh))
upload(7,hw,hh,[0,0,2,.4]*(hw*hh))
for i in range(2):
 at(0x84C0);bt(0x0DE1,outputs[i]);tex(0x0DE1,0,0x881A,hw,hh,0,0x1908,0x1406,None)
assert status(0x8D40)==0x8CD5
vp(0,0,hw,hh);use(temporal_p)
for i,(name,index) in enumerate(zip((b'uCurrent',b'uDepth',b'uNormal',b'uHistory',b'uHistoryGeometry'),(5,0,1,6,7))):unit(i,index);ui(loc(temporal_p,name),i)
for name,mat in [(b'uInvProjection',inv),(b'uInvView',ident),(b'uPrevView',ident),(b'uPrevProjection',proj)]:um(loc(temporal_p,name),1,0,mat)
def temporal_sample(valid=1,x=2,y=2):
 unit(0,5)
 ui(loc(temporal_p,b'uHistoryValid'),valid);draw(4,0,3);rp(x,y,1,1,0x1908,0x1406,px);assert err()==0;return list(px)
def close(a,b,t=.01):return all(abs(x-y)<t for x,y in zip(a,b))
assert close(temporal_sample(0),[.4,.2,.1,.5])
blend=temporal_sample();assert .55<blend[0]<.7,blend
print('Temporal: cold start and valid history accumulation: PASS',blend)
# Reject depth/normal/roughness mismatches, and reject missing current hits.
for metadata in ([0,0,5,.4],[1,0,2,.4],[0,0,2,.1]):
 upload(7,hw,hh,metadata*(hw*hh));unit(4,7)
 assert close(temporal_sample(),[.4,.2,.1,.5])
print('Temporal: disocclusion, normal and roughness rejection: PASS')
upload(7,hw,hh,[0,0,2,.4]*(hw*hh));unit(4,7)
upload(6,hw,hh,[50,50,50,.5]*(hw*hh));unit(3,6)
clamped=temporal_sample();assert .4<clamped[0]<.8 and clamped[1]<=.4 and clamped[2]<=.2,clamped
print('Temporal: HDR neighborhood clamp: PASS',clamped)
miss=current_values[:];miss[4*(2*hw+2):4*(2*hw+2)+4]=[0,0,0,0]
upload(5,hw,hh,miss);unit(0,5)
assert close(temporal_sample(),[0,0,0,0])
print('Temporal: current miss cannot resurrect stale reflection: PASS')
# Translate the previous view so the receiver moves two full-res pixels.
# Only the matching previous history location is valid.
upload(5,hw,hh,current_values);unit(0,5)
metadata=[0,0,5,.4]*(hw*hh);metadata[4*(2*hw+3):4*(2*hw+3)+4]=[0,0,2,.4]
upload(7,hw,hh,metadata);unit(4,7)
upload(6,hw,hh,[.7,.35,.175,.5]*(hw*hh));unit(3,6)
translated=(F*16)(1,0,0,0,0,1,0,0,0,0,1,0,8/9,0,0,1)
um(loc(temporal_p,b'uPrevView'),1,0,translated)
reproj=temporal_sample();assert reproj[0]>.5,reproj
print('Temporal: translated-camera history lookup: PASS',reproj)

# Advanced material functions from the production shader, evaluated into HDR.
material_body=frag[frag.index('float distributionGGX('):frag.index('vec3 evalToon(')]
material_p=program(vs,'''#version 330 core
out vec4 FragColor;
const float PI=3.141592653589793;
const vec3 vTangent=vec3(1,0,0),vBitangent=vec3(0,1,0);
uniform float uClearcoat,uClearcoatRoughness,uAnisotropy,uAnisotropyRotation,uSheenRoughness;
uniform float uIridescence,uIridescenceIOR,uIridescenceThickness;
uniform vec3 uSheenColor,testV,testL;
'''+material_body+'''
void main(){FragColor=vec4(evalPBR(vec3(0,0,1),normalize(testV),normalize(testL),vec3(1),vec3(.3),.4,.4,vec3(.15),0),1);}
''')
bindfb(0x8D40,fb.value);draw_buffers(1,(U*1)(0x8CE0));vp(0,0,64,64);use(material_p)
def matfloat(name,val):uf(loc(material_p,name.encode()),val)
def matvec(name,val):u3(loc(material_p,name.encode()),*val)
def matsample():
 draw(4,0,3);p=(F*4)();rp(32,32,1,1,0x1908,0x1406,p);assert err()==0 and all(math.isfinite(x) and x>=0 for x in p),list(p);return list(p)
matvec('testV',(0,0,1));matvec('testL',(.25,0,1));matfloat('uClearcoatRoughness',.2);matfloat('uSheenRoughness',.5)
base=matsample();matfloat('uClearcoat',1);coated=matsample();assert abs(coated[0]-base[0])>.001,(base,coated)
matfloat('uClearcoat',0);assert close(matsample(),base)
matfloat('uAnisotropy',.85);aniso=matsample();matfloat('uAnisotropyRotation',math.pi/2);rot=matsample();assert abs(aniso[0]-rot[0])>.002,(aniso,rot)
matfloat('uAnisotropy',0);matvec('testV',(.97,0,.25));matvec('testL',(.97,0,.25));base=matsample();matvec('uSheenColor',(.1,.2,.9));sheen=matsample();assert sheen[2]>sheen[0] and abs(sheen[2]-base[2])>.002,(base,sheen)
matvec('uSheenColor',(0,0,0));matvec('testV',(0,0,1));matvec('testL',(.1,0,1));matfloat('uIridescence',1);matfloat('uIridescenceIOR',1.3);matfloat('uIridescenceThickness',380);film=matsample();matfloat('uIridescenceThickness',500);film2=matsample();assert max(abs(a-b) for a,b in zip(film,film2))>.002,(film,film2)
print('Advanced materials: coat toggle, anisotropy rotation, colored sheen, thin-film thickness: PASS')
# SSAO shader pair, odd-sized geometry and a flat surface; no occluding kernel samples.
ao_p=program(fullscreen,(root/'ssao.frag').read_text());ao_blur=program(fullscreen,(root/'ssao_blur.frag').read_text())
w,h=17,19;upload(0,w,h,[depth_at(2)]*(w*h),0x822E);upload(1,w,h,[0,0,1,2]*(w*h));upload(2,(w+1)//2,(h+1)//2);upload(3,(w+1)//2,(h+1)//2)
bindfb(0x8D40,work.value);ft(0x8D40,0x8CE1,0x0DE1,0,0);draw_buffers(1,(U*1)(0x8CE0));ft(0x8D40,0x8CE0,0x0DE1,textures[2],0);assert status(0x8D40)==0x8CD5
vp(0,0,(w+1)//2,(h+1)//2);use(ao_p);unit(0,0);unit(1,1);ui(loc(ao_p,b'uDepth'),0);ui(loc(ao_p,b'uNormal'),1);um(loc(ao_p,b'uProjection'),1,0,proj);um(loc(ao_p,b'uInvProjection'),1,0,inv);uf(loc(ao_p,b'uRadius'),.6);uf(loc(ao_p,b'uStrength'),1)
for i in range(16):u3(loc(ao_p,f'uKernel[{i}]'.encode()),.1,0,.5)
for count in (4,8,12,16):
 ui(loc(ao_p,b'uSamples'),count);draw(4,0,3);p=(F*4)();rp(4,4,1,1,0x1908,0x1406,p);assert p[0]>.99,p[0]
ft(0x8D40,0x8CE0,0x0DE1,textures[3],0);use(ao_blur);unit(0,2);unit(1,1);ui(loc(ao_blur,b'uAO'),0);ui(loc(ao_blur,b'uNormal'),1)
for radius in (1,2):
 ui(loc(ao_blur,b'uFilterRadius'),radius);draw(4,0,3);p=(F*4)();rp(4,4,1,1,0x1908,0x1406,p);assert p[0]>.99,p[0]
assert err()==0
print('SSAO: odd-size targets, 4/8/12/16 samples and 3x3/5x5 bilateral filters: PASS')
