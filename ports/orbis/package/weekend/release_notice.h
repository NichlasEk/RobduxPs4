#pragma once
#include <atomic>
#include <cstdint>
#include <thread>

namespace robdux_menu {
class ReleaseNotice {
    // The launcher and the boot screen can both disappear before HTTPS returns.
    // Publish the finished image once, without retaining either display buffer.
    std::thread worker;
    std::atomic<bool> available{false};
    static constexpr int columns = 398, rows = 80;
    uint32_t panel[rows][columns];
    bool prepare(unsigned version);
    void check();
public:
    ~ReleaseNotice();
    void start();
    bool ready() const { return available.load(); }
    bool draw(uint32_t* pixels, int width, bool loading = false) const;
};
}
