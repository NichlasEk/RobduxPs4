#include <dirent.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <pthread.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(sizeof(struct dirent)==280&&offsetof(struct dirent,d_name)==19,"NDK dirent layout");
static int scan(const char* root){
    DIR* a=opendir(root);CHECK(a);
    DIR* b=opendir(root);CHECK(b);
    unsigned char seen[400]={0};unsigned count=0,special=0;
    struct dirent* first=readdir(b);CHECK(first);
    struct dirent saved;memcpy(&saved,first,sizeof(saved));
    struct dirent* entry;
    errno=77;
    while((entry=readdir(a))){
        CHECK(errno==77);
        size_t n=strlen(entry->d_name);CHECK(n>0&&n<=255);
        CHECK(entry->d_reclen==((19+n+1+7)&~7));
        char path[1024];snprintf(path,sizeof(path),"%s/%s",root,entry->d_name);
        struct stat st;CHECK(lstat(path,&st)==0);
        CHECK(entry->d_ino==st.st_ino);
        CHECK(entry->d_type==((st.st_mode>>12)&15));
        if(entry->d_name[0]=='f'&&n==4){
            int k=(entry->d_name[1]-'0')*100+(entry->d_name[2]-'0')*10+entry->d_name[3]-'0';
            CHECK(k>=0&&k<400&&!seen[k]);seen[k]=1;
        }else if(!strcmp(entry->d_name,"."))special|=1;
        else if(!strcmp(entry->d_name,".."))special|=2;
        else if(!strcmp(entry->d_name,"sub"))special|=4;
        else if(!strcmp(entry->d_name,"link"))special|=8;
        else if(!strcmp(entry->d_name,"broken"))special|=16;
        else {CHECK(n==255);for(size_t i=0;i<n;i++)CHECK(entry->d_name[i]=='x');special|=32;}
        CHECK(!memcmp(first,&saved,sizeof(saved)));
        ++count;
    }
    CHECK(errno==77&&count==406&&special==63);
    for(int i=0;i<400;i++)CHECK(seen[i]);
    CHECK(!readdir(a)&&errno==77);
    CHECK(closedir(a)==0&&errno==77);
    count=1;while(readdir(b)){++count;CHECK(count<=406);}CHECK(count==406&&errno==77);
    CHECK(closedir(b)==0&&errno==77);
    return 0;
}
struct Worker {const char* root;int result;};
static void* worker(void* argument){struct Worker* w=argument;w->result=scan(w->root);return 0;}
int cordial_directories_test(const char* root){
    char path[1024];snprintf(path,sizeof(path),"%s/absent",root);
    errno=0;CHECK(!opendir(path)&&errno==ENOENT);
    snprintf(path,sizeof(path),"%s/f000",root);errno=0;CHECK(!opendir(path)&&errno==ENOTDIR);
    errno=0;CHECK(!opendir("")&&errno==ENOENT);
    int result=scan(root);if(result)return result;
    result=scan("entries");if(result)return result;
    struct Worker w={root,-1};pthread_t thread;
    CHECK(pthread_create(&thread,0,worker,&w)==0);
    result=scan(root);CHECK(pthread_join(thread,0)==0);
    CHECK(w.result==0);return result;
}
