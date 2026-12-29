// Минимальный PNG-писатель (несжатые deflate-блоки) для headless-тестов.
#include "core.h"
#include <cstdint>

namespace bv {

static uint32_t crcTable[256];
static bool crcInit = false;
static uint32_t crc32(const uint8_t* data, size_t len) {
    if (!crcInit) {
        for (uint32_t n = 0; n < 256; n++) {
            uint32_t c = n;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            crcTable[n] = c;
        }
        crcInit = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) c = crcTable[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void savePng(const std::string& path, int w, int h, const uint8_t* rgba) {
    // raw scanlines с фильтром 0
    std::vector<uint8_t> raw;
    raw.reserve((size_t)(w * 4 + 1) * h);
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), rgba + (size_t)y * w * 4, rgba + ((size_t)y + 1) * w * 4);
    }
    // deflate store
    std::vector<uint8_t> z;
    size_t i = 0;
    while (i < raw.size()) {
        size_t chunk = std::min<size_t>(65535, raw.size() - i);
        z.push_back(i + chunk >= raw.size() ? 1 : 0);
        z.push_back(chunk & 0xFF); z.push_back(chunk >> 8);
        z.push_back(~z[z.size() - 2]); z.push_back(~z[z.size() - 1]);
        z.insert(z.end(), raw.begin() + i, raw.begin() + i + chunk);
        i += chunk;
    }
    auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
        std::vector<uint8_t> out;
        uint32_t len = (uint32_t)data.size();
        out.insert(out.end(), (uint8_t*)&len, (uint8_t*)&len + 4);
        std::vector<uint8_t> td(data);
        td.insert(td.begin(), type, type + 4);
        out.insert(out.end(), td.begin(), td.end());
        uint32_t c = crc32(td.data(), td.size());
        out.insert(out.end(), (uint8_t*)&c, (uint8_t*)&c + 4);
        return out;
    };
    std::vector<uint8_t> png = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    std::vector<uint8_t> ihdr(13);
    uint32_t wv = (uint32_t)w, hv = (uint32_t)h;
    memcpy(&ihdr[0], &wv, 4); memcpy(&ihdr[4], &hv, 4);
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    auto ih = chunk("IHDR", ihdr);
    png.insert(png.end(), ih.begin(), ih.end());
    auto id = chunk("IDAT", z);
    png.insert(png.end(), id.begin(), id.end());
    auto ie = chunk("IEND", {});
    png.insert(png.end(), ie.begin(), ie.end());
    saveFile(path, png.data(), png.size());
}

}  // namespace bv
