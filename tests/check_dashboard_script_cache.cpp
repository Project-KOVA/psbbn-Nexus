/* Host harness. Use the real menu/module lists and signed input bytes with
 * a counting verifier double; the packaged ELF uses the stock verifier. */
#include <atomic>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

using Bytes = std::vector<unsigned char>;
struct Module { std::string page, path; Bytes bytes; };
static std::map<Bytes, bool> known;
static std::atomic<unsigned> calls{0};
static const unsigned char test_key[] = "fixture";
extern "C" int nx_verify_menu_script(unsigned, unsigned char *, unsigned, const unsigned char *,
                                     unsigned *, const char *, const char *, int);
extern "C" int nx_original_verify(unsigned n, unsigned char *p, unsigned keylen,
                                  const unsigned char *key, unsigned *out)
{
    ++calls;
    if (keylen != sizeof(test_key) || std::memcmp(key,test_key,keylen) ||
        !known.count(Bytes(p,p+n))) return -7;
    for (unsigned i=0; i<n; ++i) p[i] ^= 0x55;
    *out = n-32;
    return 0;
}
extern "C" int nx_original_valid(const void *, int ver) { return ver == 110; }

static void visit(const Module &m, int expected=0, const unsigned char *key=test_key, int version=110)
{
    Bytes caller = m.bytes;
    unsigned decoded = 0;
    int rc = nx_verify_menu_script(caller.size(), caller.data(), sizeof(test_key), key, &decoded,
                                   m.path.c_str(), m.page.c_str(), version);
    assert(rc == expected);
    if (rc == 0) {
        assert(decoded == caller.size()-32);
        for (unsigned i=0; i<caller.size(); ++i) assert(caller[i] == (m.bytes[i]^0x55));
        caller[0] ^= 0xff; // each caller owns its returned image
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    std::ifstream list(argv[1]);
    std::vector<Module> top, game;
    std::string page, path, fixture;
    while (std::getline(list,page,'\t') && std::getline(list,path,'\t') && std::getline(list,fixture)) {
        std::ifstream in(fixture, std::ios::binary);
        Bytes bytes((std::istreambuf_iterator<char>(in)), {});
        assert(bytes.size() >= 64);
        known[bytes] = true;
        (page.find("/game/")==std::string::npos ? top : game).push_back({page,path,bytes});
    }
    assert(top.size()==6 && game.size()==14);
    for (const auto &m : top) visit(m);
    for (const auto &m : game) visit(m);
    unsigned cold = calls;
    assert(cold >= 18 && cold <= 20);
    for (const auto &m : top) visit(m);
    for (const auto &m : game) visit(m);
    assert(calls == cold);

    Module edit = top.front();
    edit.bytes.back() ^= 1;
    visit(edit,-7);
    visit(edit,-7);
    visit(top.front());
    assert(calls == cold+3);
    unsigned char other[sizeof(test_key)] = {};
    visit(top.front(),-7,other);
    visit(top.front(),0,test_key,100);
    visit(top.front(),0,test_key,100); // failed AMX admission
    Module remote = top.front();
    remote.page = "http://example.invalid/top.xml";
    visit(remote); visit(remote);
    assert(calls == cold+8);
    std::vector<std::thread> threads;
    for (unsigned i=0;i<4;++i)
        threads.emplace_back([&game] { for (const auto &m:game) visit(m); });
    for (auto &t : threads) t.join();
    assert(calls == cold+8);

    // Exercise eviction under more distinct large inputs than the RAM budget.
    Module extra = game.front();
    for (unsigned i=0; i<10; ++i) {
        extra.bytes[0] ^= static_cast<unsigned char>(i+1);
        extra.path = "/opt0/bn/script/game/fixture"+std::to_string(i)+".bnx";
        known[extra.bytes] = true;
        visit(extra);
    }
    unsigned after_pressure = calls;
    visit(top.front());
    assert(calls == after_pressure+1);
    std::cout << "{\"menuModuleLoads\":20,\"coldVerifierCalls\":" << cold
              << ",\"secondVisitVerifierCalls\":0,\"hostVerifierDouble\":true}\n";
}
