#include <time.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#define CHECK(x) do {if(!(x))return __LINE__;}while(0)
_Static_assert(sizeof(time_t)==8&&sizeof(struct tm)==56,"NDK calendar ABI");
_Static_assert(offsetof(struct tm,tm_gmtoff)==40&&offsetof(struct tm,tm_zone)==48,"NDK extensions");
int cordial_calendar_test(int eastern) {
    errno=77;tzset();CHECK(errno==77);
    CHECK(timezone==(eastern?18000:0)&&!!daylight==!!eastern);
    CHECK(tzname[0]&&tzname[1]&&!strcmp(tzname[0],eastern?"EST":"UTC"));
    if(eastern)CHECK(!strcmp(tzname[1],"EDT"));
    struct {uint64_t before;struct tm value;uint64_t after;} c={0x1122334455667788ULL,{0},0x8877665544332211ULL};
    time_t epoch=0;
    CHECK(gmtime_r(&epoch,&c.value)==&c.value);
    CHECK(c.value.tm_year==70&&c.value.tm_mon==0&&c.value.tm_mday==1&&c.value.tm_hour==0);
    CHECK(c.value.tm_wday==4&&c.value.tm_yday==0&&c.value.tm_isdst==0&&c.value.tm_gmtoff==0);
    CHECK(c.value.tm_zone&&!strcmp(c.value.tm_zone,"UTC"));
    CHECK(c.before==0x1122334455667788ULL&&c.after==0x8877665544332211ULL);
    time_t leap=951827696; /* 2000-02-29 12:34:56 UTC */
    CHECK(gmtime_r(&leap,&c.value)==&c.value);
    CHECK(c.value.tm_year==100&&c.value.tm_mon==1&&c.value.tm_mday==29&&c.value.tm_yday==59);
    CHECK(c.value.tm_hour==12&&c.value.tm_min==34&&c.value.tm_sec==56);
    struct {char before;char text[64];char after;} formatted={'A',{0},'Z'};
    CHECK(strftime(formatted.text,sizeof(formatted.text),"%Y-%m-%d %H:%M:%S %j %w",&c.value)==25);
    CHECK(!strcmp(formatted.text,"2000-02-29 12:34:56 060 2")&&formatted.before=='A'&&formatted.after=='Z');
    char small[3]={'x','y','z'};CHECK(strftime(small,2,"%Y",&c.value)==0&&small[2]=='z');
    CHECK(strftime(small,0,"%Y",&c.value)==0);
    time_t future=2208988800LL;CHECK(gmtime_r(&future,&c.value)&&c.value.tm_year==140&&c.value.tm_mday==1);
    time_t before=-1;CHECK(gmtime_r(&before,&c.value)&&c.value.tm_year==69&&c.value.tm_sec==59);
    if(!eastern){CHECK(mktime(&c.value)==-1&&errno==77);}
    struct tm* g=gmtime(&epoch);CHECK(g&&g->tm_year==70);
    struct tm* l=localtime(&epoch);CHECK(l&&l!=g&&g->tm_hour==0&&g->tm_mday==1);
    CHECK(l->tm_hour==(eastern?19:0)&&l->tm_mday==(eastern?31:1));
    time_t winter=1705320000,summer=1721044800; /* 2024 Jan/Jul 15 12:00 UTC */
    CHECK(localtime_r(&winter,&c.value));
    CHECK(c.value.tm_hour==(eastern?7:12)&&c.value.tm_isdst==0&&c.value.tm_gmtoff==(eastern?-18000:0));
    CHECK(mktime(&c.value)==winter);
    CHECK(localtime_r(&summer,&c.value));
    CHECK(c.value.tm_hour==(eastern?8:12)&&!!c.value.tm_isdst==!!eastern&&c.value.tm_gmtoff==(eastern?-14400:0));
    CHECK(mktime(&c.value)==summer);
    CHECK(strftime(formatted.text,64,"%z %Z",&c.value)>0);
    CHECK(!strcmp(formatted.text,eastern?"-0400 EDT":"+0000 UTC"));
    if(eastern) {
        time_t transition=1710053999;
        CHECK(localtime_r(&transition,&c.value)&&c.value.tm_hour==1&&c.value.tm_min==59&&c.value.tm_sec==59&&c.value.tm_isdst==0);
        ++transition;
        CHECK(localtime_r(&transition,&c.value)&&c.value.tm_hour==3&&c.value.tm_min==0&&c.value.tm_isdst==1);
    } else {
        struct tm normalized={.tm_year=100,.tm_mon=1,.tm_mday=30,.tm_isdst=-1};
        CHECK(mktime(&normalized)==951868800&&normalized.tm_mon==2&&normalized.tm_mday==1);
    }
    CHECK(difftime(summer,winter)==15724800.0&&difftime(winter,summer)==-15724800.0);
    time_t now=0;CHECK(time(&now)==now&&now>1700000000LL);
    CHECK(errno==77);
    time_t huge=INT64_MAX;errno=0;CHECK(gmtime_r(&huge,&c.value)==0&&errno==EOVERFLOW);
    CHECK(c.before==0x1122334455667788ULL&&c.after==0x8877665544332211ULL);
    errno=77;return 0;
}
