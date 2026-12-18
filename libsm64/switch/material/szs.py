import sys, struct
def yaz0(d):
    assert d[:4]==b'Yaz0'; n=struct.unpack('>I',d[4:8])[0]; o=bytearray(); i=16
    while len(o)<n:
        h=d[i]; i+=1
        for b in range(8):
            if len(o)>=n: break
            if h&(0x80>>b): o.append(d[i]); i+=1
            else:
                a,bb=d[i],d[i+1]; i+=2; dist=((a&15)<<8|bb)+1; c=a>>4
                if c==0: c=d[i]+0x12; i+=1
                else: c+=2
                for _ in range(c): o.append(o[-dist])
    return bytes(o)
def sarc(d):
    bom='<' if d[6:8]==b'\xff\xfe' else '>'
    hl,=struct.unpack(bom+'H',d[4:6]); doff,=struct.unpack(bom+'I',d[12:16])
    s=hl; n,=struct.unpack(bom+'H',d[s+6:s+8]); fat=s+12
    nodes=[struct.unpack(bom+'IIII',d[fat+16*k:fat+16*k+16]) for k in range(n)]
    sfnt=fat+16*n; names=sfnt+8; out={}
    for h,attr,st,en in nodes:
        no=(attr&0xffffff)*4; nm=d[names+no:d.index(b'\0',names+no)].decode()
        out[nm]=d[doff+st:doff+en]
    return out
if __name__=='__main__':
    d=open(sys.argv[1],'rb').read()
    if d[:4]==b'Yaz0': d=yaz0(d)
    for k,v in sarc(d).items():
        print(k,len(v))
        if len(sys.argv)>2: open(sys.argv[2]+'/'+k.replace('/','_'),'wb').write(v)
