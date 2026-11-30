import pefile,capstone,struct,re,sys,os
EXE=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../work/swkotor_dump.exe')
pe=pefile.PE(EXE,fast_load=True); D=open(EXE,'rb').read(); IB=0x400000
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32); md.detail=False
def off(va):
  for s in pe.sections:
    if s.VirtualAddress<=va-IB<s.VirtualAddress+s.SizeOfRawData: return va-IB-s.VirtualAddress+s.PointerToRawData
def rd(va,n): o=off(va); return D[o:o+n]
def u32(va): return struct.unpack('<I',rd(va,4))[0]
def cstr(va):
  b=rd(va,400); return b[:b.index(b'\0')].decode('latin1')
TEXT=(0x401000,0x401000+0x33b1d0)
_T=None
def text():
  global _T
  if _T is None: _T=rd(TEXT[0],TEXT[1]-TEXT[0])
  return _T
def dis(va,n=40):
  out=[]
  for i in md.disasm(rd(va,n*8+16),va):
    out.append(i)
    if len(out)>=n: break
  return out
def pr(va,n=40):
  for i in dis(va,n):
    c=''
    for m in re.findall(r'0x[0-9a-f]{6,}',i.op_str):
      v=int(m,16)
      if 0x73d000<=v<0x836000:
        try:
          s=cstr(v)
          if len(s)>=2 and s.isprintable(): c+=' ; "%s"'%s[:60]
        except Exception: pass
    print('%08x  %-8s %s%s'%(i.address,i.mnemonic,i.op_str,c))
def find_imm(v):
  t=text(); pat=struct.pack('<I',v)
  return [TEXT[0]+m.start() for m in re.finditer(re.escape(pat),t)]
def find_str(s):
  r=[]
  for sec in pe.sections[1:3]:
    r+=[IB+sec.VirtualAddress+m.start() for m in re.finditer(re.escape(s.encode()+b'\0'),D[sec.PointerToRawData:sec.PointerToRawData+sec.SizeOfRawData])]
  return r
def calls_to(target):
  t=text(); res=[]
  for m in re.finditer(b'[\xe8\xe9]',t):
    i=m.start()
    if i+5<=len(t):
      a=TEXT[0]+i
      if (a+5+struct.unpack('<i',t[i+1:i+5])[0])&0xffffffff==target: res.append(a)
  return res
def func_start(va):
  a=va
  while a>TEXT[0]:
    if rd(a-1,1) in (b'\xcc',b'\x90') and rd(a,1) not in (b'\xcc',b'\x90'): return a
    a-=1
if __name__=='__main__':
  pr(int(sys.argv[1],16),int(sys.argv[2]) if len(sys.argv)>2 else 40)
