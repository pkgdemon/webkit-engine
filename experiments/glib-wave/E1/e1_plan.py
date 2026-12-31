#!/usr/bin/env python3
# e1_plan.py PLAN.txt COMPDB OUTDIR: split `ninja -n -v` output into generator
# commands (gens.txt, run in order) and compile commands (cmds.txt, syntax-only).
import sys, json, re, os, shlex
plan, compdb, outdir = sys.argv[1:4]
db = {}
for e in json.load(open(compdb)):
    db[e['command']] = e
gens, cmds = [], []
for line in open(plan, errors='replace'):
    m = re.match(r'^\[\d+/\d+\] (.*)$', line.rstrip('\n'))
    if not m: continue
    c = m.group(1)
    if ' -c ' in c and ' -o ' in c and ('clang' in c or 'ccache' in c):
        e = db.get(c)
        a = shlex.split(c)
        src = a[a.index('-c') + 1]
        out = []
        i = 0
        while i < len(a):
            x = a[i]
            if x in ('-o', '-MF', '-MT', '-MQ'): i += 2; continue
            if x in ('-MD', '-MMD', '-c'): i += 1; continue
            out.append(x); i += 1
        d = e['directory'] if e else '/build/webkit-engine/out/obj/freebsd15-amd64-noglib'
        cmds.append('%s\t%s\t%s' % (src, d, ' '.join(shlex.quote(x) for x in out + ['-fsyntax-only'])))
    elif 'Linking' in c or ' -shared ' in c or c.startswith(': &&') or 'llvm-ar' in c or '/ar ' in c:
        continue
    else:
        gens.append(c)
open(os.path.join(outdir, 'gens.txt'), 'w').write('\n'.join(gens) + '\n')
open(os.path.join(outdir, 'cmds.txt'), 'w').write('\n'.join(cmds) + '\n')
print(len(gens), 'generators', len(cmds), 'compiles')
