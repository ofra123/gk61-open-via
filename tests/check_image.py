import json,re,struct,sys,pathlib
D=pathlib.Path(__file__).resolve().parent.parent; b=pathlib.Path(sys.argv[1]).read_bytes(); ok=True
def c(n,v,x=''):
    global ok; ok&=bool(v); print('PASS' if v else 'FAIL',n,x)
c('fits 0x2A00-0xFBFF',12<len(b)<=0xFC00-0x2A00,f'{len(b)} bytes, ends at {0x2A00+len(b):#x}')
c('starts with jump table',all(b[i*4]==0x48 for i in range(16)))
def tgt(i):
    v=int.from_bytes(b[i*4:i*4+4],'big')&0xFFFFFF; v-=(v&0x800000)<<1; return 0x2A00+i*4+v*2
c('all vectors land inside the image',all(0x2A40<=tgt(i)<0x2A00+len(b) for i in range(16)))
c('first word is acceptable to the bootloader',struct.unpack('<I',b[:4])[0] not in(0,0xFFFFFFFF))
j=json.loads((D/'firmware/via/gk61_via.json').read_text()); m=(D/'firmware/src/pins.h').read_text()
keys={tuple(map(int,k.split(','))) for r in j['layouts']['keymap'] for k in r if isinstance(k,str)}
pos=[int(x,16) for x in re.findall(r'0x[0-9A-F]{2}\b',m[m.index('g_keypos'):])]; mask=[sum(1<<k for k in range(14) if pos[r*14+k]!=0xFF) for r in range(5)]
c('every key has its own wire pair',len(pos)==70 and len({x for x in pos if x!=0xFF})==61)
c('61 keys in VIA layout',len(keys)==61,str(len(keys)))
c('VIA layout matches scanned keys',keys=={(r,k) for r,v in enumerate(mask) for k in range(14) if v>>k&1})
d=(D/'firmware/src/usb_desc.c').read_text()
c('raw HID page FF60 usage 61 present',re.search(r'0x06,\s*0x60,\s*0xFF',d) and re.search(r'0x09,\s*0x61',d))
dd=bytes([0x12,1,0,2,0,0,0,0x40])+struct.pack('<HH',int(j['vendorId'],16),int(j['productId'],16))
c('USB id in the built file matches layout file',b.count(dd)==1)
sys.exit(not ok)
