"""Convert HD DLC .aoe2campaign/.cpx2 containers to the engine's .cpx format.

The HD containers wrap ordinary 1.21 scenarios; the engine reads those. The
converted campaigns are listed by the Custom Campaign screen.
"""

import os,struct,glob

def u32(d,o): return struct.unpack_from('<I',d,o)[0]

def starts(d):
    out=[]; i=0
    while True:
        i=d.find(b'1.21',i)
        if i<0: break
        out.append(i); i+=4
    return out

def convert(path,outpath,name):
    d=open(path,'rb').read(); pos=starts(d)
    # keep plausible scenario starts (header followed by a large body)
    good=[]
    for i,p in enumerate(pos):
        if p+4>len(d): continue
        # scenario header: version + player count etc; require next start far enough
        nxt=pos[i+1] if i+1<len(pos) else len(d)
        if nxt-p < 200: continue
        good.append(p)
    if not good: raise SystemExit('no scenarios '+path)
    header=bytearray(b'1.00'+name.encode('ascii','replace')[:255].ljust(256,b'\0')+struct.pack('<I',len(good)))
    at=len(header)+(4+4+255+257)*len(good); data=bytearray()
    for i,p in enumerate(good):
        end=good[i+1] if i+1<len(good) else len(d)
        b=d[p:end]
        header += struct.pack('<I',len(b))+struct.pack('<I',at)
        header += f'{name}{i+1}'.encode()[:254].ljust(255,b'\0')
        header += f'{name}{i+1}.scx'.encode()[:256].ljust(257,b'\0')
        data += b; at += len(b)
    open(outpath,'wb').write(header+data)
    print(name,len(good),[len(d[p:(good[i+1] if i+1<len(good) else len(d))]) for i,p in enumerate(good)])

out='/tmp/dlc-campaigns'; os.makedirs(out,exist_ok=True)
# African
for f in glob.glob('/storage/emulated/0/Aoe2dlc/dlc/_packages/african-kingdoms/campaigns/*.aoe2campaign'):
    n=os.path.basename(f).replace('.aoe2campaign',''); convert(f,os.path.join(out,n+'.cpx'),n)
# Forgotten .cpx2
for f in glob.glob('/storage/emulated/0/Aoe2dlc/dlc/retail-campaigns/dlc1/forgotten/*.cpx2'):
    n=os.path.basename(f).replace('.cpx2',''); convert(f,os.path.join(out,n+'.cpx'),n)
# Rajas
for f in glob.glob('/storage/emulated/0/Aoe2dlc/dlc/_packages/rise-of-the-rajas/campaigns/*.aoe2campaign'):
    n=os.path.basename(f).replace('.aoe2campaign',''); convert(f,os.path.join(out,n+'.cpx'),n)
