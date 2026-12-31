import sys,os
a=open("/build/e5/template.txt").read().split("\n")
out=[];i=0
bad=("WPEPlatform","glib-2.0","gio-unix","JavaScriptCoreGLib","libsoup")
while i<len(a):
    x=a[i]
    if x=="-isystem":
        y=a[i+1]
        if any(b in y for b in bad): i+=2; continue
        out+= [x,y]; i+=2; continue
    if x.startswith("-I") and any(b in x for b in bad): i+=1; continue
    if x in ("-DJSC_GLIB_API_ENABLED",): i+=1; continue
    out.append(x); i+=1
comp=out[0]; rest=out[1:]
pre=["-I/build/e5/config","-I/build/e5/poison","-I/build/e5/overlay","-I/build/e5/overlay/WebCore","-idirafter/build/webkit-engine/out/obj/freebsd15-amd64-nogst-rt6/WebCore/PrivateHeaders/WebCore","-DUSE_GLIB=0","-DUSE_SOUP=0","-DUSE_CURL=1","-Wno-macro-redefined","-ferror-limit=0","-fsyntax-only","-fno-color-diagnostics","-Wno-everything"]
extra=sys.argv[2:]
if os.environ.get("GS"):
    gsbad=("UIProcess/wpe","UIProcess/API/wpe","Shared/wpe","UIProcess/glib")
    rest=[r for r in rest if not (r.startswith("-I") and any(r.endswith(b) for b in gsbad))]
    W="/build/webkit-engine/src/WebKit/Source/WebKit/"
    pre=pre+["-DUSE_GNUSTEP_BACKEND=1","-DUSE_INSPECTOR_SOCKET_SERVER=1","-I"+W+"UIProcess/gnustep","-I"+W+"UIProcess/API/C/gnustep","-I"+W+"Shared/gnustep","-idirafter"+W+"UIProcess/glib","-idirafter"+W+"UIProcess/wpe","-idirafter/build/webkit-engine/src/WebKit/Source/JavaScriptCore/inspector/remote/socket","-idirafter/build/webkit-engine/src/WebKit/Source/JavaScriptCore/inspector/remote","-idirafter/build/webkit-engine/out/obj/freebsd15-amd64-nogst-rt6/JavaScriptCore/PrivateHeaders/JavaScriptCore"]
print(" ".join([comp]+pre+extra+[r if " " not in r and "\"" not in r else "\x27"+r+"\x27" for r in rest]+[sys.argv[1]]))
