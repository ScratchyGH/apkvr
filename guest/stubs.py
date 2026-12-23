import re,sys
text=open(sys.argv[1]).read()
wrapped=set(re.findall(r'X\((\w+)\)',open(sys.argv[2]).read()))
found={int(i,16):n for n,i in re.findall(r'<(vk\w+)>:\n[^\n]*mov\s+x16, #(0x[0-9a-f]+)',text)}
names=[found[i] for i in range(len(found))]
missing=wrapped-set(names)
if missing:sys.exit('not in the engine: '+', '.join(sorted(missing)))
o=['.text','.p2align 4','stubs:']
for i,n in enumerate(names):
    s=('host_' if n in wrapped else '')+n
    o+=[f'.globl {s}',f'.type {s},%function']+([f'.hidden {s}'] if n in wrapped else [])+[f'{s}:',f'movz x16,#{i}','svc #0x10','ret','nop']
o+=['.p2align 2','register:','mov x0,#0x10','adrp x1,names','add x1,x1,:lo12:names','adrp x2,stubs','add x2,x2,:lo12:stubs',f'movz x3,#{len(names)}','svc #2','ret','.section .init_array,"aw",%init_array','.p2align 3','.quad register','.section .data.rel.ro,"aw"','.p2align 3','names:']
o+=[f'.quad n{i}' for i in range(len(names))]+['.section .rodata.str1.1,"aMS",%progbits,1']
for i,n in enumerate(names):o+=[f'n{i}:',f'.asciz "{n}"']
open(sys.argv[3],'w').write('\n'.join(o+['.section .note.GNU-stack,"",%progbits',''])) 
open(sys.argv[4],'w').write('{global:vk*;local:*;};\n')
print(len(names),'functions,',len(wrapped),'wrapped')
