#!/usr/bin/env python3
"""Differential instruction fuzzer: niras vs GNU as.  usage: fuzz.py [--32] [niras-path]"""
import itertools, random, subprocess, sys, os, re, tempfile

M32 = '--32' in sys.argv
args = [a for a in sys.argv[1:] if not a.startswith('--')]
NIRAS = args[0] if args else os.path.join(os.path.dirname(__file__), '..', 'niras')
random.seed(1)

if M32:
    R64 = []
    R32 = ['eax','ecx','edx','ebx','esp','ebp','esi','edi']
    R16 = ['ax','cx','dx','bx','sp','bp','si','di']
    R8 = ['al','cl','dl','bl','ah','ch','dh','bh']
    MEMS = ['(%eax)','8(%ebp)','-4(%esp)','0x12345678(%eax,%ebx,4)','(%esi)','sym','sym+4','0x10','(,%eax,8)',
            '%gs:0x28','1(%ecx,%edx,2)','(%ebp)','0x80(%edi)','-0x81(%ebx)','sym(,%ecx,4)','(%esp)']
    XMM = ['xmm%d' % i for i in range(8)]
else:
    R64 = ['rax','rcx','rdx','rbx','rsp','rbp','rsi','rdi','r8','r9','r12','r13','r15']
    R32 = ['eax','ecx','edx','ebx','esp','ebp','esi','edi','r8d','r10d','r13d','r15d']
    R16 = ['ax','cx','dx','bx','sp','bp','si','di','r8w','r11w','r14w']
    R8 = ['al','cl','dl','bl','spl','bpl','sil','dil','r8b','r9b','r15b','ah','ch']
    MEMS = ['(%rax)','8(%rbp)','-4(%rsp)','0x12345678(%rax,%rbx,4)','(%r12)','(%r13)','0(%r13)','sym(%rip)',
            'sym','0x10','(,%rax,8)','%fs:0x28','1(%r9,%r10,2)','(%eax)','sym+4(%rip)','(%rsp)','0x80(%rdi)',
            '-0x81(%rbx)','(%r12,%r13,8)','sym(,%rcx,4)','%gs:(%rax)']
    XMM = ['xmm%d' % i for i in range(16)]
IMMS = ['0','1','5','-1','127','128','255','256','-128','-129','0x7fff','0x8000','0xfffe','0x7fffffff','0x80000000',
        '-0x80000000','0xffffffff','sym','sym+8']
IMMS64 = IMMS + ['0x100000000','0x123456789a','-0x80000001']
MMX = ['mm%d' % i for i in range(8)]
ST = ['st','st(1)','st(3)']

def reg(r): return '%' + r
def pick(l, n): return random.sample(l, min(n, len(l)))

lines = []
def add(*a): lines.append('\t' + ' '.join(a))

SUF = {8: 'b', 16: 'w', 32: 'l', 64: 'q'}
SIZES = [(8, R8), (16, R16), (32, R32)] + ([] if M32 else [(64, R64)])

def forms2(op, sizes=SIZES, imm=True, suffix=True, regreg=True, n=6):
    for bits, regs in sizes:
        s = SUF[bits]
        rs = pick(regs, n)
        for a in rs:
            for b in pick(regs, 3):
                if regreg:
                    add(op, reg(b) + ',', reg(a))
            for m in pick(MEMS, n):
                add(op, reg(a) + ',', m)
                add(op, m + ',', reg(a))
            if imm:
                il = IMMS64 if bits == 64 else IMMS
                for i in pick(il, n):
                    add(op, '$' + i + ',', reg(a))
        if suffix:
            for m in pick(MEMS, 4):
                add(op + s, reg(rs[0]) + ',', m)
                if imm:
                    for i in pick(IMMS, 5):
                        add(op + s, '$' + i + ',', m)

def forms1(op, sizes=SIZES, n=6):
    for bits, regs in sizes:
        for a in pick(regs, n):
            add(op, reg(a))
        for m in pick(MEMS, n):
            add(op + SUF[bits], m)

for op in ['add','or','adc','sbb','and','sub','xor','cmp','test','xchg']:
    forms2(op)
for op in ['not','neg','mul','imul','div','idiv','inc','dec']:
    forms1(op)
forms2('mov')
for op in ['shl','shr','sar','rol','ror','rcl','rcr','sal']:
    for bits, regs in SIZES:
        for a in pick(regs, 3):
            add(op, '$1,', reg(a)); add(op, '$3,', reg(a)); add(op, '%cl,', reg(a)); add(op, reg(a))
        for m in pick(MEMS, 3):
            add(op + SUF[bits], '$1,', m); add(op + SUF[bits], '$5,', m); add(op + SUF[bits], '%cl,', m); add(op + SUF[bits], m)
for op in ['shld','shrd']:
    for bits, regs in SIZES[1:]:
        for a in pick(regs, 3):
            b = random.choice(regs)
            add(op, '$3,', reg(a) + ',', reg(b)); add(op, '%cl,', reg(a) + ',', reg(b))
        for m in pick(MEMS, 2):
            add(op, '$3,', reg(random.choice(regs)) + ',', m)
for bits, regs in SIZES[1:]:
    for a in pick(regs, 4):
        for b in pick(regs, 2):
            add('imul', reg(b) + ',', reg(a))
            for i in pick(IMMS, 5): add('imul', '$' + i + ',', reg(b) + ',', reg(a)); add('imul', '$' + i + ',', reg(a))
        for m in pick(MEMS, 3):
            add('imul', m + ',', reg(a)); add('imul', '$7,', m + ',', reg(a))
    for op in ['bsf','bsr','popcnt','lzcnt','tzcnt','bt','bts','btr','btc'] + (['lea'] if bits != 16 else []) + ['cmovne','cmovl','cmova','cmovs']:
        for a in pick(regs, 2):
            for b in pick(regs, 2): add(op, reg(b) + ',', reg(a))
            for m in pick(MEMS, 3): add(op, m + ',', reg(a))
            if op in ('bt','bts','btr','btc'): add(op, '$3,', reg(a))
    for op in ['bswap']:
        for a in regs: 
            if bits >= 32: add(op, reg(a))
for op in ['sete','setne','setl','setg','seta','setb','setbe','sets','setp','setnp','seto','setz','setnz','setae','setle']:
    for a in pick(R8, 3): add(op, reg(a))
    add(op, '(%eax)' if M32 else '(%rax)')
for op in ['xadd','cmpxchg']:
    for bits, regs in SIZES:
        for a in pick(regs, 2):
            add(op, reg(a) + ',', reg(random.choice(regs)))
            for m in pick(MEMS, 2): add('lock ' + op, reg(a) + ',', m)
for bits, regs in SIZES[1:]:
    for a in pick(regs, 4):
        add('push', reg(a)) if bits != 32 or M32 else None
        add('pop', reg(a)) if bits != 32 or M32 else None
for i in IMMS: add('push', '$' + i)
for m in MEMS: add('push', m); add('pop', m); add('call', '*' + m); add('jmp', '*' + m)
for a in (R32 if M32 else R64): add('call', '*' + reg(a)); add('jmp', '*' + reg(a))
# movzx/movsx
for bits, regs in SIZES[1:]:
    for a in pick(regs, 3):
        for b in pick(R8, 3):
            add('movzb' + SUF[bits], reg(b) + ',', reg(a)); add('movsb' + SUF[bits], reg(b) + ',', reg(a))
        for m in pick(MEMS, 3):
            add('movzb' + SUF[bits], m + ',', reg(a)); add('movsb' + SUF[bits], m + ',', reg(a))
            if bits > 16:
                add('movzw' + SUF[bits], m + ',', reg(a)); add('movsw' + SUF[bits], m + ',', reg(a))
        if bits > 16:
            for b in pick(R16, 2): add('movzw' + SUF[bits], reg(b) + ',', reg(a)); add('movsw' + SUF[bits], reg(b) + ',', reg(a))
if not M32:
    for a in pick(R64, 4):
        for b in pick(R32, 3): add('movslq', reg(b) + ',', reg(a)); add('movsxd', reg(b) + ',', reg(a))
        for m in pick(MEMS, 2): add('movslq', m + ',', reg(a))
    for a in pick(R64, 3):
        for i in IMMS64: add('movabs', '$' + i + ',', reg(a))
        add('movabs', '0x123456789abcdef0,', '%rax'); add('movabs', '%rax,', '0x123456789abcdef0')
else:
    for m in ['0x10','sym']:
        add('movl', m + ',', '%eax'); add('movl', '%eax,', m); add('movb', '%al,', m); add('movw', '%ax,', m)
for z in ['nop','ret','leave','cltd','cltq','cwtl','cbtw','cwtd','cqto','pushf','popf','sahf','lahf','hlt','cpuid','rdtsc',
          'syscall','ud2','int3','cld','std','cli','sti','clc','stc','cmc','pause','lfence','mfence','sfence','emms',
          'xlat','endbr64','endbr32','fld1','fldz','fchs','fabs','fsqrt','fsin','fcos','fucompp','fcompp','fwait',
          'fninit','fnclex','fprem','fscale','frndint','fxch','fnop','rdtscp','xgetbv','swapgs','sysret','wrmsr','rdmsr',
          'cwde','cdq','cqo','retq','leaveq','pushfq','popfq','iretq','int $3','int $0x80','ret $8','lret','nopw','nopl (%rax)',
          'xchg %ax,%ax','data16','enter $8,$0','in $0x60,%al','out %al,$0x80','inb (%dx),%al','outl %eax,(%dx)','insb','outsw','rep stosb',
          'rep movsq','rep stosl','repne scasb','rep movsb','lock incl (%eax)','cmpsb','lodsb','stosw','movsl','scasl']:
    if M32 and any(w in z for w in ['q','rdtscp','swapgs','sysret','endbr64']) and 'rep' not in z and z not in ('push','pop'):
        if z.endswith('q') or 'rax' in z: continue
    add(z)
# x87
for op in ['fadd','fsub','fsubr','fmul','fdiv','fdivr','fcom','fcomp','faddp','fsubp','fsubrp','fmulp','fdivp','fdivrp']:
    for a in ST: add(op, '%' + a)
    add(op, '%st,', '%st(2)'); add(op, '%st(2),', '%st'); add(op); add(op + 's', '(%eax)' if M32 else '(%rax)'); add(op + 'l', '8(%ebp)' if M32 else '8(%rbp)')
for op in ['fiadds','fiaddl','fisubl','fimulll'.replace('ll','l'),'fidivs','ficoml','ficompl']:
    add(op, '(%eax)' if M32 else '(%rax)')
for op in ['flds','fldl','fldt','fsts','fstl','fstps','fstpl','fstpt','filds','fildl','fildll','fists','fistl','fistps','fistpl','fistpll',
           'fisttpl','fisttpll','fldcw','fnstcw','fstcw','fnstsw','fstsw','fldenv','fnstenv','frstor','fnsave','fbld','fbstp']:
    for m in pick(MEMS, 3): add(op, m)
for op in ['fld','fst','fstp','fxch','fucom','fucomp','ffree']:
    for a in ST: add(op, '%' + a)
for op in ['fcomi','fcomip','fucomi','fucomip','fcmovb','fcmove','fcmovbe','fcmovu','fcmovnb','fcmovne','fcmovnbe','fcmovnu']:
    add(op, '%st(2),', '%st')
add('fnstsw', '%ax'); add('fstsw', '%ax')
# SSE & co
SS_RR = """addps addss addpd addsd subps subss subpd subsd mulps mulss mulpd mulsd divps divss divpd divsd minps minss minpd minsd
maxps maxss maxpd maxsd sqrtps sqrtss sqrtpd sqrtsd andps andpd andnps andnpd orps orpd xorps xorpd unpcklps unpckhps unpcklpd
unpckhpd movups movupd movaps movapd movdqa movdqu movss movsd ucomiss ucomisd comiss comisd cvtps2pd cvtpd2ps cvtss2sd cvtsd2ss
cvtdq2ps cvtps2dq cvttps2dq cvtdq2pd cvttpd2dq cvtpd2dq rsqrtps rsqrtss rcpps rcpss haddps haddpd hsubps hsubpd addsubps addsubpd
punpcklbw punpcklwd punpckldq punpcklqdq punpckhbw punpckhwd punpckhdq punpckhqdq packsswb packssdw packuswb pcmpeqb pcmpeqw pcmpeqd
pcmpgtb pcmpgtw pcmpgtd paddb paddw paddd paddq psubb psubw psubd psubq pmullw pmulhw pmuludq pmaddwd pand pandn por pxor pavgb pavgw
pminub pmaxub pminsw pmaxsw psadbw paddsb paddsw paddusb paddusw psubsb psubsw psubusb psubusw pmulhuw psllw pslld psllq psrlw psrld
psrlq psraw psrad pshufb phaddw phaddd phsubw psignb pabsb pabsw pabsd pmulhrsw pmaddubsw ptest pmovsxbw pmovzxbw pmovzxdq pmuldq pcmpeqq
packusdw pcmpgtq pminsd pmaxsd pminud pmaxud pmulld phminposuw aesenc aesenclast aesdec aesdeclast aesimc lddqu movddup movshdup movsldup
pminsb pmaxsb pminuw pmaxuw""".split()
for op in SS_RR:
    for a in pick(XMM, 2):
        add(op, '%' + random.choice(XMM) + ',', '%' + a)
        for m in pick(MEMS, 2): add(op, m + ',', '%' + a)
for op in ['movaps','movups','movapd','movupd','movdqa','movdqu','movss','movsd','movntps','movntpd','movntdq','movq','movlps','movhps','movlpd','movhpd']:
    for m in pick(MEMS, 3): add(op, '%' + random.choice(XMM) + ',', m)
for op in ['movlps','movhps','movlpd','movhpd']:
    for m in pick(MEMS, 2): add(op, m + ',', '%xmm1')
for op in ['pshufd','pshufhw','pshuflw','shufps','shufpd','cmpps','cmpss','cmppd','cmpsd','roundps','roundss','roundpd','roundsd','blendps',
           'blendpd','pblendw','palignr','dpps','dppd','mpsadbw','pclmulqdq','pcmpistri','pcmpestri','insertps','aeskeygenassist']:
    for a in pick(XMM, 2):
        add(op, '$3,', '%' + random.choice(XMM) + ',', '%' + a)
        add(op, '$0x1f,', MEMS[0] + ',', '%' + a)
for op in ['psllw','pslld','psllq','psrlw','psrld','psrlq','psraw','psrad','psrldq','pslldq']:
    add(op, '$3,', '%xmm2'); add(op, '$3,', '%xmm9' if not M32 else '%xmm7'); add(op, '$3,', '%mm1') if op[-1] != 'q' or op not in ('psrldq','pslldq') else None
for op in ['cmpeqps','cmpltss','cmpnlepd','cmpunordsd','cmpordps','cmpneqss']:
    add(op, '%xmm1,', '%xmm2')
for a in pick(R32, 3):
    add('movd', reg(a) + ',', '%xmm1'); add('movd', '%xmm2,', reg(a)); add('movd', reg(a) + ',', '%mm1')
    add('cvtsi2sd', reg(a) + ',', '%xmm1'); add('cvtsi2ss', reg(a) + ',', '%xmm1'); add('cvttsd2si', '%xmm1,', reg(a)); add('cvttss2si', '%xmm1,', reg(a))
    add('cvtsd2si', '%xmm1,', reg(a)); add('cvtss2si', '%xmm1,', reg(a)); add('movmskps', '%xmm1,', reg(a)); add('pmovmskb', '%xmm1,', reg(a))
    add('pextrw', '$2,', '%xmm1,', reg(a)); add('pinsrw', '$2,', reg(a) + ',', '%xmm1'); add('pextrd', '$1,', '%xmm1,', reg(a)); add('pinsrd', '$1,', reg(a) + ',', '%xmm1')
    add('cvtsi2sdl', reg(a) + ',', '%xmm1'); add('crc32l', reg(a) + ',', '%eax'); add('crc32b', '%al,', reg(a))
for m in pick(MEMS, 3):
    add('movd', m + ',', '%xmm1'); add('movd', '%xmm1,', m); add('cvtsi2sdl', m + ',', '%xmm1'); add('cvttsd2si', m + ',', '%eax')
    add('ldmxcsr', m); add('stmxcsr', m); add('fxsave', m); add('fxrstor', m); add('prefetcht0', m); add('prefetchnta', m); add('clflush', m)
    add('lgdt', m); add('lidt', m); add('invlpg', m); add('cmpxchg8b', m); add('lea', m + ',', '%eax')
    add('movq', m + ',', '%xmm1'); add('movq', '%xmm1,', m); add('movq', m + ',', '%mm1'); add('movq', '%mm1,', m)
    add('movntq', '%mm1,', m); add('movnti', '%eax,', m); add('pextrb', '$1,', '%xmm1,', m); add('pextrw', '$1,', '%xmm1,', m)
    add('xsave', m); add('xrstor', m); add('nopl', m); add('nopw', m); add('lock cmpxchgl', '%ecx,', m)
add('movq', '%xmm1,', '%xmm2'); add('movq', '%mm1,', '%mm2'); add('movhlps', '%xmm1,', '%xmm2'); add('movlhps', '%xmm1,', '%xmm2')
add('pxor', '%mm1,', '%mm2'); add('paddb', '%mm1,', '%mm2'); add('movq2dq', '%mm1,', '%xmm2'); add('maskmovdqu', '%xmm1,', '%xmm2')
add('pblendvb', '%xmm0,', '%xmm1,', '%xmm2'); add('blendvps', '%xmm1,', '%xmm2'); add('movdq2q', '%xmm1,', '%mm2')
if not M32:
    for a in pick(R64, 3):
        add('movq', reg(a) + ',', '%xmm1'); add('movq', '%xmm1,', reg(a)); add('cvtsi2sdq', reg(a) + ',', '%xmm1'); add('cvtsi2sd', reg(a) + ',', '%xmm1')
        add('cvttsd2si', '%xmm1,', reg(a)); add('cvttss2si', '%xmm1,', reg(a)); add('pextrq', '$1,', '%xmm1,', reg(a)); add('pinsrq', '$1,', reg(a) + ',', '%xmm1')
        add('popcnt', reg(a) + ',', reg(a)); add('crc32q', reg(a) + ',', '%rax'); add('rdfsbase', reg(a)); add('wrgsbase', reg(a)); add('rdrand', reg(a))
        add('movq', reg(a) + ',', '%mm1'); add('movq', '%mm1,', reg(a)); add('mov', '%cr0,', reg(a)); add('mov', reg(a) + ',', '%cr3'); add('mov', reg(a) + ',', '%dr7')
    for m in pick(MEMS, 3): add('cmpxchg16b', m); add('fxsave64', m); add('movntiq', '%rax,', m)
for sr in ['es','cs','ss','ds','fs','gs']:
    add('mov', '%' + sr + ',', '%eax'); add('mov', '%eax,', '%' + sr) if sr != 'cs' else None
    add('mov', '%' + sr + ',', '%ax')
    if sr in ('fs','gs'): add('push', '%' + sr); add('pop', '%' + sr)
    if M32 and sr in ('es','ds','ss','cs'): add('push', '%' + sr)
    add('mov', '%' + sr + ',', MEMS[0]); add('mov', MEMS[0] + ',', '%' + sr) if sr != 'cs' else None
for m in pick(MEMS, 3):
    for op in ['lldt','ltr','verr','verw','lmsw','sldt','str','smsw']: add(op, m)
    add('lar', m + ',', '%eax'); add('lsl', m + ',', '%eax'); add('lfs', m + ',', '%eax'); add('lss', m + ',', '%eax')
for a in pick(R16, 2): add('lldt', reg(a)); add('smsw', reg(a))
add('lcall', '*(%eax)') if M32 else add('lcall', '*(%rax)'); add('ljmp', '*(%eax)') if M32 else add('ljmp', '*(%rax)')
if M32:
    for z in ['pusha','popa','pushal','popal','aaa','aas','daa','das','aam','aad','into','salc','inc %eax','dec %ecx','pushfl','popfl']: add(z)
    add('arpl', '%ax,', '%bx'); add('bound', '(%eax),', '%ecx'); add('lds', '(%eax),', '%ecx'); add('les', '(%eax),', '%ecx')
    add('ljmp', '$0x10,', '$0x1000'); add('lcall', '$0x10,', '$0x1000')
for a in pick(R32, 3): add('xchg', '%eax,', reg(a)); add('xchg', reg(a) + ',', '%eax'); add('in', '%dx,', '%eax'); add('out', '%eax,', '%dx')
add('in', '$0x10,', '%ax'); add('out', '%ax,', '$0x10'); add('inw', '(%dx),', '%ax'); add('outb', '%al,', '(%dx)')
add('xchg', '%ax,', '%bx'); add('xchg', '%ax,', '%cx')

text = '\n'.join(lines)
base = tempfile.mkdtemp()
hdr = '\t.text\n\t.globl sym\nsym:\n'
cur = list(lines)
asflag = '--32' if M32 else '--64'
removed = 0
# iteratively drop lines gas rejects
for it in range(5):
    src = hdr + '\n'.join(cur) + '\n'
    open(base + '/f.s', 'w').write(src)
    r = subprocess.run(['as', asflag, base + '/f.s', '-o', base + '/g.o'], capture_output=True, text=True)
    errs = set(int(m.group(1)) for m in re.finditer(r'f\.s:(\d+): Error', r.stderr))
    if not errs: break
    nl = len(hdr.split('\n')) - 1
    cur = [l for i, l in enumerate(cur) if (i + nl + 1) not in errs]
    removed += len(errs)
else:
    print('gas still failing'); sys.exit(2)
src = hdr + '\n'.join(cur) + '\n'
open(base + '/f.s', 'w').write(src)
subprocess.run(['as', '-W', asflag, base + '/f.s', '-o', base + '/g.o'], check=True, capture_output=True)
r = subprocess.run([NIRAS, asflag, base + '/f.s', '-o', base + '/n.o'], capture_output=True, text=True)
nerr = r.stderr.strip().split('\n') if r.stderr.strip() else []
bad = []
for e in nerr:
    m = re.match(r'.*f\.s:(\d+): error: (.*)', e)
    if m: bad.append((int(m.group(1)), m.group(2)))
fl = src.split('\n')
for ln, msg in bad[:int(os.environ.get('MAXSHOW', '60'))]:
    print('NIRAS ERROR:', fl[ln - 1].strip(), '--', msg)
print('lines:', len(cur), 'gas-rejected:', removed, 'niras-errors:', len(bad))
if not bad:
    def text_of(o):
        subprocess.run(['objcopy', '-O', 'binary', '-j', '.text', o, o + '.bin'], check=True)
        return open(o + '.bin', 'rb').read()
    a, b = text_of(base + '/n.o'), text_of(base + '/g.o')
    def rels(o):
        out = subprocess.run(['readelf', '-rW', o], capture_output=True, text=True).stdout
        return [' '.join(l.split()[:1] + l.split()[2:]) for l in out.split('\n') if re.match(r'^[0-9a-f]{8}', l)]
    if a == b:
        ra, rb = rels(base + '/n.o'), rels(base + '/g.o')
        if ra != rb:
            import difflib
            print('RELOC DIFF'); os.system('objdump -dr %s/g.o | grep -B2 -A1 "9cba:" ' % base)
            for l in list(difflib.unified_diff(rb, ra, 'gas', 'niras', lineterm='', n=0))[:30]:
                print(l)
            sys.exit(1)
        print('IDENTICAL .text bytes and relocations (%d relocs)' % len(ra))
    else:
        # locate differing instructions via disassembly
        def dis(o):
            out = subprocess.run(['objdump', '-d', '-r', '--no-show-raw-insn', o], capture_output=True, text=True).stdout
            return [re.sub(r'^\s*[0-9a-f]+:\s*', '', l) for l in out.split('\n') if re.match(r'^\s+[0-9a-f]+:', l)]
        subprocess.run(['objdump', '-d', base + '/n.o'], stdout=open(base + '/n.d', 'w'))
        subprocess.run(['objdump', '-d', base + '/g.o'], stdout=open(base + '/g.d', 'w'))
        nd = [re.sub(r'\s*#.*','',l.split('\t', 1)[1] if '\t' in l else l) for l in open(base + '/n.d').read().split('\n')[7:]]
        gd = [re.sub(r'\s*#.*','',l.split('\t', 1)[1] if '\t' in l else l) for l in open(base + '/g.d').read().split('\n')[7:]]
        import difflib
        cnt = 0
        for l in difflib.unified_diff(gd, nd, 'gas', 'niras', lineterm='', n=0):
            if l.startswith(('+++', '---', '@@')): continue
            print(l); cnt += 1
            if cnt > 80: break
        sys.exit(1)
sys.exit(1 if bad else 0)
