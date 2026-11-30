# build a TLK from the original + {strref: text(str)} -> EUC-JP
import struct,sys,json,os
def build(orig_path, repl, out_path):
  d=open(orig_path,'rb').read()
  lang,n,off=struct.unpack_from('<III',d,8)
  ents=[]; strs=[]; pos=0
  for i in range(n):
    flags,snd,vv,vp,o,l,slen=struct.unpack_from('<I16sIIIIf',d,20+i*40)
    raw=d[off+o:off+o+l] if flags&1 else b''
    if i in repl:
      raw=repl[i].encode('euc_jp',errors='replace'); flags|=1
    ents.append((flags,snd,vv,vp,pos,len(raw),slen)); strs.append(raw); pos+=len(raw)
  hdr=d[:8]+struct.pack('<III',lang,n,20+n*40)
  body=b''.join(struct.pack('<I16sIIIIf',*e) for e in ents)
  open(out_path,'wb').write(hdr+body+b''.join(strs))
if __name__=='__main__':
  repl={int(k):v for k,v in json.load(open(sys.argv[1],encoding='utf-8')).items()}
  build(sys.argv[2],repl,sys.argv[3])
