#!/usr/bin/env python3
"""Compile the unmodified pinned BSD source as an independent sequence oracle."""
import argparse,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('source');p.add_argument('cc');p.add_argument('output');p.add_argument('--check',action='store_true');a=p.parse_args()
with tempfile.TemporaryDirectory(prefix='cordial-random-oracle-') as directory:
 d=Path(directory)
 (d/'namespace.h').write_text('#undef __weak_alias\n#define _DIAGASSERT(x) ((void)0)\n')
 (d/'reentrant.h').write_text('#define mutex_lock(x) ((void)0)\n#define mutex_unlock(x) ((void)0)\n')
 (d/'oracle.c').write_text('''#include <stdio.h>
#include <stdlib.h>
int main(void){
 unsigned seeds[]={0,1,2,12345,0x7fffffff,0x80000000,0xfffffffe,0xffffffff};
 puts("/* Generated from pinned AOSP BSD random.c; do not hand-edit. */");
 puts("static const unsigned random_seeds[8]={0,1,2,12345,0x7fffffff,0x80000000,0xfffffffe,0xffffffff};");
 puts("static const int random_default[128]={");
 for(int i=0;i<128;++i)printf("%ld%s",random(),i==127?"};\\n":",");
 puts("static const int random_vectors[8][128]={");
 for(int j=0;j<8;++j){srandom(seeds[j]);putchar('{');for(int i=0;i<128;++i)printf("%ld%s",random(),i==127?"},\\n":",");}puts("};");
 return 0;
}''')
 # -fwrapv matches the reference engine's documented 32-bit wrapping arithmetic.
 subprocess.run([a.cc,'-std=gnu11','-O2','-fwrapv','-I'+str(d),str(Path(a.source).resolve()),str(d/'oracle.c'),'-o',str(d/'oracle')],check=True)
 output=subprocess.check_output([str(d/'oracle')])
 if a.check:
  assert Path(a.output).read_bytes()==output,'random vectors differ from pinned source'
 else:Path(a.output).write_bytes(output)
