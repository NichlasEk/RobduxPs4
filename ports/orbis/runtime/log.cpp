#include "log.h"
#include "format.h"
#include "error_strings.h"
#include <cstring>
#include <mutex>
#include <string>
#include <new>
extern "C" int* cordial_guest_errno();
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <unistd.h>

namespace {
std::atomic_flag output_lock = ATOMIC_FLAG_INIT;
int output = STDERR_FILENO;
struct Guard {
    Guard() { while (output_lock.test_and_set(std::memory_order_acquire)) {} }
    ~Guard() { output_lock.clear(std::memory_order_release); }
};
int emit(int buffer, int priority, const char* tag, const char* message) {
    // One local stream preserves the Android buffer id and priority. Bound
    // emitted records; format validation may allocate before reaching this sink.
    char record[4608];
    int n = std::snprintf(record, sizeof(record), "[%d:%d] %.128s: %.4095s\n",
                          buffer, priority, tag ? tag : "(no tag)", message ? message : "(null)");
    if (n < 0 || static_cast<size_t>(n) >= sizeof(record)) return -1;
    Guard guard;
    size_t done = 0;
    while (done < static_cast<size_t>(n)) {
        ssize_t count = write(output, record + done, n - done);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return -1;
        done += count;
    }
    return 1;
}
int log_write(int priority, const char* tag, const char* message) {
    return emit(0, priority, tag, message);
}
int log_buf_write(int buffer, int priority, const char* tag, const char* message) {
    return emit(buffer, priority, tag, message);
}
int log_vprint(int priority, const char* tag, const char* format, va_list args) {
    char message[4096];
    if (!format || cordial::format_vsnprintf(message, sizeof(message), format, args) < 0) return -1;
    return log_write(priority, tag, message);
}
int log_print(int priority, const char* tag, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = log_vprint(priority, tag, format, args);
    va_end(args);
    return result;
}
std::mutex syslog_mutex;
const char* syslog_tag=nullptr; // POSIX/Bionic borrowed ident: caller retains it.
char default_tag[129]="cordial";
int priority_mask=0xff;
std::atomic<uint64_t> dropped_messages{0};
struct SavedErrors {
    int native=errno,guest=*cordial_guest_errno();
    ~SavedErrors(){errno=native;*cordial_guest_errno()=guest;}
};
void guest_openlog(const char* tag,int,int){SavedErrors saved;std::lock_guard<std::mutex> lock(syslog_mutex);syslog_tag=tag;}
void guest_closelog(){guest_openlog(nullptr,0,0);}
int guest_setlogmask(int mask){
    SavedErrors saved;std::lock_guard<std::mutex> lock(syslog_mutex);
    int old=priority_mask;if(mask)priority_mask=mask;return old;
}
void guest_vsyslog(int priority,const char* format,va_list args){
    SavedErrors saved;priority&=7;char tag[129];
    {
        std::lock_guard<std::mutex> lock(syslog_mutex);
        if(!(priority_mask&(1<<priority)))return;
        std::snprintf(tag,sizeof(tag),"%.128s",syslog_tag?syslog_tag:default_tag);
    }
    try{
        if(!format){++dropped_messages;return;}
        std::string expanded;
        for(const char* p=format;*p;){
            if(p[0]=='%'&&p[1]=='%'){expanded+="%%";p+=2;}
            else if(p[0]=='%'&&p[1]=='m'){
                // Use Android errno text, not the SDK's different error numbers.
                for(const char* e=cordial::android_error_text(saved.guest);*e;++e){if(*e=='%')expanded+='%';expanded+=*e;}
                p+=2;
            }else expanded+=*p++;
        }
        char message[1024];
        if(cordial::format_vsnprintf(message,sizeof(message),expanded.c_str(),args)<0){++dropped_messages;return;}
        int android_priority=priority<=3?6:priority==4?5:priority<=6?4:3;
        if(emit(0,android_priority,tag,message)<0)++dropped_messages;
    }catch(const std::bad_alloc&){++dropped_messages;}
}
void guest_syslog(int priority,const char* format,...){
    va_list args;va_start(args,format);guest_vsyslog(priority,format,args);va_end(args);
}
[[noreturn]] void log_assert(const char* condition, const char* tag, const char* format, ...) {
    char message[4096];
    if (format) {
        va_list args;
        va_start(args, format);
        int result = cordial::format_vsnprintf(message, sizeof(message), format, args);
        va_end(args);
        if (result < 0) std::snprintf(message, sizeof(message), "assertion message formatting failed");
    } else {
        std::snprintf(message, sizeof(message), "assertion failed: %s", condition ? condition : "(unknown)");
    }
    log_write(7, tag, message);
    std::abort();
}
}
namespace cordial {
void android_log_descriptor(int fd) { Guard guard; output = fd; }
void syslog_default_tag(const char* value){
    SavedErrors saved;std::lock_guard<std::mutex> lock(syslog_mutex);
    if(!value||!*value)value="cordial";
    if(const char* slash=std::strrchr(value,'/'))value=slash+1;
    std::snprintf(default_tag,sizeof(default_tag),"%.128s",value);
}
uint64_t syslog_dropped_messages(){return dropped_messages.load();}
Symbols syslog_symbols(){return {
    {"openlog",reinterpret_cast<void*>(&guest_openlog)},
    {"closelog",reinterpret_cast<void*>(&guest_closelog)},
    {"syslog",reinterpret_cast<void*>(&guest_syslog)},
    {"vsyslog",reinterpret_cast<void*>(&guest_vsyslog)},
    {"setlogmask",reinterpret_cast<void*>(&guest_setlogmask)}
};}
Symbols log_symbols() {
    return {
        {"__android_log_write", reinterpret_cast<void*>(&log_write)},
        {"__android_log_buf_write", reinterpret_cast<void*>(&log_buf_write)},
        {"__android_log_print", reinterpret_cast<void*>(&log_print)},
        {"__android_log_vprint", reinterpret_cast<void*>(&log_vprint)},
        {"__android_log_assert", reinterpret_cast<void*>(&log_assert)},
    };
}
}
