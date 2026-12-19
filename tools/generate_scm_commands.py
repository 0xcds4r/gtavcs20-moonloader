import json, re, sys

def main():
    header_path, sanny_path, ini_path, out_path = sys.argv[1:5]
    header=[]
    for line in open(header_path, encoding='utf-8'):
        m=re.search(r'scm_(\w+)\s*=\s*\{\s*0x([0-9a-fA-F]+),\s*"([^"]*)"', line)
        if m:
            header.append((int(m.group(2),16), m.group(1), m.group(3)))
    data=json.load(open(sanny_path, encoding='utf-8'))
    cmds={int(c['id'],16):c for e in data['extensions'] for c in e.get('commands',[])}
    ini={}
    for line in open(ini_path, errors='ignore'):
        m=re.match(r'([0-9A-Fa-f]{4})=(-?\d+),(.*)', line.strip())
        if m:
            ini[int(m.group(1),16)]=m.group(3)

    handle_types={'Char','Car','Object','Player','Boat','Heli','Blip','Pickup','ScriptFire','CarGenerator','Sound','Garage','Phone','Sphere','User3DMarker','WeaponType','ControllerMode','RadioChannel','ObjBuyIceCreamStatus'}

    def type_char(t):
        if t=='float': return 'f'
        if t in ('string','gxt_key','zone_key'): return 's'
        if t=='bool': return 'b'
        if t in handle_types: return 'u'
        if t=='arguments': return 'a'
        return 'i'

    def parse_ini_mask(desc, args):
        desc=re.split(r';|//',desc)[0]
        toks=[]; pos=0
        token_re=re.compile(r'%(\d+)[A-Za-z]+%')
        word_re=re.compile(r'[A-Za-z_]+|==|!=|>=|<=|[+\-*/]=|=')
        for m in token_re.finditer(desc):
            for w in word_re.findall(desc[pos:m.start()]): toks.append(('w',w))
            toks.append(('p',int(m.group(1)))); pos=m.end()
        for w in word_re.findall(desc[pos:]): toks.append(('w',w))
        outs=set()
        assigns={'=','+=','-=','*=','/='}
        for i,t in enumerate(toks):
            if t[0]=='p' and i+1<len(toks) and toks[i+1][0]=='w' and toks[i+1][1] in assigns:
                k=i
                while k>=0 and toks[k][0]=='p': outs.add(toks[k][1]); k-=1
        seen=False; i=0
        while i<len(toks):
            t=toks[i]
            if t[0]=='p': seen=True; i+=1; continue
            w=t[1].lower(); kw=False
            if seen and (w.startswith('store') or w in ('heading_to','wheelie_info_to','stoppie_info_to') or w.endswith('_info_to')): kw=True
            if kw:
                j=i+1
                while j<len(toks) and toks[j][0]=='p': outs.add(toks[j][1]); j+=1
                if j>i+1: i=j; continue
            i+=1
        mask=0
        for p in outs:
            if 1<=p<=len(args) and args[p-1]=='v':
                mask |= 1<<(p-1)
        return mask

    rows=[]
    for opcode,name,args in sorted(header):
        cmd=cmds.get(opcode)
        if cmd is None:
            raise SystemExit('missing sanny command for %04X %s' % (opcode,name))
        inputs=cmd.get('input') or []
        outputs=cmd.get('output') or []
        if isinstance(outputs,dict): outputs=[outputs]
        params=inputs+outputs
        types=''.join(type_char(p.get('type')) for p in params)
        if len(types) != len(args):
            if 'a' in args:
                # pad/truncate for variadic commands
                types=(types+'i'*len(args))[:len(args)]
            else:
                raise SystemExit('type length mismatch %04X %s args=%s types=%s' % (opcode,name,args,types))
        if opcode == 0x04C4:
            types = 'ffffff'
        if outputs:
            start=len(inputs); count=len(outputs)
            mask=((1<<count)-1)<<start
        else:
            mask=parse_ini_mask(ini.get(opcode,''), args)
        # validate mask v positions
        for i,ch in enumerate(args):
            if (mask>>i)&1 and ch!='v':
                raise SystemExit('bad output mask %04X %s args=%s mask=%x' % (opcode,name,args,mask))
        condition = bool((cmd.get('attrs') or {}).get('is_condition'))
        rows.append((opcode,name,args,types,mask,condition))

    with open(out_path,'w',encoding='utf-8') as f:
        f.write('// Generated from include/vcsscripting.h and VCS command metadata.\n')
        f.write('// Do not edit by hand.\n')
        f.write('static const ScmCommandInfo g_scmCommands[] = {\n')
        for opcode,name,args,types,mask,condition in rows:
            f.write('    { 0x%04x, 0x%04x, "%s", "%s", "%s", %s },\n' % (opcode,mask,name,args,types,'true' if condition else 'false'))
        f.write('};\n')
        f.write('static const size_t g_scmCommandCount = sizeof(g_scmCommands) / sizeof(g_scmCommands[0]);\n')
    print('generated', len(rows), 'commands to', out_path)

if __name__ == '__main__':
    main()
