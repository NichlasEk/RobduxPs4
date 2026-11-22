/* One compiler owner and one persistent worker. The owner waits for the real
 * result while pumping its own UI; the worker never accesses GL/Vulkan state.
 * Job storage remains alive until the release/acquire completion handshake. */
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
typedef OrbisPthread WorkerThread;
typedef OrbisPthreadMutex WorkerMutex;
typedef OrbisPthreadCond WorkerCond;
#define worker_lock scePthreadMutexLock
#define worker_unlock scePthreadMutexUnlock
#define worker_wait scePthreadCondWait
#define worker_signal scePthreadCondSignal
#define worker_mutex_destroy scePthreadMutexDestroy
#define worker_cond_destroy scePthreadCondDestroy
#define worker_join scePthreadJoin
#else
#include <pthread.h>
#include <time.h>
typedef pthread_t WorkerThread;
typedef pthread_mutex_t WorkerMutex;
typedef pthread_cond_t WorkerCond;
#define worker_lock pthread_mutex_lock
#define worker_unlock pthread_mutex_unlock
#define worker_wait pthread_cond_wait
#define worker_signal pthread_cond_signal
#define worker_mutex_destroy pthread_mutex_destroy
#define worker_cond_destroy pthread_cond_destroy
#define worker_join pthread_join
#endif
typedef int (*CompilerFunction)(int,const char*,uint32_t**,size_t*,char*,size_t);
typedef struct CompilerJob {
    void (*run)(void*);
    void* argument;
    int done;
} CompilerJob;
typedef struct CompileRequest {
    CompilerFunction compile;
    int fragment,result;
    const char* source;
    uint32_t **words;
    size_t *bytes;
    char *log;
    size_t capacity;
} CompileRequest;
static struct {
    WorkerThread thread;
    WorkerMutex mutex;
    WorkerCond condition;
    CompilerJob *job;
    int active, stop;
    void (*progress)(void);
} compiler_worker;
static int compile_vulkan_sync(int,const char*,uint32_t**,size_t*,char*,size_t);
static void *compiler_thread(void *unused) {
    (void)unused;
    worker_lock(&compiler_worker.mutex);
    for (;;) {
        while (!compiler_worker.job && !compiler_worker.stop)
            worker_wait(&compiler_worker.condition,&compiler_worker.mutex);
        if (compiler_worker.stop) break;
        CompilerJob *job=compiler_worker.job;
        worker_unlock(&compiler_worker.mutex);
        job->run(job->argument);
        worker_lock(&compiler_worker.mutex);
        compiler_worker.job=NULL;
        __atomic_store_n(&job->done,1,__ATOMIC_RELEASE);
        worker_signal(&compiler_worker.condition);
    }
    worker_unlock(&compiler_worker.mutex);
    return NULL;
}
int ps4glGLSLStartWorker(void (*progress)(void)) {
    if (!initialized) return 0;
    if (compiler_worker.active) return 1;
    memset(&compiler_worker,0,sizeof(compiler_worker));
#ifdef CORDIAL_ORBIS
    if (scePthreadMutexInit(&compiler_worker.mutex,NULL,"shader-worker")) return 0;
    if (scePthreadCondInit(&compiler_worker.condition,NULL,"shader-worker")) {
#else
    if (pthread_mutex_init(&compiler_worker.mutex,NULL)) return 0;
    if (pthread_cond_init(&compiler_worker.condition,NULL)) {
#endif
        worker_mutex_destroy(&compiler_worker.mutex); return 0;
    }
#ifdef CORDIAL_ORBIS
    OrbisPthreadAttr attr;
    int result=scePthreadAttrInit(&attr);
    if (!result) {
        result=scePthreadAttrSetstacksize(&attr,4*1024*1024);
        if (!result) result=scePthreadCreate(&compiler_worker.thread,&attr,compiler_thread,NULL,"shader-compile");
        scePthreadAttrDestroy(&attr);
    }
#else
    int result=pthread_create(&compiler_worker.thread,NULL,compiler_thread,NULL);
#endif
    if (result) {
        worker_cond_destroy(&compiler_worker.condition);
        worker_mutex_destroy(&compiler_worker.mutex); return 0;
    }
    compiler_worker.progress=progress;
    compiler_worker.active=1;
    return 1;
}
static void compiler_worker_stop(void) {
    if (!compiler_worker.active) return;
    worker_lock(&compiler_worker.mutex);
    compiler_worker.stop=1;
    worker_signal(&compiler_worker.condition);
    worker_unlock(&compiler_worker.mutex);
    worker_join(compiler_worker.thread,NULL);
    worker_cond_destroy(&compiler_worker.condition);
    worker_mutex_destroy(&compiler_worker.mutex);
    memset(&compiler_worker,0,sizeof(compiler_worker));
}
static void compiler_submit_work(void (*run)(void*),void* argument) {
    if (!compiler_worker.active){run(argument);return;}
    CompilerJob job={.run=run,.argument=argument};
    worker_lock(&compiler_worker.mutex);
    compiler_worker.job=&job;
    worker_signal(&compiler_worker.condition);
    while (!__atomic_load_n(&job.done,__ATOMIC_ACQUIRE)) {
        worker_unlock(&compiler_worker.mutex);
        if (compiler_worker.progress) compiler_worker.progress();
        worker_lock(&compiler_worker.mutex);
        if (__atomic_load_n(&job.done,__ATOMIC_ACQUIRE)) break;
        /* Wake immediately on completion; timeout only schedules another UI
         * tick. A sleep per cache hit adds a scheduler quantum to every job. */
#ifdef CORDIAL_ORBIS
        scePthreadCondTimedwait(&compiler_worker.condition,&compiler_worker.mutex,16000);
#else
        struct timespec deadline;clock_gettime(CLOCK_REALTIME,&deadline);
        deadline.tv_nsec+=16000000;
        if(deadline.tv_nsec>=1000000000){++deadline.tv_sec;deadline.tv_nsec-=1000000000;}
        pthread_cond_timedwait(&compiler_worker.condition,&compiler_worker.mutex,&deadline);
#endif
    }
    worker_unlock(&compiler_worker.mutex);
}
static void compiler_run_request(void* data){
    CompileRequest* request=data;
    request->result=request->compile(request->fragment,request->source,request->words,
                                     request->bytes,request->log,request->capacity);
}
static int compiler_submit(CompilerFunction compile,int fragment,const char* source,uint32_t** words,
                           size_t* bytes,char* log,size_t capacity){
    CompileRequest request={.compile=compile,.fragment=fragment,.source=source,.words=words,
                            .bytes=bytes,.log=log,.capacity=capacity};
    compiler_submit_work(compiler_run_request,&request);
    return request.result;
}

int ps4glCompileVulkanGLSL(int fragment,const char *source,uint32_t **words,
                         size_t *bytes,char *log,size_t capacity){
 return compiler_submit(compile_vulkan_sync,fragment,source,words,bytes,log,capacity);
}
