#include "release_check.h"
#include <cassert>
#include <fstream>
#include <iostream>

using namespace robdux_menu::releases;

static std::string release(const std::string& number) {
    return R"({"assets":[{"size":12,"name":"Robdux-PS4-Runtime-)" + number + R"(.pkg","state":"uploaded"}],)"
           R"("prerelease":false,"tag_name":"ps4-v)" + number + R"(.0","draft":false})";
}

static std::string changed(std::string text, const std::string& from, const std::string& to) {
    return text.replace(text.find(from), from.size(), to);
}

static unsigned latest(const std::string& response) {
    unsigned result = 9999;
    assert(ReleaseList(response).parse(result));
    return result;
}

int main(int argc, char** argv) {
    assert(version("01.09") == 109 && version("01.10") == 110);
    assert(version("01.14") == version("1.14") && version("10.00") > version("9.99"));
    for (unsigned v = 1; v <= 9999; ++v) {
        assert(version(label(v)) == v);
        assert(tag_version("ps4-v" + label(v) + ".0") == v);
    }
    for (const auto* tag : {"v1.15.0", "ps4-v1.150.0", "ps4-v1.15.1", "ps4-v1.15.0-rc",
                            "ps4-v1.15", "ps4-v-1.10.0", "ps4-v1.x.0", "ps4-v100.00.0", ""})
        assert(!tag_version(tag));
    assert(tag_version("ps4-v2.1.0") == 201);
    auto newer = release("1.15"), old = release("1.09");
    assert(latest("[]") == 0);
    assert(latest("[ " + old + "," + newer + "," + release("1.10") + " ]\n") == 115);
    for (const auto& skip : {
        changed(newer, "ps4-v", "v"), changed(newer, "ps4-v", "linux-v"),
        changed(newer, "1.15.pkg", "1.14.pkg"), changed(newer, ".pkg", ".pkg.sha256"),
        changed(newer, "uploaded", "starter"), changed(newer, "12", "0"),
        changed(newer, "12", "\"12\""), changed(newer, "draft", "other"),
        changed(newer, "prerelease", "other"), changed(newer, "false", "true"),
        changed(newer, "draft\":false", "draft\":true"), changed(newer, "false", "\"false\""),
        changed(newer, "tag_name", "name"), changed(newer, "assets", "files"),
        std::string(R"({"body":"ps4-v9.99.0","author":{"nested":[null,true,-1.2e3]},"assets":[]})")})
        assert(latest("[" + skip + "," + old + "]") == 109);

    const std::string response = "[" + newer + "]";
    for (size_t n = 0; n < response.size(); ++n) {
        unsigned v = 0;
        assert(!ReleaseList(response.substr(0, n)).parse(v) && v == 0);
    }
    for (const auto& bad : {response + "x", response + std::string(max_response, ' '),
                            changed(response, "12", "01"), changed(response, "12", "[[[]]"),
                            changed(response, "12", std::string(20, '[') + std::string(20, ']')),
                            changed(response, "uploaded", "\\x"), changed(response, "draft", "prerelease"),
                            changed(response, "name\":", "name\":1,\"name\":"),
                            "[" + newer + ",]", std::string("{\"message\":\"rate limit\"}")}) {
        unsigned v = 0;
        assert(!ReleaseList(bad).parse(v) && v == 0);
    }
    unsigned v = 0;
    assert(cached("1000 0115\n", 1000, v) && v == 115);
    assert(cached("1000 0000\n", 1000 + refresh_seconds - 1, v) && !v);
    assert(!cached("1000 0115\n", 1000 + refresh_seconds, v));
    for (const auto* entry : {"", "0 0115\n", "1001 0115\n", "1000 115\n", "1000 -125\n",
                              "1000 0115", "1000 0115\nx", "99999999999999999999 0115\n"})
        assert(!cached(entry, 1000, v));
    if (argc == 2) {
        std::ifstream in(argv[1]);
        assert(in);
        const std::string json{std::istreambuf_iterator<char>(in), {}};
        std::cout << "Latest stable PS4 package in supplied JSON: " << label(latest(json)) << '\n';
    }
    std::cout << "PASS release versions, matching uploaded PKGs, malformed responses, cache expiry\n";
}
