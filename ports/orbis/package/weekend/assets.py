"""Build two OpenOrbis test libraries and the launcher's text screens."""
from pathlib import Path
from io import BytesIO
import shutil
import subprocess
from PIL import Image, ImageDraw, ImageFont

def release_notice(path, font):
    # Only the version number changes on the console. Both the text and the
    # QR destination belong to this package, independent of the API response.
    address = 'github.com/NichlasEk/RobduxPs4/releases'
    panel = Image.new('RGBA', (398, 80), '#102538')
    draw = ImageDraw.Draw(panel)
    draw.rectangle((0, 0, 3, 79), fill='#64e3ff')
    draw.text((16, 11), 'New Robdux version', font=font(20), fill='#f1f8ff')
    draw.text((16, 43), address, font=font(14), fill='#b9daef')
    if shutil.which('qrencode'):
        png = subprocess.check_output(['qrencode', '-o', '-', '-s', '2', '-m', '4', 'https://'+address])
        qr = Image.open(BytesIO(png))
        if qr.size != (74, 74):
            raise ValueError('Unexpected release QR dimensions')
        panel.paste(qr, (321, 3))
    else:
        draw.rectangle((317, 0, 397, 79), fill='#101010')
    with path.open('wb') as out:
        out.write(panel.tobytes('raw', 'BGRA'))
        for ch in '0123456789.':
            glyph = Image.new('RGBA', (14, 28), '#102538')
            ImageDraw.Draw(glyph).text((7, 22), ch, anchor='ms', font=font(22), fill='#64e3ff')
            out.write(glyph.tobytes('raw', 'BGRA'))

def build(output,stage,sdk,runtime_version=None):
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
    font=lambda n: ImageFont.truetype(font_path,n)
    if runtime_version:
        release_notice(refs/'update.bgra', font)
    menu=['Cross     Play Roblox', 'Options   Play configured client',
          'L1        Clear game cache', 'R1        Music ON',
          'Square / Triangle   Test module A / B', 'Circle    Test missing module']
    profiles = [
        ('menu', 'Standard', 'Original frame timing.', 'Default on each launch.'),
        ('menu-fast', 'Fast', 'Start the next frame sooner.', 'No extra frame in the queue.'),
        ('menu-plus', 'Fast+', 'Queue one extra frame.', 'Controls may feel slower.'),
    ]
    screens={
        'result':['The external module drew the letter below.','Circle    Back to menu'],
        'error':['The external module could not start.','Circle    Back to menu','Details are in robdux-weekend.log.'],
        'client-error':['Roblox client missing or incomplete.',
                        'Open the Robdux installer on your computer.',
                        'Select your x86-64 APK and run step 1 again.',
                        'Wait for verification before choosing Play.',
                        'Details in /data/robdux-weekend.log',
                        'Circle    Back to menu'],
        'cache-confirm':['Clear downloaded game content and cache volumes?',
                         'Content will download again on the next launch.',
                         'Your sign-in and shader cache are kept.',
                         'Cross     Clear game cache','Circle    Cancel'],
        'cache-busy':['Clearing game cache...','Please wait.'],
        'cache-done':['Game cache cleared.','The next launch will rebuild it.','Circle    Back to menu'],
        'cache-error':['Cache clearing was incomplete.','Some files may already have been removed.',
                       'See MENU cache_clear in cordial-client-probe.log.', 'Circle    Back to menu']
    }
    modes = {}
    for selected, (base, *_) in enumerate(profiles):
        screens[base] = menu
        screens[base+'-muted'] = [line.replace('Music ON','Music OFF') for line in menu]
        modes[base] = modes[base+'-muted'] = selected
    for name,lines in screens.items():
        im=Image.new('L',(640,360),16)
        draw=ImageDraw.Draw(im)
        draw.text((24,16),'ROBDUX',font=font(32),fill=250)
        if runtime_version:
            draw.text((164,51),runtime_version,font=font(17),fill=192,anchor='ls')
        draw.text((24,58),'by Apothic TECH and AI',font=font(15),fill=180)
        for i,line in enumerate(lines):
            draw.text((24,102+32*i),line,font=font(17),fill=225)
        if name in modes:
            selected = modes[name]
            draw.rounded_rectangle((350,105,616,283), radius=9, fill=28, outline=65)
            draw.text((363,116),'IN-GAME PERFORMANCE',font=font(14),fill=210)
            for idx, (_, label, _, _) in enumerate(profiles):
                left, right = [(362,461),(465,530),(534,604)][idx]
                active = idx == selected
                draw.rounded_rectangle((left,146,right,179), radius=5, fill=232 if active else 51)
                draw.text(((left+right)//2,162),label,anchor='mm',font=font(15),fill=18 if active else 207)
            for i, line in enumerate(profiles[selected][2:]):
                draw.text((363,191+21*i),line,font=font(15),fill=227)
            draw.text((363,249),'D-pad left / right to change',font=font(15),fill=183)
            draw.line((24,295,616,295),fill=80)
            draw.text((24,301),'Roblox Home    Scroll with the right stick or L1 / R1',font=font(16),fill=220)
            draw.text((24,325),'In game    R3 toggles cursor    Options switches controls',font=font(16),fill=220)
        (refs/(name+'.gray')).write_bytes(im.tobytes())
    from .chiptune import render
    render(refs/'menu.pcm')
