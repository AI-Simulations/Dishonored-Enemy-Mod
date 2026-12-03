"""Prints the ActionScript 2 of a Scaleform movie as a readable stack decompilation. Usage: as2.py file.gfx"""
import struct, sys
OP={0x0A:'+',0x0B:'-',0x0C:'*',0x0D:'/',0x0E:'==',0x0F:'<',0x10:'&&',0x11:'||',0x47:'+',0x48:'<',0x49:'==',0x66:'===',0x67:'>',0x3F:'%',0x60:'&',0x61:'|',0x62:'^',0x63:'<<',0x64:'>>',0x54:'instanceof',0x21:'add',0x13:'eq',0x29:'lt',0x68:'gt'}
def cstr(b,i): j=b.index(b'\0',i); return b[i:j].decode('utf-8','replace'),j+1
def dis(b,out,ind,pool,regs):
    st=[]; i=0
    def pop(): return st.pop() if st else '?'
    labels={}
    while i<len(b):
        op=b[i]; pos=i; i+=1; d=b''
        if op==0: 
            continue
        if op>=0x80: n=struct.unpack('<H',b[i:i+2])[0]; d=b[i+2:i+2+n]; i+=2+n
        def emit(s): out.append('%s%04x %s'%('  '*ind,pos,s))
        if op==0x88:
            n=struct.unpack('<H',d[:2])[0]; j=2; pool=[]
            for _ in range(n): s,j=cstr(d,j); pool.append(s)
        elif op==0x96:
            j=0
            while j<len(d):
                t=d[j]; j+=1
                if t==0: s,j=cstr(d,j); st.append(repr(s))
                elif t==1: st.append('%g'%struct.unpack('<f',d[j:j+4])); j+=4
                elif t==2: st.append('null')
                elif t==3: st.append('undefined')
                elif t==4: st.append(regs.get(d[j],'r%d'%d[j])); j+=1
                elif t==5: st.append('true' if d[j] else 'false'); j+=1
                elif t==6: st.append('%g'%struct.unpack('<d',d[j+4:j+8]+d[j:j+4])); j+=8
                elif t==7: st.append('%d'%struct.unpack('<i',d[j:j+4])); j+=4
                elif t==8: k=d[j]; st.append(repr(pool[k]) if k<len(pool) else 'p%d'%k); j+=1
                elif t==9: k=struct.unpack('<H',d[j:j+2])[0]; st.append(repr(pool[k]) if k<len(pool) else 'p%d'%k); j+=2
                else: break
        elif op in OP: r=pop(); l=pop(); st.append('(%s %s %s)'%(l,OP[op],r))
        elif op==0x12: st.append('!%s'%pop())
        elif op==0x1C: st.append(pop().strip("'"))
        elif op==0x1D: v=pop(); emit('%s = %s'%(pop().strip("'"),v))
        elif op==0x3C: v=pop(); emit('var %s = %s'%(pop().strip("'"),v))
        elif op==0x41: emit('var '+pop())
        elif op==0x4E: m=pop(); o=pop(); st.append('%s.%s'%(o,m.strip("'")) if m.startswith("'") else '%s[%s]'%(o,m))
        elif op==0x4F: v=pop(); m=pop(); o=pop(); emit('%s%s = %s'%(o,'.'+m.strip("'") if m.startswith("'") else '[%s]'%m,v))
        elif op in(0x3D,0x52,0x53,0x40):
            f=pop()
            o=pop() if op in(0x52,0x53) else ''
            try:n=int(float(pop()))
            except: n=0
            a=[pop() for _ in range(min(n,40))]; 
            st.append('%s%s%s(%s)'%('new ' if op in(0x40,0x53) else '',o+'.' if o else '',f.strip("'"),', '.join(a)))
        elif op==0x17: v=pop(); emit(v)
        elif op==0x42:
            try:n=int(float(pop()))
            except:n=0
            st.append('[%s]'%', '.join(pop() for _ in range(min(n,200))))
        elif op==0x43:
            try:n=int(float(pop()))
            except:n=0
            p=[]
            for _ in range(min(n,100)): v=pop(); p.append('%s:%s'%(pop(),v))
            st.append('{%s}'%', '.join(p))
        elif op==0x4C: v=pop(); st+= [v,v]
        elif op==0x4D: a=pop(); c=pop(); st+=[a,c]
        elif op==0x50: st.append('(%s+1)'%pop())
        elif op==0x51: st.append('(%s-1)'%pop())
        elif op in(0x4A,0x4B,0x18): pass
        elif op==0x44: st.append('typeof(%s)'%pop())
        elif op==0x3E: emit('return '+pop())
        elif op==0x87: regs=dict(regs); emit('r%d = %s'%(d[0],st[-1] if st else '?')); regs.pop(d[0],None)
        elif op==0x9D: emit('if %s goto %04x'%(pop(),i+struct.unpack('<h',d)[0]))
        elif op==0x99: emit('goto %04x'%(i+struct.unpack('<h',d)[0]))
        elif op in(0x9B,0x8E):
            nm,j=cstr(d,0); n=struct.unpack('<H',d[j:j+2])[0]; j+=2; rg={}
            ps=[]
            if op==0x8E:
                rc=d[j]; fl=struct.unpack('<H',d[j+1:j+3])[0]; j+=3; r=1
                for bit,nn in((1,'this'),(4,'arguments'),(16,'super'),(64,'_root'),(128,'_parent'),(256,'_global')):
                    if fl&bit: rg[r]=nn; r+=1
                for _ in range(n):
                    q=d[j]; s,j=cstr(d,j+1); ps.append(s)
                    if q: rg[q]=s
            else:
                for _ in range(n): s,j=cstr(d,j); ps.append(s)
            cl=struct.unpack('<H',d[j:j+2])[0]
            sub=[]; dis(b[i:i+cl],sub,ind+1,pool,rg); i+=cl
            if nm: emit('function %s(%s)'%(nm,', '.join(ps))); out+=sub
            else:
                st.append('FUNC@%x'%pos); emit('FUNC@%x = function(%s)'%(pos,', '.join(ps))); out+=sub
        elif op==0x81: emit('gotoFrame %d'%struct.unpack('<H',d)[0])
        elif op==0x8C: emit('gotoLabel %s'%cstr(d,0)[0])
        elif op==0x06: emit('play')
        elif op==0x07: emit('stop')
        elif op==0x9F: emit('gotoFrame2 '+pop())
        elif op==0x55: st.append('enum(%s)'%pop())
        elif op==0x69: a=pop(); emit('extends %s %s'%(pop(),a))
        elif op==0x22: m=pop(); st.append('getprop(%s,%s)'%(pop(),m))
        elif op==0x23: v=pop(); m=pop(); emit('setprop(%s,%s,%s)'%(pop(),m,v))
        else: emit('op_%02x %s'%(op,d.hex()))
    if st: out.append('  '*ind+'; stack: '+' | '.join(st)[:300])
def tags(b,i,out,ctx):
    exp={}
    while i<len(b):
        h=struct.unpack('<H',b[i:i+2])[0]; i+=2; t=h>>6; n=h&63
        if n==63: n=struct.unpack('<I',b[i:i+4])[0]; i+=4
        d=b[i:i+n]; i+=n
        if t==12: out.append('== DoAction %s'%ctx); dis(d,out,1,[],{})
        elif t==59: out.append('== InitAction sprite %d %s'%(struct.unpack('<H',d[:2])[0],ctx)); dis(d[2:],out,1,[],{})
        elif t==39: tags(d,4,out,'sprite %d'%struct.unpack('<H',d[:2])[0])
        elif t==56:
            c=struct.unpack('<H',d[:2])[0]; j=2
            for _ in range(c): k=struct.unpack('<H',d[j:j+2])[0]; s,j=cstr(d,j+2); out.append('EXPORT %d %s'%(k,s))
        elif t in(26,70):
            f=d[0]; j=1+(t==70); j+=2
            if f&2: k=struct.unpack('<H',d[j:j+2])[0]
            else: k=-1
            if f&32:
                z=d[j:]; 
                import re
                m=re.findall(rb'[A-Za-z_][\w]{2,40}(?=\0)',z); out.append('  place %s %s names %s'%(k,ctx,m[:1]))
        elif t==0: break
b=open(sys.argv[1],'rb').read(); nb=b[8]>>3; i=8+(5+4*nb+7)//8+4
out=[]; tags(b,i,out,'root'); print('\n'.join(out))
