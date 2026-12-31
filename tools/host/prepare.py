#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Changes two copies of NBlood in the current folder for demotest.sh: "ref"
# is upstream at a small screen size, "new" has the files that the badge's
# build patched. Both write the CRC of each picture to crc.txt.
import os
import re
import shutil

P = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def sub(f,pairs):
    s=open(f,errors='surrogateescape',newline='').read()
    for a,b in pairs:
        assert s.count(a)==1,(f,a,s.count(a)); s=s.replace(a,b)
    open(f,'w',errors='surrogateescape',newline='').write(s)
new = 'new/source'
gen = P + '/build/tanmatsu/esp-idf/nblood/source'
files=re.findall(r'nb_patch\((\S+)',open(P+'/components/nblood/patches.cmake').read())
for f in sorted(set(files)): shutil.copy(f'{gen}/{f}',f'{new}/{f}')
shutil.copy(P+'/components/nblood/port/bl_alloc.h',new+'/build/include/'); shutil.copy(P+'/components/nblood/port/bl_div.h',new+'/build/include/')
shutil.copy(P+'/components/nblood/port/bl_tanmatsu.h',new+'/build/include/')
open(new+'/build/src/smmalloc.cpp','w').write('''
#include <stdlib.h>
#include <time.h>
#include <stdint.h>
extern "C" {
void* bl_malloc(size_t n,size_t a){ if(!n)n=1; if(a<=16) return malloc(n); return aligned_alloc(a,(n+a-1)&~(a-1)); }
void* bl_realloc(void*p,size_t n){ return realloc(p,n?n:1); }
void bl_free(void*p){ free(p); }
void* bl_fast_realloc(void*p,size_t n){ return realloc(p,n); }
void bl_gettime(struct timespec*t){ clock_gettime(CLOCK_MONOTONIC,t); }
void* bl_resource_alloc(int n,bool last){ static unsigned c; if(!last && getenv("PURGE") && (++c%2)) return 0; return malloc(n); }
const char* bl_art_name(int,const char*n){ return n; }
uint32_t bl_menu_looks, bl_pad_looks;
void bl_forget_presses(void) {}
bool bl_music_play(const char*,bool){ return false; }
void bl_music_stop(void) {}
void bl_music_volume(int) {}
}
''')
for f in ('smmalloc_generic','smmalloc_tls'): open(f'{new}/build/src/{f}.cpp','w').write('')
sub('ref/source/build/src/engine.cpp',[("daupscaledxdim = max(640, daupscaledxdim);","daupscaledxdim = max(320, daupscaledxdim);"),("daupscaledydim = max(400, daupscaledydim);","daupscaledydim = max(200, daupscaledydim);")])
for t in ('ref','new'):
    s=t+'/source/'
    sub(s+'blood/src/demo.cpp',[("        if (engineFPSLimit())","        engineFPSLimit(); if (1)")])
    d=open(s+'blood/src/demo.cpp').read()
    # The game's clock follows the demo, one step for each picture.
    L=d.split('\n'); L.insert(379,'    { extern int prof_det; prof_det=1; }'); L.insert(382,'        totalclock = gNetFifoClock;'); open(s+'blood/src/demo.cpp','w').write('\n'.join(L))
    sub(s+'build/src/timer.cpp',[("    if (!clockTicksPerSecond) return;","    extern int prof_det; if (!clockTicksPerSecond || prof_det) return;")])
    sub(s+'build/src/engine.cpp',[("void videoNextPage(void)\n{",'''#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int prof_det;
static void prof_frame(void)
{
    if (!prof_det) return;
    static FILE *f; static int n, lim;
    if (!f) { f=fopen("crc.txt","w"); lim=atoi(getenv("PROF_FRAMES")); }
    videoBeginDrawing();
    fprintf(f,"%d %08x\\n",n,Bcrc32((uint8_t*)frameplace,xdim*ydim,0));
    if (n%300==200) { char nm[64]; sprintf(nm,"f%05d.ppm",n); FILE*g=fopen(nm,"wb"); fprintf(g,"P6 %d %d 255\\n",xdim,ydim); for(int i=0;i<xdim*ydim;i++) fwrite(&curpalettefaded[((uint8_t*)frameplace)[i]],1,3,g); fclose(g); }
    videoEndDrawing();
    if (++n>=lim) { fclose(f); _exit(0); }
}
void videoNextPage(void)
{
    prof_frame();
''')])
