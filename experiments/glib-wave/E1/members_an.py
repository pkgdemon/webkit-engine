import re, collections, sys, json
log = sys.argv[1]
cur=None; per=collections.defaultdict(list); rc={}
for line in open(log, errors='replace'):
    if line.startswith('=== '):
        t, r = line[4:].rstrip().rsplit(' rc=',1)
        cur=t.replace('/build/webkit-engine/src/WebKit/',''); rc[cur]=int(r); continue
    m=re.match(r'^([^:\s]+):(\d+):\d+: (fatal error|error): (.*)$', line.rstrip())
    if m:
        f=m.group(1)
        f=re.sub(r'^.*?/(Source/)', r'\1', f)
        f=re.sub(r'^.*?/WebCore/PrivateHeaders/WebCore/', 'Source/WebCore/(hdr)/', f)
        f=re.sub(r'^.*?/JavaScriptCore/PrivateHeaders/JavaScriptCore/', 'Source/JavaScriptCore/(hdr)/', f)
        f=re.sub(r'^.*?/WTF/Headers/wtf/', 'Source/WTF/wtf/', f)
        per[cur].append((f, int(m.group(2)), m.group(4)[:140]))
fails=[k for k,v in rc.items() if v]
print('members run', len(rc), 'failing', len(fails))
hdr=collections.Counter()
for mem in fails:
    for f in set(e[0] for e in per[mem]): hdr[f]+=1
print('error site file -> failing members')
for f,n in hdr.most_common(60): print(' %4d %s' % (n, f))
json.dump({k: per[k] for k in fails}, open(log + '.json', 'w'), indent=0)
