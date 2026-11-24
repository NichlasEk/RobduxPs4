#include "android.h"
#include "menu_profile.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <atomic>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
static int configure() { return cordial::android_configure(1920, 1080, "sv", "SE") ? 0 : 1; }
static int descriptor(int fd, int64_t offset, int64_t length) {
    char bytes[8];
    ssize_t count = pread(fd, bytes, sizeof(bytes), offset);
    int closed = close(fd);
    return count != 8 || length != 8 || std::memcmp(bytes, "stored!", 8) || closed;
}
static int (*guest_worker)();
static std::atomic<bool> start{false};
static void* worker(void*) {
    while (!start.load()) {
#ifdef CORDIAL_ORBIS
        sceKernelUsleep(1000);
#else
        usleep(1000);
#endif
    }
    return reinterpret_cast<void*>(static_cast<intptr_t>(guest_worker()));
}
int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--symbols") == 0) {
        for (const auto& entry : cordial::android_symbols()) std::printf("libandroid.so\t%s\n", entry.first.c_str());
        return 0;
    }
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-android-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    cordial_menu_profile_start(out);
    linker::init();
    if (cordial::android_open_apk("/cordial-does-not-exist.apk") ||
        !cordial::android_open_apk(argc > 2 ? argv[2] : "/app0/cordial-assets.apk") ||
        cordial::android_open_apk("ignored.apk") ||
        cordial::android_configure(0, 720, "en", "US") ||
        !cordial::android_configure(1280, 720, "en", "US")) {
        std::fprintf(out, "FAIL Android backend setup\n"); return 1;
    }
    linker::load_library("libandroid.so", cordial::android_symbols());
    linker::load_library("libc.so", cordial::libc_symbols());
    linker::load_library("libcordial_android_probe.so", {
        {"cordial_probe_configuration", reinterpret_cast<void*>(&configure)},
        {"cordial_probe_asset_descriptor", reinterpret_cast<void*>(&descriptor)}});
    void* guest = linker::dlopen(argc > 1 ? argv[1] : "/app0/libcordial_android_guest.so", 2);
    if (!guest) { std::fprintf(out, "FAIL Android guest load: %s\n", linker::dlerror()); return 1; }
    void* symbol = linker::dlsym(guest, "cordial_android_test");
    int (*test)() = nullptr;
    std::memcpy(&test, &symbol, sizeof(test));
    int result = test ? test() : -1;
    if (result) { std::fprintf(out, "FAIL Android guest %d\n", result); return 1; }
    std::fprintf(out, "PASS Android ZIP assets/stored fd/CRC/path checks/config snapshots/locale canaries\n");
    symbol = linker::dlsym(guest, "cordial_asset_worker");
    std::memcpy(&guest_worker, &symbol, sizeof(guest_worker));
    if (!guest_worker) return 1;
    pthread_t threads[4];
    int count = 0;
    for (; count < 4; ++count) {
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[count], nullptr, worker, nullptr, "cordial-assets");
#else
        int error = pthread_create(&threads[count], nullptr, worker, nullptr);
#endif
        if (error) break;
    }
    bool passed = count == 4;
    start.store(true);
    for (int i = 0; i < count; ++i) {
        void* result = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &result);
#else
        int error = pthread_join(threads[i], &result);
#endif
        passed = passed && !error && !result;
    }
    if (!passed || linker::dlclose(guest)) { std::fprintf(out, "FAIL concurrent Android asset reads\n"); return 1; }
    std::fprintf(out, "PASS Android asset four workers/32 reads each; no client startup\n");
    cordial_menu_profile_report(0,0);
    if (out != stdout) std::fclose(out);
    return 0;
}
