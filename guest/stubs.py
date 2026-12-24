import re,sys
syms,code,source,out,script,call=sys.argv[1:7]
found=[]
for line in open(syms):
    f=line.split()
    if len(f)>7 and f[3]=='FUNC' and f[6]!='UND':
        n,_,v=f[7].partition('@')
        found.append((int(f[1],16),n,v.strip('@')))
found.sort()
names=[n for _,n,_ in found]
base=found[0][0]
if [a for a,_,_ in found]!=[base+16*i for i in range(len(found))]:sys.exit('unexpected layout')
service=int(re.search(r'svc\s+#(0x[0-9a-f]+)',open(code).read()).group(1),16)
wrapped=set(re.findall(call+r'\((\w+)\)',re.sub(r'#define.*','',open(source).read())))
missing=wrapped-set(names)
if missing:sys.exit('not in the engine: '+', '.join(sorted(missing)))
o=['.text','.p2align 4','stubs:']
for i,n in enumerate(names):
    s=('host_' if n in wrapped else '')+n
    o+=[f'.globl {s}',f'.type {s},%function']+([f'.hidden {s}'] if n in wrapped else [])+[f'{s}:',f'movz x16,#{i}',f'svc #{service}','ret','nop']
o+=['.p2align 2','register:',f'mov x0,#{service}','adrp x1,names','add x1,x1,:lo12:names','adrp x2,stubs','add x2,x2,:lo12:stubs',f'movz x3,#{len(names)}','svc #2','ret','.section .init_array,"aw",%init_array','.p2align 3','.quad register','.section .data.rel.ro,"aw"','.p2align 3','names:']
o+=[f'.quad n{i}' for i in range(len(names))]+['.section .rodata.str1.1,"aMS",%progbits,1']
for i,n in enumerate(names):o+=[f'n{i}:',f'.asciz "{n}"']
open(out,'w').write('\n'.join(o+['.section .note.GNU-stack,"",%progbits','']))
sets={}
for _,n,v in found:sets.setdefault(v,[]).append(n)
if list(sets)==['']:open(script,'w').write('{ global: '+';'.join(names)+'; local: *; };\n')
else:
    first=True
    with open(script,'w') as f:
        for v,l in sets.items():
            f.write(v+'{ global: '+';'.join(l)+';'+(' local: *;' if first else '')+'};\n')
            first=False
print(len(names),'functions,',len(wrapped),'wrapped')
