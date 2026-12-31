#!/bin/bash
# batch.sh listfile outdir
mkdir -p $2
cat $1 | xargs -P 8 -I{} bash -c "f={}; n=\$(echo \$f | tr / _); /build/e5/cc.sh /build/webkit-engine/src/WebKit/Source/\$f > $2/\$n.log 2>&1; echo \$? \$f"
