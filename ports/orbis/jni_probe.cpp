#include <jnivm.h>
#include "runtime/framework.h"
#include <cstdio>
#include <cstring>
#include <stdexcept>

static void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    FILE *report = stdout;
#ifdef CORDIAL_ORBIS
    report = std::fopen("/data/cordial-jni-probe.log", "w");
    if (!report) report = stdout;
#endif
    std::setvbuf(report, nullptr, _IONBF, 0);
    int result = 1;
    try {
        jnivm::VM vm;
        auto *env = vm.GetJNIEnv();
        check(env != nullptr, "GetJNIEnv");
        auto string = env->NewStringUTF("Cordial Orbis");
        check(string != nullptr, "NewStringUTF");
        check(env->GetStringLength(string) == 13, "UTF-16 length");
        const char *text = env->GetStringUTFChars(string, nullptr);
        check(text != nullptr, "GetStringUTFChars");
        const bool equal = std::strcmp(text, "Cordial Orbis") == 0;
        env->ReleaseStringUTFChars(string, text);
        check(equal, "UTF-8 contents");
        auto array = env->NewIntArray(3);
        check(array != nullptr, "NewIntArray");
        const jint values[] = {4, 16, 42};
        jint readback[3] = {};
        env->SetIntArrayRegion(array, 0, 3, values);
        env->GetIntArrayRegion(array, 0, 3, readback);
        check(std::memcmp(values, readback, sizeof(values)) == 0, "array readback");
        check(!env->ExceptionCheck(), "unexpected Java exception");
        env->DeleteLocalRef(string);
        env->DeleteLocalRef(array);
        std::fprintf(report, "PASS libjnivm string/array/reference roundtrip; Roblox not loaded\n");
        int framework=cordial::test_bootstrap_framework();
        if(framework){std::fprintf(report,"FAIL bootstrap framework fixture=%d\n",framework);return 1;}
        std::fprintf(report,"PASS strict framework class loader/identity/errors/device fields/VM isolation\n");
        result = 0;
    } catch (const std::exception &error) {
        std::fprintf(report, "FAIL libjnivm: %s\n", error.what());
    }
    if (report != stdout) std::fclose(report);
    return result;
}
