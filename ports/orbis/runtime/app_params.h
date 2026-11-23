#pragma once
#include <jnivm.h>
namespace cordial {
jobject make_exit_history(jnivm::ENV*);
void register_app_params(jnivm::ENV*);
jobject make_init_params(jnivm::ENV*,const char* content,int width,int height,const char* android_api_diagnostic="");
jobject make_start_params(jnivm::ENV*,const char* content,jobject surface);
jobject make_platform_params(jnivm::ENV*,const char* content,int width,int height);
jobject make_android_activity(jnivm::ENV*);
}
