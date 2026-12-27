#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <memory>
#include <thread>
#include "../../graphics/gl_bridge.h"
#include "../../graphics/ps4gl/ps4gl-loading-view.h"
#include "../../runtime/client_bundle.h"
#include <unistd.h>
#include "cache_clear.h"
#include "music.h"
#include "release_notice.h"

namespace {
constexpr size_t allocation=8*1024*1024;
constexpr int width=1280,height=720;
robdux_menu::ReleaseNotice update;
struct Screen {
    int video=-1,pad=-1,index=0;
    bool registered=false;
    off_t offset=-1;
    void *memory=nullptr;
    ~Screen(){
        if(pad>=0)scePadClose(pad);
        if(registered)sceVideoOutUnregisterBuffers(video,0);
        if(video>=0)sceVideoOutClose(video);
        if(memory)sceKernelMunmap(memory,allocation);
        if(offset>=0)sceKernelReleaseDirectMemory(offset,allocation);
    }
    bool open(){
        int user=-1;
        sceUserServiceInitialize(nullptr);scePadInit();
        if(sceUserServiceGetInitialUser(&user)<0 || (pad=scePadOpen(user,0,0,nullptr))<0)return false;
        video=sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN,0,0,nullptr);
        if(video<0 || sceKernelAllocateDirectMemory(0,sceKernelGetDirectMemorySize(),allocation,0x200000,3,&offset)<0)return false;
        if(sceKernelMapDirectMemory(&memory,allocation,0x33,0,offset,0x200000)<0)return false;
        void *buffers[]={memory,static_cast<char*>(memory)+allocation/2};
        OrbisVideoOutBufferAttribute attr{};
        sceVideoOutSetBufferAttribute(&attr,0x80000000,1,0,width,height,width);
        registered=sceVideoOutRegisterBuffers(video,0,buffers,2,&attr)==0;
        return registered;
    }
    uint32_t *pixels(){return reinterpret_cast<uint32_t*>(static_cast<char*>(memory)+index*(allocation/2));}
    bool paint(const char *path){
        FILE *f=fopen(path,"rb"); if(!f)return false;
        unsigned char row[width/2];
        uint32_t expanded[width];
        for(int y=0;y<height;y+=2){
            if(fread(row,1,sizeof(row),f)!=sizeof(row)){fclose(f);return false;}
            uint32_t *line=pixels()+y*width;
            for(int x=0;x<width;x++)expanded[x]=0xff000000|row[x/2]*0x010101u;
            memcpy(line,expanded,sizeof(expanded));
            memcpy(line+width,expanded,sizeof(expanded));
        }
        fclose(f);return true;
    }
    bool present(){
        if(sceVideoOutSubmitFlip(video,index,1,index)<0)return false;
        for(int i=0;i<200;i++){
            OrbisVideoOutFlipStatus s{};
            if(sceVideoOutGetFlipStatus(video,&s)==0 && s.num && s.currentBuffer==index && !s.numFlipPending){index^=1;return true;}
            usleep(10000);
        }
        return false;
    }
    unsigned choice(unsigned mask,const char* menu=nullptr){
        bool released=false;
        for(;;){
            // FTP uploads use a temporary name and rename after completion.
            // Consume once, and accept only a single button valid on this screen.
            if(FILE *command=fopen("/data/robdux-weekend/menu-command","r")){
                unsigned button=0;char extra=0;
                const int fields=fscanf(command,"%x %c",&button,&extra);
                fclose(command);
                if(unlink("/data/robdux-weekend/menu-command")==0 && fields==1 &&
                   button && !(button&(button-1)) && (button&mask)==button)
                    return button;
            }
            OrbisPadData data{};
            if(scePadReadState(pad,&data)>=0 && data.connected){
                if(!data.buttons)released=true;
                if(released && (data.buttons&mask))return data.buttons&mask;
            }
            if(menu && update.ready()){
                if(paint(menu) && update.draw(pixels(),width))present();
                menu=nullptr;
            }
            usleep(16000);
        }
    }
};
void boot_rect(void* target,int x,int y,int w,int h,unsigned color){
    auto* pixels=static_cast<uint32_t*>(target);
    for(int row=y;row<y+h;++row)
        for(int col=x;col<x+w;++col) pixels[row*width+col]=0xff000000u|color;
}
struct BootScreen {
    std::unique_ptr<Screen> screen;
    std::atomic<const char*> phase{"STARTING CLIENT"};
    std::atomic<bool> stop{false};
    std::thread worker;
    ~BootScreen(){finish();}
    void finish(){
        stop.store(true);
        if(worker.joinable())worker.join();
        screen.reset();
    }
    void start(std::unique_ptr<Screen> selected){
        screen=std::move(selected);
        try {
            worker=std::thread([this]{
                while(!stop.load()){
                    ps4glLoadingView(boot_rect,screen->pixels(),width,height,phase.load(),0,sceKernelGetProcessTime());
                    update.draw(screen->pixels(),width,true);
                    if(!screen->present())break;
                    for(int i=0;i<8&&!stop.load();++i)usleep(15000);
                }
            });
        }catch(...){ screen.reset(); }
    }
};
BootScreen boot_screen;

bool matches_reference(const char *path,const char *reference){
    FILE *a=fopen(path,"rb"),*b=fopen(reference,"rb");
    bool match=a&&b;
    unsigned char x[2048],y[2048];
    while(match){
        size_t n=fread(x,1,sizeof(x),a),m=fread(y,1,sizeof(y),b);
        match=n==m && !memcmp(x,y,n) && !ferror(a) && !ferror(b);
        if(n<sizeof(x))break;
    }
    if(a)fclose(a);
    if(b)fclose(b);
    return match;
}
}
void robdux_boot_phase(const char* phase){boot_screen.phase.store(phase);}
void robdux_boot_finish(){boot_screen.finish();}
// 1 is Cross, 0 is Options and -1 is a menu failure.
int robdux_weekend_menu(FILE *log,bool show_loading,std::string& client_root,CordialFrameMode& mode){
    auto owner=std::make_unique<Screen>();
    Screen& screen=*owner;
    if(!screen.open()){fprintf(log,"MENU display/pad initialization failed\n");return -1;}
    update.start();
    robdux_menu::Music music;
    bool music_enabled=true;
    music.start(log);
    for(;;){
        const auto start=sceKernelGetProcessTime();
        const char* menu=mode==CORDIAL_FRAMES_FAST_PLUS
            ? (music_enabled?"/app0/weekend/menu-plus.gray":"/app0/weekend/menu-plus-muted.gray")
            : mode==CORDIAL_FRAMES_FAST
            ? (music_enabled?"/app0/weekend/menu-fast.gray":"/app0/weekend/menu-fast-muted.gray")
            : (music_enabled?"/app0/weekend/menu.gray":"/app0/weekend/menu-muted.gray");
        if(!screen.paint(menu))return -1;
        bool shown=update.draw(screen.pixels(),width);
        const auto paint_us=sceKernelGetProcessTime()-start;
        if(!screen.present())return -1;
        fprintf(log,"MENU paint_us=%llu\n",(unsigned long long)paint_us);
        fprintf(log,"MENU ready layout=frames-v1 mode=%d\n",int(mode));fflush(log);
        unsigned button=screen.choice(0xfc08|ORBIS_PAD_BUTTON_LEFT|ORBIS_PAD_BUTTON_RIGHT,shown?nullptr:menu);
        if(button&(ORBIS_PAD_BUTTON_LEFT|ORBIS_PAD_BUTTON_RIGHT)){
            int step=(button&ORBIS_PAD_BUTTON_RIGHT)?1:2;
            mode=static_cast<CordialFrameMode>((int(mode)+step)%3);
            continue;
        }
        if(button&ORBIS_PAD_BUTTON_R1){
            music_enabled=!music_enabled;
            if(music_enabled)music.start(log);else music.stop();
            continue;
        }
        if(button&ORBIS_PAD_BUTTON_L1){
            if(!screen.paint("/app0/weekend/cache-confirm.gray")||!screen.present())return -1;
            if(screen.choice(ORBIS_PAD_BUTTON_CROSS|ORBIS_PAD_BUTTON_CIRCLE)&ORBIS_PAD_BUTTON_CROSS){
                if(!screen.paint("/app0/weekend/cache-busy.gray")||!screen.present())return -1;
                bool cleared=robdux_menu::clear_game_cache(log);
                if(!screen.paint(cleared?"/app0/weekend/cache-done.gray":"/app0/weekend/cache-error.gray")||!screen.present())return -1;
                screen.choice(ORBIS_PAD_BUTTON_CIRCLE);
            }
            continue;
        }
        if(button&(ORBIS_PAD_BUTTON_CROSS|ORBIS_PAD_BUTTON_OPTIONS)){
            try{
                client_root=cordial::launch_client_root(button&ORBIS_PAD_BUTTON_CROSS);
            }catch(const std::runtime_error& error){
                fprintf(log,"MENU client unavailable: %s\n",error.what());
                if(!screen.paint("/app0/weekend/client-error.gray")||!screen.present())return -1;
                screen.choice(ORBIS_PAD_BUTTON_CIRCLE);
                continue;
            }
            music.stop();
            if(show_loading)boot_screen.start(std::move(owner));
            return (button&ORBIS_PAD_BUTTON_CROSS)?1:0;
        }
        char letter=button&ORBIS_PAD_BUTTON_SQUARE?'A':button&ORBIS_PAD_BUTTON_TRIANGLE?'B':'X';
        char path[96],reference[80];
        snprintf(path,sizeof(path),"/data/robdux-weekend/Robdux%c.prx",letter);
        snprintf(reference,sizeof(reference),"/app0/weekend/Robdux%c.prx.ref",letter);
        int rc=-1,handle=-1,drawn=-1;void *symbol=nullptr;
        if(matches_reference(path,reference)){
            handle=(int)sceKernelLoadStartModule(path,0,nullptr,0,nullptr,nullptr);
            rc=handle<0?handle:sceKernelDlsym(handle,"robdux_draw_v1",&symbol);
            if(rc==0 && symbol && screen.paint("/app0/weekend/result.gray"))
                drawn=reinterpret_cast<int(*)(uint32_t*,unsigned,unsigned)>(symbol)(screen.pixels(),width,height);
        }
        fprintf(log,"MODULE path=%s handle=%d rc=0x%x drawn=%d\n",path,handle,(unsigned)rc,drawn);
        if(drawn!=letter && !screen.paint("/app0/weekend/error.gray"))return -1;
        if(!screen.present())return -1;
        screen.choice(ORBIS_PAD_BUTTON_CIRCLE);
        if(handle>=0)sceKernelStopUnloadModule(handle,0,nullptr,0,nullptr,nullptr);
    }
}
