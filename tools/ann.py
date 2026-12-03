import sys; from x86 import *
def ann(a,n=0x3000):
    for l in dis(a,n):
        x=''
        for m in re.finditer(r'0x([0-9a-f]{6,7})\b',l.split(' ',2)[-1]):
            v=int(m.group(1),16)
            if 0xf93000<=v<0x1400000:
                s=IMG[v-B:v-B+80]; z=s.split(b'\0')[0]
                if len(z)>2 and all(32<=c<127 for c in z): x+='  ;"%s"'%z.decode()
                else:
                    z=s.decode('utf-16le','ignore').split('\0')[0]
                    if len(z)>1 and all(32<=ord(c)<127 for c in z): x+='  ;L"%s"'%z
                    elif 'ss ' in l and len(s)>=4: x+='  ;%g'%struct.unpack('<f',s[:4])
        yield l+x
if __name__=='__main__':
    for a in sys.argv[1:]: print('##',a); print('\n'.join(ann(int(a,16))))
