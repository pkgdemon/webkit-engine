#!/usr/bin/env python3
# ledger.py NINJA-LOG OUT.json: parse a `ninja -k 0` log into an error ledger:
# every "file:line:col: error: msg" (and fatal error), the failed ninja edges,
# grouped per file and per directory cluster.
import json, re, sys, collections

log, out = sys.argv[1], sys.argv[2]
err_re = re.compile(r'^([^:\s]+):(\d+):(\d+): (fatal error|error): (.*)$')
failed_re = re.compile(r'^FAILED: (.*)$')
incl_re = re.compile(r'^In file included from ([^:]+):(\d+):')

PORT = {'glib', 'gtk', 'wpe', 'soup', 'gstreamer', 'libwpe', 'atspi', 'playstation', 'win', 'cocoa', 'mac', 'ios', 'cf', 'WPEPlatform', 'curl', 'libav', 'unix', 'linux', 'generic', 'posix', 'skia'}

def rel(p):
    import os.path
    if not p.startswith('/'):
        # relative to out/obj/<preset>: ../../../src/WebKit/Source/... or DerivedSources/...
        p = os.path.normpath('/build/webkit-engine/out/obj/PRESET/' + p)
        p = p.replace('/build/webkit-engine/out/obj/PRESET/', '/build/webkit-engine/out/obj/')
    for pre in ('/build/webkit-engine/src/WebKit/', '/build/webkit-engine/out/obj/'):
        if p.startswith(pre):
            return p[len(pre):]
    return p

def cluster(p):
    s = p.split('/')
    if p.startswith('Source/WTF'): return 'WTF'
    if p.startswith('Source/JavaScriptCore'): return 'JSC'
    if p.startswith('Source/WebCore/PAL'): return 'PAL'
    if p.startswith('Source/WebCore'): return 'WebCore'
    if p.startswith('Source/WebKit/WPEPlatform'): return 'WPEPlatform'
    if '/API/glib/' in p or p.startswith('Source/WebKit/UIProcess/API/wpe/') or '/InjectedBundle/API/glib' in p or '/InjectedBundle/API/wpe' in p:
        return 'WebKit API/glib+wpe'
    if p.startswith('Source/WebKit/'):
        return 'WebKit ' + (s[2] if len(s) > 3 else '')
    if p.startswith('Source/ThirdParty'): return 'ThirdParty'
    if p.startswith('Source/'): return s[1]
    return 'derived:' + (s[0] if s else '?')

errors = []
failed = []
first_include = None
with open(log, errors='replace') as f:
    for line in f:
        line = line.rstrip('\n')
        m = failed_re.match(line)
        if m:
            failed.append(m.group(1)); first_include = None; continue
        m = incl_re.match(line)
        if m and first_include is None:
            first_include = rel(m.group(1)) + ':' + m.group(2)
        m = err_re.match(line)
        if m:
            p = rel(m.group(1))
            errors.append({'file': p, 'line': int(m.group(2)), 'kind': m.group(4), 'msg': m.group(5)[:300],
                           'included_from': first_include, 'edge': failed[-1] if failed else None})
            first_include = None

files = collections.OrderedDict()
for e in errors:
    d = files.setdefault(e['file'], {'file': e['file'], 'cluster': cluster(e['file']),
                                     'port_folder': any(x in PORT for x in e['file'].split('/')[:-1]),
                                     'errors': 0, 'first': None, 'msgs': collections.Counter()})
    d['errors'] += 1
    if not d['first']:
        d['first'] = '%d: %s' % (e['line'], e['msg'])
    key = re.sub(r"'[^']*'", "'X'", e['msg'])[:120]
    d['msgs'][key] += 1

clusters = collections.Counter()
cluster_files = collections.Counter()
for d in files.values():
    clusters[d['cluster']] += d['errors']; cluster_files[d['cluster']] += 1
    d['msgs'] = d['msgs'].most_common(5)

edges_by_target = collections.Counter()
for e in failed:
    m = re.search(r'CMakeFiles/([^/]+)\.dir', e)
    edges_by_target[m.group(1) if m else e.split('/')[0]] += 1

res = {'errors': len(errors), 'files_with_errors': len(files), 'failed_edges': len(failed),
       'failed_edges_by_target': edges_by_target.most_common(),
       'clusters': {k: {'files': cluster_files[k], 'errors': clusters[k]} for k in sorted(clusters, key=lambda k: -cluster_files[k])},
       'shared_files_with_errors': sum(1 for d in files.values() if not d['port_folder']),
       'port_files_with_errors': sum(1 for d in files.values() if d['port_folder']),
       'files': list(files.values())}
json.dump(res, open(out, 'w'), indent=1)
print(json.dumps({k: v for k, v in res.items() if k != 'files'}, indent=1))
