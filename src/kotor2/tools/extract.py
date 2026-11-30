# dialog trees + speakers -> text/src/dialogs.json ; other strrefs -> text/src/misc.json
import aurora,glob,os,json,collections,re,pickle
G=aurora.GAME; ROOT=os.path.normpath(os.path.join(G,'_jp'))
lang,T=aurora.read_tlk()
def tx(i): return T[i]['text'] if 0<=i<len(T) else ''
# gather resources per module
mods=collections.defaultdict(dict)   # module -> {(name,ext):data}
for f in sorted(glob.glob(G+'/modules/*.rim'))+sorted(glob.glob(G+'/modules/*.mod'))+sorted(glob.glob(G+'/modules/*.erf')):
  b=os.path.basename(f).lower(); m=re.sub(r'(_s|_dlg|_loc)?\.(rim|mod|erf)$','',b)
  res=aurora.read_rim(f) if b.endswith('.rim') else aurora.read_erf(f)
  for n,e,d in res: mods[m][(n,e)]=d
glob_res={}
for n,e,get,bif in aurora.all_key_res():
  if e in ('dlg','utc'): glob_res[(n,e)]=get()
for f in glob.glob(G+'/override/*'):   # KOTOR II: Aspyr ships a few fixed resources loose in override
  n,_,e=os.path.basename(f).lower().rpartition('.')
  if e in ('dlg','utc'): glob_res[(n,e)]=open(f,'rb').read()
# creature names by tag and by conversation
def utcinfo(d):
  ft,r=aurora.read_gff(d)
  fn=r.get('FirstName',{}); ln=r.get('LastName',{})
  def ls(x): return tx(x['strref']) if isinstance(x,dict) and x.get('strref') not in (None,0xffffffff) else (x.get('subs',{}).get(0,'') if isinstance(x,dict) else '')
  name=(ls(fn)+' '+ls(ln)).strip()
  return r.get('Tag','').lower(), r.get('Conversation','').lower(), name, r.get('Gender',0)
tagname={}; convname={}
for scope in [glob_res]+list(mods.values()):
  for (n,e),d in scope.items():
    if e!='utc': continue
    try: tag,conv,name,g=utcinfo(d)
    except Exception: continue
    if name:
      tagname.setdefault(tag,name)
      if conv: convname.setdefault(conv,name)
      convname.setdefault(n,name)
seen=set(); convs=[]
def dlg_units(name,d,module):
  ft,r=aurora.read_gff(d)
  E=r.get('EntryList',[]); R=r.get('ReplyList',[])
  owner=convname.get(name,'')
  out=[]; vis=set()
  def node_text(n):
    t=n.get('Text',{})
    return t.get('strref',0xffffffff) if isinstance(t,dict) else 0xffffffff
  stack=[('E',s.get('Index')) for s in reversed(r.get('StartingList',[]))]
  while stack:
    k,i=stack.pop()
    if (k,i) in vis or i is None: continue
    vis.add((k,i))
    n=(E if k=='E' else R)[i]
    sr=node_text(n)
    if k=='E':
      sp=n.get('Speaker','').lower()
      who=tagname.get(sp,sp) if sp else (owner or '(NPC)')
      kids=[('R',c.get('Index')) for c in n.get('RepliesList',[])]
    else:
      who='PC'; kids=[('E',c.get('Index')) for c in n.get('EntriesList',[])]
    if sr not in (0xffffffff,-1) and tx(sr).strip():
      out.append({'sr':sr,'who':who,'en':tx(sr),'dup':sr in seen})
      seen.add(sr)
    for c in reversed(kids): stack.append(c)
  return out
for m in sorted(mods):
  for (n,e),d in sorted(mods[m].items()):
    if e=='dlg':
      u=dlg_units(n,d,m)
      if u: convs.append({'dlg':n,'module':m,'owner':convname.get(n,''),'lines':u})
for (n,e),d in sorted(glob_res.items()):
  if e=='dlg':
    u=dlg_units(n,d,'global')
    if u: convs.append({'dlg':n,'module':'global','owner':convname.get(n,''),'lines':u})
os.makedirs(ROOT+'/text/src',exist_ok=True)
json.dump(convs,open(ROOT+'/text/src/dialogs.json','w',encoding='utf-8'),ensure_ascii=False,indent=0)
nd=sum(1 for c in convs for l in c['lines'] if not l['dup'])
print('dialogs',len(convs),'unique lines',nd,'words',sum(len(l['en'].split()) for c in convs for l in c['lines'] if not l['dup']))
# misc: all other non-empty strrefs
junk=re.compile(r'^\s*$|not actual text|do not translate|^[\w.\-]+$')
misc=[]
for i,x in enumerate(T):
  s=x['text']
  if i in seen or not s.strip(): continue
  if re.fullmatch(r'[a-z0-9_\-]+',s.strip()) or re.fullmatch(r'[\d\s.,+\-/%]+',s.strip()) or re.search(r'(?i)not actual text|do not translate',s): continue
  misc.append({'sr':i,'en':s})
json.dump(misc,open(ROOT+'/text/src/misc.json','w',encoding='utf-8'),ensure_ascii=False,indent=0)
print('misc',len(misc),'words',sum(len(m['en'].split()) for m in misc))
c=collections.Counter(l['who'] for cv in convs for l in cv['lines'] if not l['dup']); print(c.most_common(60))
