import struct,os
GAME=os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../..'))
RESTYPE={0x0001:'bmp',0x0003:'tga',0x0004:'wav',0x0007:'plt',0x0008:'ini',0x000a:'txt',2002:'mdl',2009:'nss',2010:'ncs',2012:'are',2013:'set',2014:'ifo',2015:'bic',2016:'wok',2017:'2da',2022:'txi',2023:'git',2025:'uti',2027:'utc',2029:'dlg',2030:'itp',2032:'utt',2033:'dds',2035:'uts',2036:'ltr',2037:'gff',2038:'fac',2040:'ute',2042:'utd',2044:'utp',2045:'dft',2046:'gic',2047:'gui',2051:'utm',2052:'dwk',2053:'pwk',2056:'jrl',2058:'utw',2060:'ssf',2064:'ndb',2065:'ptm',2066:'ptt',3000:'lyt',3001:'vis',3002:'rim',3003:'pth',3004:'lip',3005:'bwm',3006:'txb',3007:'tpc',3008:'mdx',3009:'rsv',3010:'sig',3011:'xbx',9997:'erf',9998:'bif',9999:'key'}
EXT={v:k for k,v in RESTYPE.items()}

def read_tlk(path=None):
  path=path or os.path.join(GAME,'dialog.tlk')
  d=open(path,'rb').read()
  lang,n,off=struct.unpack_from('<III',d,8)
  out=[]
  for i in range(n):
    flags,snd,vv,vp,o,l,slen=struct.unpack_from('<I16sIIIIf',d,20+i*40)
    out.append(dict(flags=flags,sound=snd.rstrip(b'\0').decode('latin1'),vv=vv,vp=vp,len=slen,
                    raw=d[off+o:off+o+l] if flags&1 else b''))
    out[-1]['text']=out[-1]['raw'].decode('cp1252',errors='replace')
  return lang,out

def read_erf(path_or_data):
  d=path_or_data if isinstance(path_or_data,bytes) else open(path_or_data,'rb').read()
  typ,ver,nloc,locsz,nent,offloc,offkey,offres=struct.unpack_from('<4s4sIIIIII',d,0)
  res=[]
  for i in range(nent):
    name,rid,rt,_=struct.unpack_from('<16sIHH',d,offkey+i*24)
    o,s=struct.unpack_from('<II',d,offres+i*8)
    res.append((name.rstrip(b'\0').decode('latin1').lower(),RESTYPE.get(rt,str(rt)),d[o:o+s]))
  return res

def read_rim(path_or_data):
  d=path_or_data if isinstance(path_or_data,bytes) else open(path_or_data,'rb').read()
  n,offkey=struct.unpack_from('<II',d,0xc)
  res=[]
  for i in range(n):
    name,rt,rid,o,s=struct.unpack_from('<16sIIII',d,offkey+i*32)
    res.append((name.rstrip(b'\0').decode('latin1').lower(),RESTYPE.get(rt,str(rt)),d[o:o+s]))
  return res

def read_key(path=None):
  path=path or os.path.join(GAME,'chitin.key')
  d=open(path,'rb').read()
  nb,nk,ofb,ofk=struct.unpack_from('<IIII',d,8)
  bifs=[]
  for i in range(nb):
    sz,no,nl,dr=struct.unpack_from('<IIHH',d,ofb+i*12)
    bifs.append(d[no:no+nl].rstrip(b'\0').decode().replace(chr(92),'/'))
  keys=[]
  for i in range(nk):
    name,rt,rid=struct.unpack_from('<16sHI',d,ofk+i*22)
    keys.append((name.rstrip(b'\0').decode('latin1').lower(),RESTYPE.get(rt,str(rt)),rid>>20,rid&0x3fff))
  return bifs,keys

_bifcache={}
def bif_res(bifpath,idx):
  if bifpath not in _bifcache: _bifcache[bifpath]=open(os.path.join(GAME,bifpath),'rb').read()
  d=_bifcache[bifpath]
  nv,nf,ov=struct.unpack_from('<III',d,8)
  rid,o,s,t=struct.unpack_from('<IIII',d,ov+idx*16)
  return d[o:o+s]

def all_key_res():
  bifs,keys=read_key()
  for name,ext,b,i in keys:
    yield name,ext,(lambda b=b,i=i: bif_res(bifs[b],i)),bifs[b]

# ---- GFF ----
def read_gff(d):
  (ftype,ver,so,sc,fo,fc,lo,lc,fdo,fdc,fio,fic,lio,lic)=struct.unpack_from('<4s4s12I',d,0)
  labels=[d[lo+i*16:lo+i*16+16].rstrip(b'\0').decode('latin1') for i in range(lc)]
  def field(i):
    t,li,v=struct.unpack_from('<III',d,fo+i*12)
    lab=labels[li]
    if t==0: val=v&0xff
    elif t==1: val=struct.unpack('<b',struct.pack('<I',v)[:1])[0]
    elif t==2: val=v&0xffff
    elif t==3: val=struct.unpack('<h',struct.pack('<I',v)[:2])[0]
    elif t==4: val=v
    elif t==5: val=struct.unpack('<i',struct.pack('<I',v))[0]
    elif t==6: val=struct.unpack_from('<Q',d,fdo+v)[0]
    elif t==7: val=struct.unpack_from('<q',d,fdo+v)[0]
    elif t==8: val=struct.unpack('<f',struct.pack('<I',v))[0]
    elif t==9: val=struct.unpack_from('<d',d,fdo+v)[0]
    elif t==10:
      n=struct.unpack_from('<I',d,fdo+v)[0]; val=d[fdo+v+4:fdo+v+4+n].decode('cp1252',errors='replace')
    elif t==11:
      n=d[fdo+v]; val=d[fdo+v+1:fdo+v+1+n].decode('latin1')
    elif t==12:
      tot,sref,cnt=struct.unpack_from('<III',d,fdo+v); p=fdo+v+12; subs={}
      for _ in range(cnt):
        sid,ln=struct.unpack_from('<II',d,p); subs[sid]=d[p+8:p+8+ln].decode('cp1252',errors='replace'); p+=8+ln
      val={'strref':sref,'subs':subs}
    elif t==13:
      n=struct.unpack_from('<I',d,fdo+v)[0]; val=d[fdo+v+4:fdo+v+4+n]
    elif t==14: val=struct_(v)
    elif t==15:
      n=struct.unpack_from('<I',d,lio+v)[0]
      val=[struct_(struct.unpack_from('<I',d,lio+v+4+k*4)[0]) for k in range(n)]
    elif t==16: val=struct.unpack_from('<4f',d,fdo+v)
    elif t==17: val=struct.unpack_from('<3f',d,fdo+v)
    else: val=('?',t,v)
    return lab,t,val
  def struct_(i):
    sid,di,fcnt=struct.unpack_from('<III',d,so+i*12)
    if fcnt==1: idx=[di]
    else: idx=list(struct.unpack_from('<%dI'%fcnt,d,fio+di))
    r={'__id':sid}
    for fi in idx:
      lab,t,val=field(fi); r[lab]=val
    return r
  return ftype.decode(),struct_(0)

def read_2da(d):
  # binary 2DA V2.b
  assert d[:8]==b'2DA V2.b', d[:8]
  p=9; i=d.index(b'\0',p); cols=d[p:i].decode('latin1').split('\t')[:-1]; p=i+1
  import struct as S
  nrows=S.unpack_from('<I',d,p)[0]; p+=4
  rows=[]
  for _ in range(nrows):
    j=d.index(b'\t',p); rows.append(d[p:j].decode('latin1')); p=j+1
  nc=len(cols); offs=S.unpack_from('<%dH'%(nrows*nc),d,p); p+=nrows*nc*2
  dsz=S.unpack_from('<H',d,p)[0]; p+=2; data=d[p:p+dsz]
  out=[]
  for r in range(nrows):
    row={}
    for c in range(nc):
      o=offs[r*nc+c]; e=data.index(b'\0',o); row[cols[c]]=data[o:e].decode('latin1')
    out.append(row)
  return cols,out
