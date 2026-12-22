# Pakai: match_signatures.py main.dol totaldb.dsy rff-map.txt keluaran.txt  (totaldb.dsy: Data/Sys di repo Dolphin)
import sys,struct,collections
d=open(sys.argv[1],'rb').read(); db=open(sys.argv[2],'rb').read()
w=lambda o:struct.unpack('>I',d[o:o+4])[0]
code={}
for i in range(7):
    o,a,s=w(i*4),w(0x48+i*4),w(0x90+i*4)
    for k in range(0,s,4): code[a+k]=w(o+k)
n=struct.unpack('<I',db[:4])[0]; sig=collections.defaultdict(set); names={}
for i in range(n):
    c,sz=struct.unpack('<II',db[4+i*136:12+i*136]); name=db[12+i*136:140+i*136].split(b'\0')[0].decode('latin1')
    sig[(c,sz)].add(name)
bycrc={c for c,s in sig}; maxsz=max(s for c,s in sig)
def key(x):
    op=x&0xFC000000;a=op>>26;o2=o3=0
    if a==4:
        o2=x&0x3f
        if o2 in(0,8,16,21,22): o3=x&0x7c0
    elif a in(7,8,10,11,12,13,14,15): o2=x&0x03ff0000
    elif a in(19,31,63): o2=x&0x7ff
    elif a==59:
        o2=x&0x3f
        if o2<16: o3=x&0x7c0
    elif 32<=a<56: o2=x&0x03ff0000
    return op|o2|o3
starts=[int(l.split()[0],16) for l in open(sys.argv[3])]
found={}
for st in starts:
    s=0;a=st;best=None
    while a in code and a-st<maxsz:
        s=(((s<<17)&0xFFFE0000)|((s>>15)&0x1FFFF))^key(code[a]); a+=4
        x=code[a-4]
        ends = x==0x4e800020 or x==0x4c000064 or x==0x4e800420 or (x>>26==18 and not x&1)
        if ends and (s,a-st) in sig and a-st>=16: best=(a-st,sig[(s,a-st)])
    if best: found[st]=best
uniq={a:next(iter(v[1])) for a,v in found.items() if len(v[1])==1}
cnt=collections.Counter(uniq.values())
clean={a:nm for a,nm in uniq.items() if cnt[nm]==1}
with open(sys.argv[4],'w') as f:
    for a in sorted(clean): f.write('%08X %s\n'%(a,clean[a]))
print('db',n,'cocok',len(found),'nama tunggal dan unik',len(clean))
pre=collections.Counter()
for nm in clean.values():
    for p in ('GX','OS','DVD','VI','AX','WPAD','KPAD','NAND','PAD','SC','THP','AI','DSP','EXI','SI','PSMTX','PSVEC'):
        if nm.startswith(p) or nm.startswith('__'+p): pre[p]+=1;break
print(dict(pre))
for k in ('OSInit','GXInit','DVDOpen','DVDReadAsyncPrio','VIWaitForRetrace','OSCreateThread','KPADRead','WPADRead','AXInit','NANDOpen','GXCopyDisp','memcpy','__init_registers'):
    print(k,[hex(a) for a,n_ in clean.items() if n_==k or n_.startswith(k+'(')])
