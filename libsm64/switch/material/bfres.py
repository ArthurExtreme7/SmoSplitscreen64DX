import sys, struct
def u16(d,o): return struct.unpack_from('<H',d,o)[0]
def u32(d,o): return struct.unpack_from('<I',d,o)[0]
def u64(d,o): return struct.unpack_from('<Q',d,o)[0]
def s(d,o):
    if not o: return None
    n=u16(d,o); return d[o+2:o+2+n].decode('latin1')
def dic(d,o):
    if not o: return []
    n=u32(d,o+4); return [s(d,u64(d,o+8+16*i+8)) for i in range(1,n+1)]
def materials(d):
    assert d[:4]==b'FRES'
    marr=u64(d,0x28); nm=u16(d,0xdc) if False else None
    out=[]
    # walk FMDL blocks by signature
    i=0
    while True:
        i=d.find(b'FMAT',i)
        if i<0: break
        name=s(d,u64(d,i+0x10)); sa=u64(d,i+0x28)
        if name and sa and sa<len(d):
            arch=s(d,u64(d,sa)); model=s(d,u64(d,sa+8))
            nopt=u16(d,sa+0x46); keys=dic(d,u64(d,sa+0x38)); vals=[s(d,u64(d,u64(d,sa+0x30)+8*k)) for k in range(nopt)]
            nattr=d[sa+0x44]; akeys=dic(d,u64(d,sa+0x18)); avals=[s(d,u64(d,u64(d,sa+0x10)+8*k)) for k in range(nattr)]
            ntex=u16(d,i+0xb0) if False else None
            out.append((name,arch,model,dict(zip(keys,vals)),dict(zip(akeys,avals))))
        i+=4
    return out
if __name__=='__main__':
    d=open(sys.argv[1],'rb').read()
    for name,arch,model,opts,attrs in materials(d):
        print('MAT',name,arch,model,'attrs',attrs)
        for k,v in opts.items():
            if any(w in k for w in sys.argv[2:]) : print('   ',k,'=',v)
