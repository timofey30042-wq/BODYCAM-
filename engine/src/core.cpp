#include "core.h"
#include <cstdarg>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <atomic>

namespace bv {

static inline float ihash(int n) { n = (n << 13) ^ n; n = (n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff; return n / 1073741824.f - 1.f; }
float noise1(float x) { int i = (int)floorf(x); float f = x - i; float u = f * f * (3 - 2 * f); return lerpf(ihash(i), ihash(i + 1), u); }
float hash11(float p) { return fractf(p * .1031f) * 43758.5453f; }
static inline Vec3 fractv(const Vec3& v) { return { v.x - floorf(v.x), v.y - floorf(v.y), v.z - floorf(v.z) }; }
float noise3(const Vec3& x) {
    Vec3 p = { floorf(x.x), floorf(x.y), floorf(x.z) }, f = fractv(x); f = { f.x * f.x * (3 - 2 * f.x), f.y * f.y * (3 - 2 * f.y), f.z * f.z * (3 - 2 * f.z) };
    int n = (int)p.x + 57 * (int)p.y + 113 * (int)p.z;
    auto h = [&](int a) { return ihash(n + a); };
    return lerpf(lerpf(lerpf(h(0), h(1), f.x), lerpf(h(57), h(58), f.x), f.y), lerpf(lerpf(h(113), h(114), f.x), lerpf(h(170), h(171), f.x), f.y), f.z);
}
float fbm3(const Vec3& p, int oct) { float a = .5f, s = 0; Vec3 q = p; for (int i = 0; i < oct; i++) { s += a * noise3(q); q = q * 2.03f + Vec3(1.7f, 9.2f, 3.1f); a *= .5f; } return s; }

Arena* g_frameArena = nullptr;
std::string g_appDir;

void logMsg(LogLevel l, const char* fmt, ...) {
    static std::mutex m; char buf[2048]; va_list a; va_start(a, fmt); vsnprintf(buf, sizeof buf, fmt, a); va_end(a);
    const char* tag = l == LogLevel::Error ? "ERR " : l == LogLevel::Warn ? "WRN " : "    ";
    { std::lock_guard<std::mutex> g(m); fprintf(stderr, "%s%s\n", tag, buf); }
    if (l == LogLevel::Error) { std::ofstream f(g_appDir + "/bodycam.log", std::ios::app); f << tag << buf << "\n"; }
}

std::string loadFile(const std::string& path, bool* ok) {
    std::ifstream f(path, std::ios::binary); if (!f) { if (ok) *ok = false; return {}; }
    std::stringstream ss; ss << f.rdbuf(); if (ok) *ok = true; return ss.str();
}
bool saveFile(const std::string& path, const void* data, size_t size) { std::ofstream f(path, std::ios::binary | std::ios::trunc); if (!f) return false; f.write((const char*)data, (std::streamsize)size); return (bool)f; }
std::string appDir() { return g_appDir; }
double timeNow() { using namespace std::chrono; return duration<double>(steady_clock::now().time_since_epoch()).count(); }

JobSystem g_jobs;
void parallelFor(int count, int grain, const std::function<void(int, int)>& body) {
    if (count <= 0) return; int n = (count + grain - 1) / grain; if (n == 1) { body(0, count); return; }
    std::atomic<int> next{ 0 };
    int threads = std::min(n, (int)g_jobs.workers.size());
    if (threads <= 1) { for (int i = 0; i < n; i++) { int b = i * grain; body(b, std::min(count, b + grain)); } return; }
    std::atomic<int> done{ 0 }; std::mutex mu; std::condition_variable cv;
    for (int t = 0; t < threads; t++) g_jobs.submit([&next, &body, &done, &cv, &mu, count, grain, n, threads]() {
        int i; while ((i = next.fetch_add(1)) < n) { int b = i * grain; body(b, std::min(count, b + grain)); }
        if (++done == threads) { std::lock_guard<std::mutex> l(mu); cv.notify_all(); } });
    std::unique_lock<std::mutex> l(mu); cv.wait(l, [&] { return done == threads; });
}
}  // namespace bv
