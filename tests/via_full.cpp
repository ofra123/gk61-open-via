// Tests VIA's commands on the real keyboard. Key writes go to layer 3 only. Everything is put back.
//   backup FILE | verify FILE | restore FILE | test FILE (makes the backup first) | replay FILE PACKETS (hex lines recorded from usevia.app)
#include "../tool/src/via.hpp"
#include "../tool/src/cdboot.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
using namespace sk61; using V = std::vector<std::uint8_t>; using P = std::array<std::uint8_t, 32>;
static std::unique_ptr<HidDevice> dev; static int bad, done;
static P ask(V p) { p.resize(32); return via_exchange(*dev, p); }
static void ok(const char* n, bool v) { ++done; if (!v) ++bad; std::printf("%s %s\n", v ? "PASS" : "FAIL", n); std::fflush(stdout); }
static V read(std::uint8_t cmd, int size) { V r; for (int o = 0; o < size; o += 28) { int n = std::min(28, size - o); auto a = ask({cmd, std::uint8_t(o >> 8), std::uint8_t(o), std::uint8_t(n)}); r.insert(r.end(), a.begin() + 4, a.begin() + 4 + n); } return r; }
static void write(std::uint8_t cmd, const V& d, int from, int to) { for (int o = from; o < to; o += 28) { int n = std::min(28, to - o); V p{cmd, std::uint8_t(o >> 8), std::uint8_t(o), std::uint8_t(n)}; p.insert(p.end(), d.begin() + o, d.begin() + o + n); ask(p); } }
static const std::uint8_t opts[][2] = {{3,1},{3,2},{3,3},{3,4},{3,5},{3,6},{3,7},{3,8},{3,9},{3,10},{4,1},{4,2}};
static V snap() { V s = read(0x12, 560), m = read(0x0E, 512); s.insert(s.end(), m.begin(), m.end()); for (auto& o : opts) { auto a = ask({8, o[0], o[1]}); s.push_back(a[3]); bool two = (o[0] == 3 && o[1] >= 4 && o[1] <= 6) || (o[0] == 4 && o[1] == 1); s.push_back(two ? a[4] : 0); } return s; }
static void put(const V& s) { write(0x13, s, 0, 560); V m(s.begin() + 560, s.begin() + 1072); write(0x0F, m, 0, 512); int i = 1072; for (auto& o : opts) { ask({7, o[0], o[1], s[i], s[i + 1]}); i += 2; } ask({9, 3}); }
static V load(const char* f) { std::ifstream i(f, std::ios::binary); V s((std::istreambuf_iterator<char>(i)), {}); if (s.size() != 1096) throw std::runtime_error("bad backup file"); return s; }
static void save(const char* f, const V& s) { std::ofstream(f, std::ios::binary).write(reinterpret_cast<const char*>(s.data()), s.size()); }
int main(int n, char** v) { V keep; try { if (n < 3) return 2; const std::string c = v[1]; dev = open_hid_rw(find_via_path());
    if (c == "backup") { auto a = snap(); if (a != snap()) throw std::runtime_error("two reads differ"); save(v[2], a); std::puts("backup saved, two reads agree"); return 0; }
    if (c == "verify") { ok("everything matches the backup", snap() == load(v[2])); return bad; }
    if (c == "restore") { put(load(v[2])); ok("restored", snap() == load(v[2])); return bad; }
    keep = load(v[2]); if (snap() != keep) { std::puts("Backup is out of date, make a new one"); keep.clear(); return 1; }
    if (c == "test") {
        ok("protocol 12", ask({1})[2] == 12); ok("4 layers", ask({0x11})[1] == 4); ok("16 macros", ask({0x0C})[1] == 16); { auto a = ask({0x0D}); ok("512 bytes for macros", (a[1] << 8 | a[2]) == 512); }
        std::printf("firmware version %d\n", ask({2, 4})[4]); ok("key tester answers", ask({2, 3})[0] == 2); ok("unknown command refused", ask({0x55})[0] == 0xFF);
        { bool g = true; for (int i = 0; i < 280; ++i) { auto a = ask({4, std::uint8_t(i / 70), std::uint8_t(i % 70 / 14), std::uint8_t(i % 14)}); g &= a[4] == keep[i * 2] && a[5] == keep[i * 2 + 1]; } ok("all 280 key slots read the same both ways", g); }
        static const int kinds[] = {4, 0x1E, 0x28, 0x39, 0x3A, 0x45, 0x4F, 0x65, 0xA8, 0xA9, 0xAE, 0xB2, 0xBD, 0xE0, 0xE7, 0x0204, 0x0106, 0x0F07, 0x2129, 0x4129, 0x412C, 0x5221, 0x5222, 0x5223, 0x5261, 0x5262, 0x7700, 0x770F, 0x7820, 0x7829, 0x7842, 0x7C00, 0x7C77, 0x7C78, 0x7E00, 0, 1};
        { bool g = true; int k = 0; for (int kc : kinds) { std::uint8_t r = k % 5, q = k % 14; ++k; ask({5, 3, r, q, std::uint8_t(kc >> 8), std::uint8_t(kc)}); auto a = ask({4, 3, r, q}); g &= (a[4] << 8 | a[5]) == kc; } ok("37 kinds of key can be assigned", g); }
        { V k = keep; for (int i = 420; i < 560; ++i) k[i] = std::uint8_t(i * 37 + 5); write(0x13, k, 420, 560); auto a = read(0x12, 560); ok("loading a whole saved layer works", std::equal(a.begin() + 420, a.end(), k.begin() + 420)); ok("other layers are untouched", std::equal(a.begin(), a.begin() + 420, keep.begin())); }
        ask({5, 9, 1, 1, 0, 4}); ask({5, 0, 7, 1, 0, 4}); ask({5, 0, 1, 40, 0, 4}); { auto a = read(0x12, 560); ok("keys that do not exist are ignored", std::equal(a.begin(), a.begin() + 420, keep.begin())); }
        { V m(512); for (int i = 0; i < 512; ++i) m[i] = std::uint8_t(i * 31 + 7); write(0x0F, m, 0, 512); ok("macro memory holds all 512 bytes", read(0x0E, 512) == m); }
    } else if (c == "replay") { std::ifstream f(v[3]); std::string l; int sent = 0; V want = keep; std::map<int, int> cmds; while (std::getline(f, l)) { V p; std::istringstream s(l); std::string b; while (s >> b) p.push_back(std::uint8_t(std::stoi(b, nullptr, 16))); if (p.empty()) continue; p.resize(32);
            if (p[0] == 6 || p[0] == 0x0A || p[0] == 0x0B || p[0] == 0x10) { std::printf("skipped command %02X\n", p[0]); continue; } auto a = ask(p); ++sent; ++cmds[p[0]]; if (a[0] == 0xFF) { std::printf("refused:"); for (int i = 0; i < 6; ++i) std::printf(" %02X", p[i]); std::puts(""); ++bad; }
            if (p[0] == 5) { int i = (p[1] * 70 + p[2] * 14 + p[3]) * 2; want[i] = p[4]; want[i + 1] = p[5]; } if (p[0] == 0x0F) for (int i = 0; i < p[3]; ++i) want[560 + (p[1] << 8 | p[2]) + i] = p[4 + i]; if (p[0] == 0x13) for (int i = 0; i < p[3]; ++i) want[(p[1] << 8 | p[2]) + i] = p[4 + i];
            if (p[0] == 7) { int i = 0; for (auto& o : opts) { if (o[0] == p[1] && o[1] == p[2]) { want[1072 + i] = p[3]; if ((o[0] == 3 && o[1] >= 4 && o[1] <= 6) || (o[0] == 4 && o[1] == 1)) want[1073 + i] = p[4]; } i += 2; } } }
        std::printf("%d website messages sent:", sent); for (auto& k : cmds) std::printf(" %02X x%d", k.first, k.second); std::puts(""); ok("the keyboard holds exactly what the website set", snap() == want); }
    put(keep); ok("your layout, macros and settings are back", snap() == keep); std::printf("%s: %d checks\n", bad ? "FAILED" : "ALL PASSED", done); return bad != 0;
} catch (const std::exception& e) { std::printf("Error: %s\n", e.what()); if (!keep.empty()) try { dev.reset(); dev = open_hid_rw(find_via_path()); put(keep); std::puts("put back after the error"); } catch (...) { std::puts("NOT put back, run restore"); } return 1; } }
