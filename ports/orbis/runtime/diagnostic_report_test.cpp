#include "diagnostic_report.h"
#include <cassert>
#include <thread>
#include <vector>
#include <set>
#include <string>
int main(){
    FILE* file=tmpfile();assert(file);std::setvbuf(file,nullptr,_IONBF,0);
    std::vector<std::thread> workers;
    for(int t=0;t<8;++t)workers.emplace_back([=]{for(int n=0;n<1000;++n){errno=EAGAIN;assert(cordial::diagnostic_report(file,"THREAD %d RECORD %d åäö\n",t,n)>0);assert(errno==EAGAIN);}});
    for(auto& w:workers)w.join();rewind(file);std::set<std::string> lines;char line[128];
    while(fgets(line,sizeof(line),file))assert(lines.insert(line).second);
    assert(lines.size()==8000);
    for(int t=0;t<8;++t)for(int n=0;n<1000;++n){snprintf(line,sizeof(line),"THREAD %d RECORD %d åäö\n",t,n);assert(lines.count(line));}
    fclose(file);return 0;
}
