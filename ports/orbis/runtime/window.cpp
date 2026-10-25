#include "window.h"
#include <cerrno>
#include <limits>
#include <mutex>
#include <new>
#include <unordered_map>
#include <memory>
namespace {
struct Window {int width,height;void* owner;unsigned refs=1;};
struct State {std::mutex mutex;std::unordered_map<void*,std::unique_ptr<Window>> windows;};
State& state(){static State value;return value;}
struct NativeError {int saved=errno;~NativeError(){errno=saved;}};
}
extern "C" void* cordial_window_create(int width,int height,void* owner){
    NativeError saved;if(width<=0||height<=0||!owner)return nullptr;
    try{
        auto window=std::make_unique<Window>(Window{width,height,owner});void* key=window.get();
        auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);s.windows.emplace(key,std::move(window));return key;
    }catch(const std::bad_alloc&){return nullptr;}
}
extern "C" int cordial_window_acquire(void* window){
    NativeError saved;auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    auto it=s.windows.find(window);if(it==s.windows.end()||it->second->refs==std::numeric_limits<unsigned>::max())return 0;
    ++it->second->refs;return 1;
}
extern "C" void cordial_window_release(void* window){
    NativeError saved;auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    auto it=s.windows.find(window);if(it!=s.windows.end()&&!--it->second->refs)s.windows.erase(it);
}
extern "C" int cordial_window_width(void* window){
    NativeError saved;auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    auto it=s.windows.find(window);return it==s.windows.end()?-22:it->second->width;
}
extern "C" int cordial_window_height(void* window){
    NativeError saved;auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    auto it=s.windows.find(window);return it==s.windows.end()?-22:it->second->height;
}
extern "C" unsigned cordial_window_references(void* window){
    NativeError saved;auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    auto it=s.windows.find(window);return it==s.windows.end()?0:it->second->refs;
}
extern "C" void* cordial_window_owner(void* window){
    NativeError saved;auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    auto it=s.windows.find(window);return it==s.windows.end()?nullptr:it->second->owner;
}
