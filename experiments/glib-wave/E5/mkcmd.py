import json,sys,shlex
d=json.load(open("/tmp/rt6-compdb.json"))
# pick a WebKit C++ compile command as template
for e in d:
    c=e.get("command","")
    if "-DBUILDING_WebKit" in c and "UnifiedSource" in e["file"] and "/WebKit/" in e["file"] and " -c " in c:
        break
args=shlex.split(c)
out=[]; skip=False
i=0
while i < len(args):
    a=args[i]
    if a in ("-o","-c","-MF","-MT","-MQ"):
        i+=2; continue
    if a in ("-MD","-MMD") : i+=1; continue
    if a=="/usr/bin/ccache": i+=1; continue
    out.append(a); i+=1
open("/build/e5/template.txt","w").write("\n".join(out))
print(e["file"]); print(len(out))
print([a for a in out if "glib" in a.lower() or "wpe" in a.lower() or a.startswith("-isystem")][:40])
