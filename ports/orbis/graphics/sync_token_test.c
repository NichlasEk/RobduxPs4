/* GL return values and token identity with deterministic owner responses. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "ps4gl/ps4gl.h"
static PS4GLContext context,*current=&context;
static unsigned finished,waited,inserted;
static uint64_t serial=1,expected,seen_timeout;
static int response,insert_ok=1;
static int fixed_outside(void){return current!=NULL;}
static void error(GLenum code){if(!current->error)current->error=code;}
static int finish_current_commands(void){++finished;return 1;}
static int insert(PS4GLContext* c,uint64_t* s){(void)c;++inserted;*s=serial;return insert_ok;}
static int wait_for(PS4GLContext* c,uint64_t s,uint64_t timeout){(void)c;assert(s==expected);++waited;seen_timeout=timeout;return response;}
#include "ps4gl/ps4gl-sync.inc"
int main(void){
 context.insert_sync=insert;context.wait_sync=wait_for;
 GLsync complete=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);assert(complete&&finished==1&&!inserted);
 assert(glClientWaitSync(complete,0,0)==GL_ALREADY_SIGNALED&&!waited);
 context.diagnostic_async_sync=1;GLsync first=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);assert(first&&finished==1&&inserted==1);
 expected=1;response=1;assert(glClientWaitSync(first,0,0)==GL_TIMEOUT_EXPIRED&&seen_timeout==0);
 GLint value=-1;GLsizei count=-1;glGetSynciv(first,GL_SYNC_STATUS,1,&count,&value);assert(count==1&&value==GL_UNSIGNALED);
 context.diagnostic_async_sync=0;response=2;assert(glClientWaitSync(first,GL_SYNC_FLUSH_COMMANDS_BIT,123)==GL_CONDITION_SATISFIED&&seen_timeout==123);
 response=0;assert(glClientWaitSync(first,0,0)==GL_ALREADY_SIGNALED);
 context.diagnostic_async_sync=1;serial=2;GLsync second=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);assert(second&&second!=first);
 expected=1;assert(glClientWaitSync(first,0,0)==GL_ALREADY_SIGNALED);
 expected=2;response=1;assert(glClientWaitSync(second,0,0)==GL_TIMEOUT_EXPIRED);
 response=-1;assert(glClientWaitSync(second,0,0)==GL_WAIT_FAILED&&context.error==GL_INVALID_OPERATION);context.error=0;
 value=17;count=23;glGetSynciv(second,GL_SYNC_STATUS,1,&count,&value);assert(value==17&&count==23&&context.error==GL_INVALID_OPERATION);context.error=0;
 response=2;glWaitSync(second,0,GL_TIMEOUT_IGNORED);assert(!context.error&&seen_timeout==UINT64_MAX);
 unsigned before=waited;glDeleteSync(second);assert(waited==before&&!glIsSync(second));
 assert(glClientWaitSync(second,0,0)==GL_WAIT_FAILED&&context.error==GL_INVALID_VALUE);context.error=0;
 insert_ok=0;assert(!glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0)&&context.error==GL_INVALID_OPERATION);context.error=0;
 glDeleteSync(first);glDeleteSync(complete);
 puts("PASS GL sync tokens: timeout/status/result mapping, old serial, mode-off, errors, delete and failed insert");
 return 0;
}
