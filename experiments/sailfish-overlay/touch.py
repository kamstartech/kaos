import struct,time,sys,glob,os
d=next(x for x in glob.glob('/sys/class/input/event*') if open(x+'/device/name').read().strip()=='kaos-touch')
f=os.open('/dev/input/'+os.path.basename(d),os.O_WRONLY); T=[1000]
def e(*l):
    for t,c,v in l+((0,0,0),): os.write(f,struct.pack('llHHi',0,0,t,c,v))
def down(x,y): T[0]+=1; e((3,47,0),(3,57,T[0]),(3,53,x),(3,54,y),(1,330,1))
def move(x,y): e((3,53,x),(3,54,y))
def up(): e((3,57,-1),(1,330,0))
def tap(x,y): down(x,y); time.sleep(.08); up()
def swipe(x1,y1,x2,y2,s=.35):
    down(x1,y1); n=int(s*60)
    for i in range(1,n+1): time.sleep(1/60); move(x1+(x2-x1)*i//n,y1+(y2-y1)*i//n)
    up()
L=lambda m: print('TOUCH',m,len(glob.glob('/run/sfh/sfd/*.raw')),flush=True)
for i in range(100):
    if glob.glob('/run/sfh/sfd/*.raw'): break
    time.sleep(.2)
time.sleep(5)
L('swipe up'); swipe(540,2325,540,1000,.4); time.sleep(3)
L('scroll'); swipe(540,1700,540,900,.4); time.sleep(3)
L('swipe right edge'); swipe(1075,1200,300,1200,.4); time.sleep(3)
L('swipe left edge'); swipe(5,1200,800,1200,.4); L('done')
