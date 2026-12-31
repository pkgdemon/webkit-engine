#!/usr/bin/env python3
# e1_expand.py IN OUT: keep WebKit/WPEPlatform compiles; expand unified bundles to members.
import sys, re, os, shlex
skip = ('/WebCore/DerivedSources/', '/JavaScriptCore/DerivedSources/', '/ThirdParty/skia/', '/Source/WebCore/platform/')
out = open(sys.argv[2], 'w'); n = 0
for line in open(sys.argv[1]):
    if not line.strip(): continue
    src, d, cmd = line.rstrip('\n').split('\t', 2)
    if any(s in src for s in skip): continue
    if '/unified-sources/' not in src:
        out.write(line); n += 1; continue
    a = shlex.split(cmd)
    incs = [x[2:] for x in a if x.startswith('-I')] + [a[i+1] for i, x in enumerate(a[:-1]) if x in ('-I', '-isystem')]
    for l in open(src):
        m = re.match(r'#include "(.*\.(cpp|c))"', l.strip())
        if not m: continue
        p = next((os.path.join(i, m.group(1)) for i in incs if os.path.exists(os.path.join(i, m.group(1)))), None)
        if not p: print('unresolved', m.group(1)); continue
        out.write('%s\t%s\t%s\n' % (p, d, ' '.join(shlex.quote(p if x == src else x) for x in a))); n += 1
print(n, 'commands')
