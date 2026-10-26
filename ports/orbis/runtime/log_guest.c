#include <android/log.h>
#include <stdarg.h>
#include <stdint.h>
#include <errno.h>
#include <syslog.h>
static int vprint(const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = __android_log_vprint(ANDROID_LOG_WARN, "guest-v", format, args);
    va_end(args);
    return result;
}
int cordial_log_test(void) {
    if (__android_log_write(ANDROID_LOG_INFO, "guest", "literal %s") <= 0) return 1;
    if (__android_log_buf_write(3, ANDROID_LOG_ERROR, "guest-buffer", "buffered") <= 0) return 2;
    if (__android_log_print(ANDROID_LOG_DEBUG, "guest-format", "%s %d %.2f %llx", "value", -17, 1.25, 0x123456789abcdef0ULL) <= 0) return 3;
    if (vprint("%u %.1f %s", 42u, 3.5, "va-list") <= 0) return 4;
    errno=0;
    if(__android_log_print(ANDROID_LOG_INFO,"unsupported","%Lf",1.25L)!=-1||errno!=ENOTSUP)return 5;
    return 0;
}
int cordial_log_worker(int id) {
    for (int i = 0; i < 32; ++i){
        if (__android_log_print(ANDROID_LOG_INFO, "worker", "%d:%d", id, i) <= 0) return 1;
        errno=77;syslog(LOG_INFO,"worker=%d:%d",id,i);if(errno!=77)return 2;
    }
    return 0;
}
void cordial_log_assert_test(int formatted) {
    if (formatted) __android_log_assert("false", "guest-assert", "fatal %d %.1f", 73, 2.5);
    else __android_log_assert("expected-condition", "guest-assert", 0);
}

#include <syslog.h>
#include <string.h>
static void syslog_vcall(int priority,const char* format,...){va_list args;va_start(args,format);vsyslog(priority,format,args);va_end(args);}
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_syslog_test(void){
    char tag[16]="initial";errno=77;openlog(tag,LOG_PID|LOG_NDELAY|LOG_PERROR,LOG_LOCAL0);
    CHECK(errno==77);strcpy(tag,"changed");
    CHECK(setlogmask(0)==0xff&&errno==77);
    syslog(LOG_CRIT,"value %d %.2f %llx",-17,1.25,0x123456789abcdef0ULL);CHECK(errno==77);
    errno=EACCES;syslog(LOG_WARNING,"%m literal=%%m number=%d",42);CHECK(errno==EACCES);
    errno=77;syslog_vcall(LOG_NOTICE,"%s %.1f %u","va-list",3.5,42u);CHECK(errno==77);
    for(int priority=0;priority<8;++priority)syslog(LOG_LOCAL7|priority,"priority=%d",priority);
    CHECK(setlogmask(LOG_MASK(LOG_ERR))==0xff);syslog(LOG_INFO,"filtered");
    syslog(LOG_INFO,"filtered %n",(int*)0);syslog(LOG_ERR,"enabled");
    CHECK(setlogmask(0)==LOG_MASK(LOG_ERR));CHECK(setlogmask(0xff)==LOG_MASK(LOG_ERR));
    closelog();CHECK(errno==77);syslog(LOG_INFO,"after close");
    char longtext[2048];memset(longtext,'z',sizeof(longtext));longtext[2047]=0;
    syslog(LOG_INFO,"%s",longtext);CHECK(errno==77);
    syslog(LOG_INFO,"%Lf",1.25L);CHECK(errno==77);return 0;
}
