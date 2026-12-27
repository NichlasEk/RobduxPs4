#include "release_notice.h"
#include "release_check.h"
#include <orbis/Http.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <unistd.h>

extern "C" int cordial_native_network_ready();
// OpenOrbis declares these entry points without arguments.
extern "C" void ssl_term(int) __asm__("sceSslTerm");
extern "C" int receive_timeout(int, uint32_t) __asm__("sceHttpSetRecvTimeOut");
extern "C" int auto_redirect(int, int) __asm__("sceHttpSetAutoRedirect");
extern "C" int resolve_retry(int, int) __asm__("sceHttpSetResolveRetry");

namespace robdux_menu {
namespace {
constexpr char endpoint[] = "https://api.github.com/repos/NichlasEk/RobduxPs4/releases?per_page=10";
constexpr char cache[] = "/data/robdux-release-v1";
constexpr char temporary[] = "/data/robdux-release-v1.tmp";

std::string read_line(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return {};
    char text[32];
    auto n = fread(text, 1, sizeof(text), f);
    if (ferror(f) || n == sizeof(text)) n = 0;
    fclose(f);
    return std::string(text, n);
}

void save(int64_t now, unsigned latest) {
    if (now <= 0) return;
    FILE* f = fopen(temporary, "wb");
    if (!f) return;
    bool ok = fprintf(f, "%lld %04u\n", static_cast<long long>(now), latest) > 0;
    if (fclose(f) != 0 || !ok || rename(temporary, cache) != 0) unlink(temporary);
}

// Only the network library is shared with the client. The request has its
// own pool, default certificate checks and no account or session state.
struct Request {
    int pool = -1, ssl = -1, http = -1, tmpl = -1, conn = -1, req = -1;
    const char* step = "init";
    int rc = 0, status = 0;
    ~Request() {
        if (req >= 0) sceHttpDeleteRequest(req);
        if (conn >= 0) sceHttpDeleteConnection(conn);
        if (tmpl >= 0) sceHttpDeleteTemplate(tmpl);
        if (http >= 0) sceHttpTerm(http);
        if (ssl >= 0) ssl_term(ssl);
        if (pool >= 0) sceNetPoolDestroy(pool);
    }

    bool get(std::string& body) {
        constexpr uint32_t timeout = 3000000;
        const auto start = sceKernelGetProcessTime();
        if (!cordial_native_network_ready() ||
            (rc = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL)) < 0 ||
            (rc = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP)) < 0) return false;
        step = "context";
        if ((rc = pool = sceNetPoolCreate("robdux-update", 64*1024, 0)) < 0 ||
            (rc = ssl = sceSslInit(1024*1024)) < 0 ||
            (rc = http = sceHttpInit(pool, ssl, 1024*1024)) < 0 ||
            (rc = tmpl = sceHttpCreateTemplate(http, "Robdux-PS4-Release-Check", ORBIS_HTTP_VERSION_1_1, 0)) < 0)
            return false;
        step = "options";
        if ((rc = auto_redirect(tmpl, 0)) < 0 || (rc = resolve_retry(tmpl, 1)) < 0 ||
            (rc = sceHttpSetResolveTimeOut(tmpl, timeout)) < 0 ||
            (rc = sceHttpSetConnectTimeOut(tmpl, timeout)) < 0 ||
            (rc = sceHttpSetSendTimeOut(tmpl, timeout)) < 0 ||
            (rc = receive_timeout(tmpl, timeout)) < 0) return false;
        step = "request";
        if ((rc = conn = sceHttpCreateConnectionWithURL(tmpl, endpoint, false)) < 0 ||
            (rc = req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, endpoint, 0)) < 0 ||
            (rc = sceHttpAddRequestHeader(req, "Accept", "application/vnd.github+json", 0)) < 0 ||
            (rc = sceHttpAddRequestHeader(req, "Accept-Encoding", "identity", 0)) < 0) return false;
        step = "send";
        if ((rc = sceHttpSendRequest(req, nullptr, 0)) < 0) return false;
        step = "status";
        if ((rc = sceHttpGetStatusCode(req, &status)) < 0 || status != 200) return false;
        step = "read";
        int kind = -1;
        size_t length = 0;
        bool known = sceHttpGetResponseContentLength(req, &kind, &length) == 0 &&
                     kind == ORBIS_HTTP_CONTENTLEN_EXIST;
        if (known && length > releases::max_response) return false;
        char buffer[4096];
        while (sceKernelGetProcessTime() - start < 8000000) {
            rc = sceHttpReadData(req, buffer, sizeof(buffer));
            if (rc < 0 || static_cast<size_t>(rc) > sizeof(buffer) ||
                body.size() + rc > releases::max_response) return false;
            if (!rc) {
                if (known && body.size() != length) return false;
                step = "json";
                return true;
            }
            body.append(buffer, rc);
        }
        return false;
    }
};
}

void ReleaseNotice::check() {
    const auto version = read_line("/app0/client-runtime-version");
    if (version.size() != 6 || version.back() != '\n') return;
    const unsigned installed = releases::version(version.substr(0, 5));
    if (!installed || access("/data/robdux-no-update-check", F_OK) == 0) return;
    const auto start = sceKernelGetProcessTime();
    const auto now = time(nullptr);
    unsigned latest = 0;
    const char* source = "cache";
    if (!releases::cached(read_line(cache), now, latest)) {
        Request request;
        std::string response;
        source = "github";
        if (!request.get(response) || !releases::ReleaseList(response).parse(latest)) {
            if (auto* log = fopen("/data/robdux-update.log", "w")) {
                fprintf(log, "UPDATE failed step=%s rc=0x%x status=%d bytes=%zu\n",
                        request.step, static_cast<unsigned>(request.rc), request.status, response.size());
                fclose(log);
            }
            return;
        }
        save(now, latest);
    }
    if (latest > installed && prepare(latest)) available.store(true);
    if (auto* log = fopen("/data/robdux-update.log", "w")) {
        fprintf(log, "UPDATE source=%s installed=%u.%02u latest=%u.%02u notice=%d elapsed_ms=%llu\n",
                source, installed/100, installed%100, latest/100, latest%100, ready(),
                (unsigned long long)(sceKernelGetProcessTime()-start)/1000);
        fclose(log);
    }
}

bool ReleaseNotice::prepare(unsigned version) {
    const auto number = releases::label(version);
    FILE* f = fopen("/app0/weekend/update.bgra", "rb");
    if (!f) return false;
    bool ok = fread(panel, 1, sizeof(panel), f) == sizeof(panel);
    for (char ch : std::string("0123456789.")) {
        uint32_t glyph[28][14];
        if (fread(glyph, 1, sizeof(glyph), f) != sizeof(glyph)) { ok = false; break; }
        int x = 267 - 7 * static_cast<int>(number.size());
        for (char digit : number) {
            const int pad = digit == '.' ? 4 : 0, advance = 14 - 2*pad;
            if (digit == ch) {
                for (int y = 0; y < 28; ++y)
                    memcpy(&panel[y+11][x], glyph[y]+pad, advance*sizeof(uint32_t));
            }
            x += advance;
        }
    }
    fclose(f);
    return ok;
}

bool ReleaseNotice::draw(uint32_t* pixels, int width, bool loading) const {
    if (!ready() || width < 2*columns + 48) return false;
    int left = loading ? width/2 - columns : width - 48 - 2*columns;
    auto* line = pixels + (loading ? 50 : 24)*width + left;
    for (const auto& row : panel) {
        for (int x = 0; x < columns; ++x) line[2*x] = line[2*x+1] = row[x];
        memcpy(line + width, line, 2*sizeof(row));
        line += 2*width;
    }
    return true;
}

void ReleaseNotice::start() {
    if (worker.joinable()) return;
    try {
        worker = std::thread([this]{
            try { check(); } catch (...) { /* The launcher remains usable without the notice. */ }
        });
    } catch (...) {}
}

ReleaseNotice::~ReleaseNotice() {
    if (worker.joinable()) worker.join();
}
}
