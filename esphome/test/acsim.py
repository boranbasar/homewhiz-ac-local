# Fake Arcelik/LG indoor unit on a pty, for testing the ESPHome component on the host.
import os, pty, time, select, sys
def crc(d):
    c=0
    for b in d:
        c^=b<<8
        for _ in range(8): c=((c<<1)^0x1021)&0xFFFF if c&0x8000 else (c<<1)&0xFFFF
    return c
def frame(cls,cmd,seq,p):
    f=bytes([4,0,0,0,0x87,cls,cmd,seq,len(p)])+bytes(p); c=crc(f); return f+bytes([c>>8,c&255])
m,s=pty.openpty()
import tty; tty.setraw(s)
name=os.ttyname(s)
if os.path.lexists('/dev/ttyACTEST'): os.remove('/dev/ttyACTEST')
os.symlink(name,'/dev/ttyACTEST')
log=open(sys.argv[1],'w')
def L(*a): print('%.2f'%(time.time()-t0),*a,file=log,flush=True)
t0=time.time()
state={'power':1,'mode':6,'fan':6,'tt':0x34,'swing':0,'boost':0}
rseq=0; pending=None; pend_sent=0; pend_n=0; hb=0; buf=b''; hello_ok=False
def state_payload():
    p=[0x7E,0x40|state['mode'],0x7D,0xC0|state['power'],0x7E,0x80|state['fan'],0x7F,0x50,0x32,0x7F,0x90,state['tt']]
    p+= [0xC8,0x50,0x64] if state['swing'] else [0xC8,0x40]
    p+= [0xC8,0xC0|state['boost']]
    return p
def report(p):
    global rseq,pending,pend_n,pend_sent
    rseq=(rseq+1)&0xFF; pending=frame(2,4,rseq,p); pend_n=0; pend_sent=0
while time.time()-t0<float(sys.argv[2]):
    now=time.time()
    if now-hb>0.4:
        hb=now; os.write(m,frame(1,2,1,[0xAA,0x42]))
        if hello_ok and int(now)%5==0: pass
    if pending and pend_n<3 and now-pend_sent>0.22:
        os.write(m,pending); pend_n+=1; pend_sent=now
    r,_,_=select.select([m],[],[],0.02)
    if r:
        buf+=os.read(m,256)
        while True:
            i=buf.find(b'\x04\x00\x00\x00')
            if i<0 or len(buf)<i+9: break
            buf=buf[i:]; n=9+buf[8]+2
            if len(buf)<n: break
            f=buf[:n]; buf=buf[n:]
            if crc(f[:-2])!=(f[-2]<<8|f[-1]): L('BAD CRC',f.hex(' ')); continue
            cls,cmd,seq,p=f[5],f[6],f[7],list(f[9:-2])
            L('RX', f[4:-2].hex(' '))
            if cmd==1 and p==[0xAA,0x43]:
                if not hello_ok:
                    hello_ok=True; os.write(m,frame(1,0x10,1,[])); report(state_payload())
            elif cmd==0x10:
                if pending and seq==rseq: pending=None
            elif cmd==2 and p==[0x7D,0x41]:
                rseq=(rseq+1)&0xFF; os.write(m,frame(2,1,rseq,[0xB0,0x01]))
            elif cmd==2 and p==[0x7D,0x42]:
                report(state_payload())
            elif cmd==2 and p==[0xE6,0x00]:
                os.write(m,frame(2,0x10,seq,[]))
            elif cmd==1 and cls==2:
                os.write(m,frame(2,0x10,seq,[]))
                j=0
                while j+1<len(p):
                    w=p[j]<<8|p[j+1]; idm=w&0xFFC0; lc=(w>>4)&3; nib=w&15; ex=4 if lc==3 else lc
                    v=p[j+2] if ex==1 else None
                    if idm==0x7DC0: state['power']=nib
                    elif idm==0x7E40: state['mode']=nib; state['power']=1
                    elif idm==0x7E80: state['fan']=nib
                    elif idm==0x7F80: state['tt']=v
                    elif idm==0xC840: state['swing']=1 if lc else 0
                    elif idm==0xC8C0:
                        state['boost']=nib
                        if not nib: state['mode']=0; state['tt']=0x24
                    j+=2+ex
                L('STATE',state); report(state_payload())
    # remote control simulation at t=25: user presses remote -> heat 22
    if 25<now-t0<25.05 and state.get('remote') is None:
        state['remote']=1; state['power']=1; state['mode']=4; state['tt']=0x2C; L('REMOTE heat 22'); report(state_payload())
