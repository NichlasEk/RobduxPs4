#define _GNU_SOURCE
#include "menu_profile.h"
#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(void){
    assert(!cordial_menu_profile_asset_id("fixture.bin"));
    FILE* out=tmpfile();assert(out);cordial_menu_profile_start(out);
    uint64_t key=cordial_menu_profile_asset_id("fixture.bin");assert(key&&key==cordial_menu_profile_asset_id("fixture.bin")&&key!=cordial_menu_profile_asset_id("different.bin"));
    unsigned slot=cordial_menu_profile_asset_begin(key,0);assert(slot);
    assert(!cordial_menu_profile_asset_begin(key,0)); // nested capture cannot overwrite it
    cordial_menu_profile_asset_size(slot,123456,1234);
    cordial_menu_profile_report(0,0); // observe an in-progress lock wait
    for(unsigned phase=2;phase<=5;++phase){usleep(3000);cordial_menu_profile_asset_phase(slot,phase);}
    usleep(3000);errno=ERANGE;cordial_menu_profile_asset_end(slot,0);assert(errno==ERANGE);
    slot=cordial_menu_profile_asset_begin(key,0);cordial_menu_profile_asset_size(slot,123456,1234);cordial_menu_profile_asset_end(slot,4);
    slot=cordial_menu_profile_asset_begin(key,1);cordial_menu_profile_asset_size(slot,123456,1234);cordial_menu_profile_asset_phase(slot,6);usleep(12000);cordial_menu_profile_asset_end(slot,0);
    for(unsigned i=1;i<=513;++i){slot=cordial_menu_profile_asset_begin(i,0);cordial_menu_profile_asset_end(slot,0);}
    usleep(1010000);cordial_menu_profile_report(1,0);
    rewind(out);char line[2048];unsigned active=0,event=0,total=0,drops=0;
    while(fgets(line,sizeof(line),out)){
        assert(!strstr(line,"fixture.bin")&&!strstr(line,"different.bin"));
        if(strstr(line,"MENU_ASSET_ACTIVE ")){assert(strstr(line,"phase=1 ")&&strstr(line,"bytes=123456 "));++active;}
        if(strstr(line,"MENU_ASSET ")&&strstr(line,"kind=0 ")){
            const char* phases[]={"lock_us=","lookup_us=","allocate_us=","extract_us=","crc_us="};
            for(unsigned i=0;i<5;++i){char* p=strstr(line,phases[i]);assert(p&&strtoull(p+strlen(phases[i]),NULL,10)>=2000);}++event;
        }
        if(strstr(line,"MENU_ASSET_TOTAL ")&&strstr(line,"opens=2 descriptors=1 failures=1 bytes=123456"))++total;
        if(strstr(line,"MENU_ASSET_STATUS ")){char* p=strstr(line,"resource_drops=");if(p&&strtoull(p+15,NULL,10)>0){assert(strstr(line,"nested_drops=1"));++drops;}}
    }
    assert(active==1&&event==1&&total==1&&drops==1);fclose(out);
    puts("PASS asset phase timing, active wait, repeated resource, descriptor, CRC failure, bounded table, no names, errno");
}
