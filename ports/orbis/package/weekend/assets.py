"""Build two OpenOrbis test libraries and the launcher's text screens."""
from pathlib import Path
import subprocess
from PIL import Image, ImageDraw, ImageFont

def build(output,stage,sdk):
    from os import environ
    env=dict(environ,OO_PS4_TOOLCHAIN=str(sdk))
    def run(*args):
        subprocess.run(list(map(str,args)),cwd=output,env=env,check=True)
    ext=output/'external'
    ext.mkdir()
    refs=stage/'weekend'
    refs.mkdir()
    for letter in ('A','B'):
        name='Robdux'+letter
        run('clang','--target=x86_64-pc-freebsd12-elf','-fPIC','-funwind-tables','-O2',
            '-DLETTER_'+letter,'--sysroot='+str(sdk),'-c',Path(__file__).with_name('letter.c'),'-o',name+'.o')
        run('ld.lld','-m','elf_x86_64','-pie','--export-dynamic','--script',sdk/'link.x','--eh-frame-hdr',
            name+'.o',sdk/'lib/crtlib.o','-L'+str(sdk/'lib'),'-lc','-lkernel','-o',name+'.elf')
        run(sdk/'bin/linux/create-fself','-in='+name+'.elf','-out='+name+'.oelf','--lib',ext/(name+'.prx'),'--paid','0x3800000000000011')
        (refs/(name+'.prx.ref')).write_bytes((ext/(name+'.prx')).read_bytes())
    font_path=subprocess.check_output(['fc-match','-f','%{file}','Noto Sans'],text=True)
    for name,lines in {
        'menu':['Välj med handkontrollen','Fyrkant     Prova extern modul A','Triangel    Prova extern modul B','Cirkel        Prova saknad modul','Kryss        Spela med inbyggd Roblox-klient','Options    Spela med vald Roblox-klient'],
        'result':['Modulen har ritat bokstaven nedan.','Tryck cirkel för menyn.'],
        'error':['Modulen kunde inte starta.','Tryck cirkel för menyn och kryss för reservstart.','Felkoden finns i /data/robdux-weekend.log.']
    }.items():
        im=Image.new('L',(640,360),16)
        draw=ImageDraw.Draw(im)
        font=lambda n: ImageFont.truetype(font_path,n)
        draw.text((24,20),'Robdux   /   Helgtest 0.25',font=font(26),fill=250)
        for i,line in enumerate(lines):
            draw.text((24,75+36*i),line,font=font(18),fill=215)
        (refs/(name+'.gray')).write_bytes(im.tobytes())
