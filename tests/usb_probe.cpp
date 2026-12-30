// Read-only check of the VIA channel: are answers ever extra, missing, stale or out of order?
#include "../tool/src/via.hpp"
#include "../tool/src/cdboot.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <array>
#include <vector>
using namespace sk61; using P = std::array<std::uint8_t, 32>;
static bool rd(HidDevice& d, P& p, int ms) { try { auto r = d.read(33, ms); if (r.size() != 33) return false; std::memcpy(p.data(), &r[1], 32); return true; } catch (...) { return false; } }
static void wr(HidDevice& d, const P& p) { std::uint8_t t[33] = {}; std::memcpy(t + 1, p.data(), 32); d.write(t, 33, 1000); }
static P req(int i) { P p{}; if (i % 3 == 0) { p[0] = 18; int o = (i * 28) % 560; p[1] = o >> 8; p[2] = o; p[3] = 28; } else if (i % 3 == 1) { p[0] = 14; int o = (i * 28) % 504; p[1] = o >> 8; p[2] = o; p[3] = 28; } else { p[0] = 4; p[1] = i % 4; p[2] = i % 5; p[3] = i % 14; } return p; }
static bool same(const P& a, const P& b) { return !std::memcmp(a.data(), b.data(), 4); }
static void show(const char* s, const P& p) { std::printf("  %s", s); for (int i = 0; i < 8; ++i) std::printf(" %d", p[i]); std::puts(""); }
int main() {
    auto d = open_hid_rw(find_via_path()); P p{}; int n = 0;
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    while (std::chrono::steady_clock::now() < end) if (rd(*d, p, 200)) { if (n++ < 6) show("heard", p); }
    std::printf("listening only, 12 s: %d packets from others\n", n);
    int ok = 0, stale = 0, foreign = 0, lost = 0, extra = 0; P prev{};
    for (int i = 0; i < 6000; ++i) { P q = req(i); wr(*d, q); bool got = false;
        for (int k = 0; k < 4 && !got; ++k) { if (!rd(*d, p, 150)) { ++lost; break; } if (same(p, q)) { ++ok; got = true; } else if (same(p, prev)) { if (stale++ < 4) show("stale", p); } else if (foreign++ < 4) show("other", p); }
        prev = q; if (i % 500 == 499) while (rd(*d, p, 20)) ++extra; }
    std::printf("one at a time: 6000 asked, %d right, %d stale, %d other, %d lost, %d extra\n", ok, stale, foreign, lost, extra);
    int both = 0, one = 0, none = 0, order = 0;
    for (int i = 0; i < 300; ++i) { P a = req(3 * i), b = req(3 * i + 1); wr(*d, a); wr(*d, b); std::vector<P> r; while (r.size() < 3 && rd(*d, p, 30)) r.push_back(p);
        if (r.size() == 2) { ++both; if (!same(r[0], a) || !same(r[1], b)) ++order; } else if (r.size() == 1) ++one; else ++none; }
    std::printf("two at once: 300 pairs, both answered %d (wrong order %d), only one %d, other %d\n", both, order, one, none);
}
