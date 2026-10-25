#!/usr/bin/env python3
"""Expand the pinned Bionic error names using Android headers, never host errno."""
import json
from pathlib import Path
import re
import subprocess
import sys
source,clang,sysroot,output=sys.argv[1:5]
source=Path(source).resolve(strict=True);output=Path(output)
text=source.read_text()
translation='#include <errno.h>\n#define __BIONIC_ERRDEF(number, description) CORDIAL_GENERATED_ERROR(number, description)\n#include '+json.dumps(str(source))+'\n'
expanded=subprocess.check_output([clang,'--target=x86_64-linux-android26','--sysroot='+sysroot,'-E','-P','-x','c','-'],input=translation,text=True)
rows=re.findall(r'^CORDIAL_GENERATED_ERROR\((\d+), ("(?:[^"\\]|\\.)*")\)$',expanded,re.M)
assert len(rows)==132 and len({int(n) for n,_ in rows})==132
assert min(int(n) for n,_ in rows)==0 and max(int(n) for n,_ in rows)==133
notice=text[:text.index('*/')+2]
result=notice+'\n\n// Generated with Android x86-64 NDK headers; see generate-error-strings.py.\n'
result+=''.join('ANDROID_ERROR('+number+', '+description+')\n' for number,description in rows)
if '--check' in sys.argv[5:]:
    assert output.read_text()==result,'Generated Android error table differs'
else:
    output.write_text(result)
print('Verified 132 Android-numbered Bionic error descriptions')
