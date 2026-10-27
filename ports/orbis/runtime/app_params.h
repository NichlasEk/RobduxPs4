#pragma once
#include <jnivm.h>
namespace cordial {
void register_app_params(jnivm::ENV*);
jobject make_init_params(jnivm::ENV*,const char* content,int width,int height);
jobject make_start_params(jnivm::ENV*,const char* content,jobject surface);
}
