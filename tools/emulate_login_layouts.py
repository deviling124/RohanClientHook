"""Runs the client's own login or server window constructor on a layout file, in an emulator (pip install unicorn).

Shows where the client puts every control, and can save the objects for tests/LoginScreensTests.cpp.
Usage: python tools/emulate_login_layouts.py login|server <layout.ui> [out.mem]   (client exe: the ROHAN_CLIENT_EXE variable)
"""
import os,struct,sys
from unicorn import *
from unicorn.x86_const import *
EXE=os.environ.get('ROHAN_CLIENT_EXE','E:/00_Adrian/ROHANPS/NovaROHAN/rohanclient_new.exe')
def make(layout, opened=True):
    d=open(EXE,'rb').read(); pe=struct.unpack_from('<I',d,0x3c)[0]
    n=struct.unpack_from('<H',d,pe+6)[0]; o=pe+24+struct.unpack_from('<H',d,pe+20)[0]
    size=(struct.unpack_from('<I',d,pe+24+56)[0]+0xfff)&~0xfff
    u=Uc(UC_ARCH_X86,UC_MODE_32); u.mem_map(0x400000,size)
    for i in range(n):
        nm,vs,v,rs,r=struct.unpack_from('<8sIIII',d,o+40*i); u.mem_write(0x400000+v,d[r:r+min(rs,max(vs,1) if vs else rs)])
    u.mem_map(0x100000,0x100000); u.mem_map(0x20000000,0x400000); u.mem_map(0x7000000,0x1000); u.mem_map(0x8000000,0x100000)
    u.mem_map(0x9000000,0x1000)
    def ent(base,lim,acc,fl): return struct.pack('<Q',(lim&0xffff)|((base&0xffffff)<<16)|(acc<<40)|(((lim>>16)&15)<<48)|(fl<<52)|(((base>>24)&255)<<56))
    u.mem_write(0x9000000,bytes(8)+ent(0,0xfffff,0x9b,0xc)+ent(0,0xfffff,0x93,0xc)+ent(0x7000000,0xfff,0x93,4))
    u.reg_write(UC_X86_REG_GDTR,(0,0x9000000,0x1f,0))
    u.reg_write(UC_X86_REG_CS,8)
    for x in (UC_X86_REG_SS,UC_X86_REG_DS,UC_X86_REG_ES): u.reg_write(x,0x10)
    u.reg_write(UC_X86_REG_FS,0x18)
    u.mem_write(0x7000000,struct.pack('<I',0xffffffff))
    st={'heap':0x20000000,'log':[]}
    r=lambda a:struct.unpack('<I',u.mem_read(a,4))[0]
    w=lambda a,x:u.mem_write(a,struct.pack('<I',x&0xffffffff))
    def ret(val,pop):
        sp=u.reg_read(UC_X86_REG_ESP); u.reg_write(UC_X86_REG_EIP,r(sp)); u.reg_write(UC_X86_REG_ESP,sp+4+pop); u.reg_write(UC_X86_REG_EAX,val&0xffffffff)
    def arg(i): return r(u.reg_read(UC_X86_REG_ESP)+4+4*i)
    def alloc(n): a=st['heap']; st['heap']=(a+n+15)&~15; return a
    def cstr(a): 
        b=b''
        while (c:=u.mem_read(a,1))!=b'\0': b+=bytes(c); a+=1
        return b
    u.mem_write(0x8000100,b'text\0'); u.mem_write(0x8000200,b'E:\\game\0'); data=layout; w(0x8000000+4,0x8001000); u.mem_write(0x8001000,data)
    def openf():
        t=u.reg_read(UC_X86_REG_ECX)
        if opened: w(t+4,0x8000000); w(t+8,len(data)); w(t+0xc,0)
        st['file']=t; ret(1 if opened else 0,0x20)
    def splitpath():
        for i in range(1,5): u.mem_write(arg(i),b'x\0')
        ret(0,0)
    st.update(hooks={0xb8bacf:lambda:ret(alloc(arg(0)),0),0xb8d699:lambda:ret(alloc(arg(0)),0),0xb8d5ed:lambda:ret(0,0),0xb8d6ab:lambda:ret(0,0),
      0xa1b730:openf,0xb8eed4:splitpath,0xaaa1a0:lambda:ret(0x8000100,4),0xa00590:lambda:ret(0x8000200,0),0xa1b5d0:lambda:ret(0,4)})
    def code(uc,a,s,_):
        st['last'].append(a); del st['last'][:-60]
        h=st['hooks'].get(a)
        if h: h()
    st['last']=[]
    u.hook_add(UC_HOOK_CODE,code)
    w(0xd14e34,1024); w(0xd14e38,768)
    def call(f,this,*args,count=20000000):
        sp=0x1f0000
        for x in reversed(args): sp-=4; w(sp,x)
        sp-=4; w(sp,0x7000800); u.reg_write(UC_X86_REG_ESP,sp); u.reg_write(UC_X86_REG_ECX,this)
        try: u.emu_start(f,0x7000800,count=count)
        except UcError as e:
            print('ERR',e,'eip',hex(u.reg_read(UC_X86_REG_EIP)),'last',[hex(x) for x in st['last'][-25:]]); raise SystemExit(1)
        assert u.reg_read(UC_X86_REG_EIP)==0x7000800,hex(u.reg_read(UC_X86_REG_EIP))
        return u.reg_read(UC_X86_REG_EAX)
    st.update(u=u,r=r,w=w,ret=ret,arg=arg,alloc=alloc,call=call,cstr=cstr)
    return st
def tree(m,win):
    r=m['r']; out=[]
    sg=lambda a:struct.unpack('<i',m['u'].mem_read(a,4))[0]
    def one(c,d):
        out.append(('  '*d)+f"{c:#x} vt={r(c):#x} type={r(c+0xc)&0xffff} at=({sg(c+0x10)},{sg(c+0x14)}) size=({sg(c+0x18)},{sg(c+0x1c)}) vis={m['u'].mem_read(c+0x30,1)[0]}")
        if r(c+0x38):
            for p in range(r(c+0x38),r(c+0x3c),4): one(r(p),d+1)
    for g in (0xc4,0xd4):
        out.append(f'group {g:#x}'); 
        if r(win+g):
            for p in range(r(win+g),r(win+g+4),4): one(r(p),1)
    return out
if __name__=='__main__':
    kind=sys.argv[1]; m=make(open(sys.argv[2],'rb').read()); win=m['alloc'](0x2000)
    ctor={'login':0x882970,'server':0x88c5a0}[kind]
    m['hooks'].update({0x4ee7e0:lambda:(m['log'].append(('edit',[m['arg'](i) for i in range(7)])),m['w'](m['u'].reg_read(UC_X86_REG_ECX)+0x50,m['alloc'](0x1300)),m['ret'](0,28)),0x4ee910:lambda:m['ret'](0,0),0x881840:lambda:m['ret'](0,0)})
    for iat in range(0xc25000,0xc25600,4): m['w'](iat,0x7000900)
    m['hooks'][0x7000900]=lambda:(m['log'].append(('import',hex(m['r'](m['u'].reg_read(UC_X86_REG_ESP))))),m['ret'](0,4))
    m['call'](ctor,win,0,0,0,0,0)
    if len(sys.argv)>3: open(sys.argv[3],'wb').write(struct.pack('<II',win,m['heap'])+bytes(m['u'].mem_read(0x20000000,m['heap']-0x20000000)))
    if kind=='server':
        L=m['r'](m['r'](win+0xd4)+8); R=m['r']
        print('list spacing',[R(L+x) for x in (0x50,0x54,0x58,0x5c)],'row h',R(L+0x68),'head h',R(L+0x6c),'rows',[[R(R(p)+x) for x in (0x10,0x14,0x18,0x1c)] for p in range(R(L+0xf0),R(L+0xf4),4)],'bar',hex(R(L+0x8c)),'heads',(R(L+0x98)-R(L+0x94))//4,'cols',[[R(R(p)+x) for x in (0x10,0x14,0x18,0x1c,0x90,0x98)] for p in range(R(L+0xb8),R(L+0xbc),4)])
    print('window',[m['r'](win+x) for x in (0x3c,0x40,0x44,0x48)],m['log']); print('\n'.join(tree(m,win)))
