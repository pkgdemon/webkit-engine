#!/usr/bin/env python3
# e1_run.py CMDS OUTLOG [JOBS]: run "<tag>\t<dir>\t<cmd>" lines in parallel,
# append "=== <tag>" + stderr to OUTLOG (errors keep their file:line form).
import sys, subprocess, concurrent.futures as cf
cmds = [l.rstrip('\n').split('\t', 2) for l in open(sys.argv[1]) if l.strip()]
jobs = int(sys.argv[3]) if len(sys.argv) > 3 else 14
def run(c):
    tag, d, cmd = c
    r = subprocess.run(cmd, shell=True, cwd=d, capture_output=True, text=True, errors='replace')
    return tag, r.returncode, r.stderr
with open(sys.argv[2], 'w') as out, cf.ThreadPoolExecutor(jobs) as ex:
    for tag, rc, err in ex.map(run, cmds):
        out.write('=== %s rc=%d\n%s' % (tag, rc, err)); out.flush()
print('done', len(cmds))
