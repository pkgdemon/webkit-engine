#!/usr/bin/env python3
# e1_members.py COMPDB NINJA-LOG OUTDIR [extra-plan.txt]
# For every FAILED unified-source edge in the log, write one -fsyntax-only
# command per member .cpp (so errors after a fatal error in a bundle show up).
# Non-unified failed edges are re-run whole. Writes OUTDIR/cmds.txt, one per
# line: "<tag>\t<directory>\t<command>".
import json, re, sys, os, shlex
compdb, log, outdir = sys.argv[1:4]
os.makedirs(outdir, exist_ok=True)
db = {e['output']: e for e in json.load(open(compdb)) if e.get('output')}
failed = []
for line in open(log, errors='replace'):
    if line.startswith('FAILED: '):
        failed.append(line[8:].strip().split()[0])
def syntax_only(cmd, src, member=None):
    a = shlex.split(cmd)
    incs = [x[2:] for x in a if x.startswith('-I')] + [a[i+1] for i, x in enumerate(a[:-1]) if x in ('-I', '-isystem')]
    if member:
        cand = [os.path.join(d, member) for d in incs]
        member = next((c for c in cand if os.path.exists(c)), None)
        if not member:
            return None
    out = []
    i = 0
    while i < len(a):
        x = a[i]
        if x in ('-o', '-MF', '-MT', '-MQ'): i += 2; continue
        if x in ('-MD', '-MMD', '-c'): i += 1; continue
        out.append(member if (member and x == src) else x); i += 1
    return ' '.join(shlex.quote(x) for x in out + ['-fsyntax-only'])
n = 0
with open(os.path.join(outdir, 'cmds.txt'), 'w') as f:
    for o in failed:
        e = db.get(o)
        if not e:
            continue
        src = e['file']
        path = src if src.startswith('/') else os.path.join(e['directory'], src)
        if '/unified-sources/' in path and os.path.exists(path):
            for line in open(path):
                m = re.match(r'#include "(.*\.(cpp|c|mm))"', line.strip())
                if m:
                    member = m.group(1)
                    cmd = syntax_only(e['command'], src, member)
                    if cmd is None:
                        print('unresolved', member); continue
                    f.write('%s\t%s\t%s\n' % (member, e['directory'], cmd)); n += 1
        else:
            f.write('%s\t%s\t%s\n' % (src, e['directory'], syntax_only(e['command'], src))); n += 1
print(n, 'commands from', len(failed), 'failed edges')
