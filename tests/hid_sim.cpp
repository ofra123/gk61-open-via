// A pretend keyboard for testing the flashing tool. No USB access at all.
// Models the documented bootloader rules: the header packet erases everything,
// finalize checks the data, and the program only starts if the header is valid.
#include "../tool/src/hid.hpp"
#include "../tool/src/cdboot.hpp"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace sk61;
namespace {
std::string env(const char* k) { const char* v = std::getenv(k); return v ? v : ""; }
struct Sim {
    std::string mode = env("SIM_MODE").empty() ? "app" : env("SIM_MODE");
    std::vector<std::uint8_t> flash = std::vector<std::uint8_t>(0x10000, 0xFF);
    std::array<std::uint8_t, 64> reply{};
    int writes = 0, erases = 0; bool jumped = false;
    Sim() {
        std::uint8_t m[8] = {0x2d,0,0x12,0x27,0xff,0xff,0xcd,0x9d}, o[8] = {0x5c,0,0x26,0x27,0xff,0xff,0xe9,0x7b};
        if (env("SIM_MODEL") != "blank") std::memcpy(&flash[0x2900], env("SIM_MODEL") == "other" ? o : m, 8);
        flash[0x100] = 0xB0; flash[0xFC00] = 0xB1; // bootloader and boot-key markers
    }
    ~Sim() {
        const auto h = verify_header(&flash[0x2800], 32);
        std::cerr << "SIM mode=" << mode << " erases=" << erases << " writes=" << writes
                  << " model=" << read_le32(&flash[0x2900])
                  << " image_ok=" << (h.valid && h.payload_len <= kMaxAppSize && crc16(&flash[0x2A00], h.payload_len) == h.payload_crc)
                  << " bootloader_intact=" << (flash[0x100] == 0xB0 && flash[0xFC00] == 0xB1) << "\n";
    }
    void handle(const std::uint8_t* p) {
        std::array<std::uint8_t, 64> c{}; std::memcpy(c.data(), p, 64); c[6] = c[7] = 0;
        reply.fill(0); reply[0] = p[0]; reply[1] = p[1];
        bool ok = crc16(c.data(), 64) == read_le16(p + 6); const std::uint8_t* d = p + 8;
        if (p[0] == 3) { mode = p[1] == 2 ? "boot" : "app"; return; }
        if (p[0] == 1) {
            const std::size_t at = p[1] == 5 ? 0x2800 : p[1] == 6 ? 0x2820 : p[1] == 8 ? 0x2900 : 0;
            if (at) std::memcpy(&reply[8], &flash[at], p[1] == 5 ? 32 : p[1] == 6 ? 56 : 8); else ok = false;
        } else if (p[0] == 2 && mode == "boot" && ok) {
            ++writes; const std::string f = env("SIM_FAIL_AT");
            if (!f.empty() && writes == std::atoi(f.c_str())) throw std::runtime_error("cable unplugged (simulated)");
            if (p[1] == 1) { ok = verify_header(d, 32).valid; if (ok) { std::memset(&flash[0x2800], 0xFF, 0xFC00 - 0x2800); ++erases; std::memcpy(&flash[0x2800], d, 32); } }
            else if (p[1] == 2) { std::size_t a = 0x2A00 + p[2] + (p[3] << 8) + (p[4] << 16); ok = erases && a + p[5] <= 0xFC00; if (ok) std::memcpy(&flash[a], d, p[5]);
                if (env("SIM_CORRUPT") == "1" && writes == 5) flash[a] ^= 1; }
            else if (p[1] == 3) { const auto h = verify_header(&flash[0x2800], 32); ok = h.valid && crc16(&flash[0x2A00], h.payload_len) == h.payload_crc; if (ok) std::memcpy(&flash[0x2820], d, 56); }
            else if (p[1] == 5) std::memcpy(&flash[0x2900], d, 8); else ok = false;
        } else ok = false;
        reply[2] = ok; write_le16(&reply[6], crc16(reply.data(), 64));
    }
} sim;
HidDeviceInfo info(std::uint16_t pid) { HidDeviceInfo i; i.path = "sim"; i.vid = 0x1EA7; i.pid = pid; i.usage_page = 0xFF00; i.input_length = i.output_length = 65; return i; }
std::uint16_t pid() { return sim.mode == "boot" ? 0x0905 : 0x0907; }
struct Dev : HidDevice {
    HidDeviceInfo inspect() const override { return info(pid()); }
    std::size_t write(const std::uint8_t* d, std::size_t n, std::uint32_t) override { sim.handle(d + 1); return n; }
    std::vector<std::uint8_t> read(std::size_t, std::uint32_t) override { std::vector<std::uint8_t> v(65, 0); std::memcpy(&v[1], sim.reply.data(), 64); return v; }
};
}
namespace sk61 {
std::vector<HidDeviceInfo> enumerate_hid(std::uint16_t v, std::uint16_t p) { if (v == 0x1EA7 && p == pid()) return {info(p)}; return {}; }
std::unique_ptr<HidDevice> open_hid_rw(const std::string&) { return std::make_unique<Dev>(); }
}
