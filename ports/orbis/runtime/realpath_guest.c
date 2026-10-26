#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_realpath_test(int native){
    char root[4096],expected[4096];CHECK(getcwd(root,sizeof(root))==root);
    struct {uint64_t before;char value[4096];uint64_t after;} out={123,{0},456};
    const char* valid[]={".","./d/..","d/sub/../..","d//./sub/../../","./",""};
    for(int i=0;*valid[i];i++){errno=77;CHECK(realpath(valid[i],out.value)==out.value&&!strcmp(out.value,root)&&errno==77);}
    strcpy(expected,root);strcat(expected,"/file");
    errno=77;char* allocated=realpath("file",0);CHECK(allocated&&!strcmp(allocated,expected)&&errno==77);free(allocated);
    CHECK(realpath(expected,out.value)==out.value&&!strcmp(out.value,expected));
    strcpy(out.value,"d/../file");CHECK(realpath(out.value,out.value)==out.value&&!strcmp(out.value,expected));
    const char* invalid[]={"file/..","file/.","file/"};
    for(int i=0;i<3;i++){strcpy(out.value,"unchanged");errno=77;CHECK(!realpath(invalid[i],out.value)&&errno==ENOTDIR&&!strcmp(out.value,"unchanged"));}
    errno=77;CHECK(!realpath("missing/..",out.value)&&errno==ENOENT);
    errno=77;CHECK(!realpath("",out.value)&&errno==ENOENT);
    errno=77;CHECK(!realpath(0,out.value)&&errno==EINVAL);
    char huge[4097];memset(huge,'x',4096);huge[4096]=0;errno=77;CHECK(!realpath(huge,out.value)&&errno==ENAMETOOLONG);
    if(native){errno=77;CHECK(!realpath("link/../..",out.value)&&errno==ENOSYS);}
    else {
        CHECK(realpath("link/../..",out.value)==out.value&&!strcmp(out.value,root));
        errno=77;CHECK(!realpath("broken",out.value)&&errno==ENOENT);
        errno=77;CHECK(!realpath("loopa",out.value)&&errno==ELOOP);
    }
    CHECK(realpath("/../../",out.value)==out.value&&!strcmp(out.value,"/"));
    CHECK(out.before==123&&out.after==456);return 0;
}
