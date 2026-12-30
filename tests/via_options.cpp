// Sets every VIA option to several values, reads each back, then puts your values back.
#include "../tool/src/via.hpp"
#include "../tool/src/cdboot.hpp"
#include <chrono>
#include <cstdio>
#include <thread>
int main() try { auto d = sk61::open_hid_rw(sk61::find_via_path()); using V = std::vector<std::uint8_t>; auto ask = [&](V p) { p.resize(32); return sk61::via_exchange(*d, p); };
    struct O { std::uint8_t ch, id; bool two; V vals; }; std::vector<O> os{{3, 1, 0, {0, 90, 255}}, {3, 2, 0, {}}, {3, 3, 0, {0, 128, 255}}, {3, 4, 1, {0, 85}}, {3, 5, 1, {40, 0}}, {3, 6, 1, {200, 20}}, {3, 7, 0, {1, 0}}, {3, 8, 0, {5, 60, 0}}, {3, 9, 0, {1, 2, 0}}, {3, 10, 0, {0, 1}}, {4, 1, 1, {1}}, {4, 2, 0, {1, 0}}};
    for (std::uint8_t i = 0; i < 29; ++i) os[1].vals.push_back(i);
    std::vector<V> keep; for (auto& o : os) { auto a = ask({8, o.ch, o.id}); keep.emplace_back(a.begin(), a.end()); } int bad = 0, n = 0; double worst = 0;
    for (auto& o : os) for (auto x : o.vals) { ask({7, o.ch, o.id, x, 77}); if (o.id == 2 && o.ch == 3) for (int k = 0; k < 40; ++k) { auto t = std::chrono::steady_clock::now(); ask({1}); worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count()); } auto a = ask({8, o.ch, o.id}); ++n; if (a[0] != 8 || a[3] != x || (o.two && a[4] != 77)) { ++bad; std::printf("MISMATCH %d/%d %d -> %d\n", o.ch, o.id, x, a[3]); } }
    ask({7, 3, 2, 29}); if (ask({8, 3, 2})[3] == 29) { ++bad; std::puts("accepts an unknown effect"); } if (ask({8, 3, 99})[0] != 0xFF) { ++bad; std::puts("accepts an unknown option"); }
    for (std::size_t i = 0; i < os.size(); ++i) ask({7, os[i].ch, os[i].id, keep[i][3], keep[i][4]});
    for (std::size_t i = 0; i < os.size(); ++i) { auto a = ask({8, os[i].ch, os[i].id}); if (a[3] != keep[i][3] || (os[i].two && a[4] != keep[i][4])) ++bad; std::printf("%d/%d=%d%s", os[i].ch, os[i].id, a[3], i + 1 < os.size() ? "  " : "\n"); }
    std::printf("%s: %d settings tried, slowest answer %.1f ms\n", bad ? "options FAILED" : "options passed", n, worst); return bad != 0;
} catch (const std::exception& e) { std::printf("Error: %s\n", e.what()); return 1; }
