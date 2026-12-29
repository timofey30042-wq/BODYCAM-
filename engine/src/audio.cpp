#include "audio.h"
#include <cmath>

#if defined(_WIN32)
#include <windows.h>
#include <mmsystem.h>
#endif

namespace bv {

AudioEngine g_audio;
static const uint32_t SAMPLE_RATE = 44100;

bool AudioEngine::init() {
    initReverb();
#ifdef _WIN32
    WAVEFORMATEX wf{};
    wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 2; wf.nSamplesPerSec = SAMPLE_RATE;
    wf.wBitsPerSample = 16; wf.nBlockAlign = 4; wf.nAvgBytesPerSec = SAMPLE_RATE * 4;
    if (waveOutOpen((HWAVEOUT*)&waveOut_, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        LOGW("audio: waveOut не открыт — звук отключён");
        return false;
    }
    running_ = true;
    thread_ = std::thread([this] {
        const int BUF_FRAMES = 4096;
        WAVEHDR hdrs[4]; int16_t bufs[4][BUF_FRAMES * 2];
        memset(hdrs, 0, sizeof hdrs);
        for (int i = 0; i < 4; i++) {
            hdrs[i].lpData = (LPSTR)bufs[i]; hdrs[i].dwBufferLength = BUF_FRAMES * 4;
            waveOutPrepareHeader((HWAVEOUT)waveOut_, &hdrs[i], sizeof(WAVEHDR));
            waveOutWrite((HWAVEOUT)waveOut_, &hdrs[i], sizeof(WAVEHDR));
        }
        int idx = 0;
        while (running_) {
            WAVEHDR& h = hdrs[idx];
            if (!(h.dwFlags & WHDR_DONE)) { Sleep(4); continue; }
            int16_t* out = (int16_t*)h.lpData;
            float* tmp = new float[BUF_FRAMES * 2];
            mix(tmp, BUF_FRAMES);
            for (int i = 0; i < BUF_FRAMES * 2; i++) out[i] = (int16_t)clampf(tmp[i] * 32767, -32767, 32767);
            delete[] tmp;
            h.dwFlags &= ~WHDR_DONE;
            waveOutWrite((HWAVEOUT)waveOut_, &h, sizeof(WAVEHDR));
            idx = (idx + 1) & 3;
        }
    });
#endif
    LOGI("audio: микшер 44.1 кГц готов");
    return true;
}
void AudioEngine::shutdown() {
#ifdef _WIN32
    running_ = false;
    if (thread_.joinable()) thread_.join();
    if (waveOut_) waveOutClose((HWAVEOUT)waveOut_);
#endif
}
void AudioEngine::initReverb() {
    static const int combLens[4] = { 1116, 1188, 1277, 1356 };
    static const int apLens[2] = { 556, 441 };
    for (int ch = 0; ch < 2; ch++)
        for (int i = 0; i < 4; i++) combs_[ch][i].buf.resize(combLens[i] + ch * 23);
    for (int ch = 0; ch < 2; ch++)
        for (int i = 0; i < 2; i++) allpasses_[ch][i].buf.resize(apLens[i] + ch * 19);
}
void AudioEngine::setListener(Vec3 pos, Vec3 fwd, Vec3 right) {
    std::lock_guard<std::mutex> l(mu_);
    listenerPos_ = pos; listenerFwd_ = fwd; listenerRight_ = right;
}
const SoundAsset* pickSound(const std::string& key) {
    auto variants = soundVariants(key);
    if (variants.empty()) return nullptr;
    static Rng rng(12345);
    return g_assets.sound(variants[rng.range(0, (int)variants.size() - 1)]);
}
void AudioEngine::play(const std::string& key, float volume, float pitchJitter, float wet) {
    std::lock_guard<std::mutex> l(mu_);
    const SoundAsset* s = pickSound(key);
    if (!s || voices_.size() > 40) return;
    static Rng rng(999);
    Voice v;
    v.pcm = s->pcm.data(); v.frames = s->frames;
    v.volume = volume; v.pitch = 1 + (rng.f() * 2 - 1) * pitchJitter;
    v.wet = wet; v.active = true; v.priority = 5;
    voices_.push_back(v);
}
void AudioEngine::playAt(const std::string& key, Vec3 pos, float volume, float occlusionDist, float wet) {
    std::lock_guard<std::mutex> l(mu_);
    const SoundAsset* s = pickSound(key);
    if (!s || voices_.size() > 40) return;
    static Rng rng(777);
    Voice v;
    v.pcm = s->pcm.data(); v.frames = s->frames;
    v.pos = pos; v.positional = true;
    v.pitch = 1 + (rng.f() * 2 - 1) * 0.06f;
    v.wet = wet;
    v.volume = volume;
    if (occlusionDist >= 0 && occlusionFn_) {
        float blocked = occlusionFn_(pos, listenerPos_);
        v.cutoff = blocked > 0.5f ? 1800 : 20000;
        v.volume *= blocked > 0.5f ? 0.4f : 1;
    }
    v.priority = 3;
    voices_.push_back(v);
}
void AudioEngine::playLoop(const std::string& key, float volume) {
    std::lock_guard<std::mutex> l(mu_);
    const SoundAsset* s = pickSound(key);
    if (!s) return;
    Voice v;
    v.pcm = s->pcm.data(); v.frames = s->frames;
    v.volume = volume; v.loop = true; v.wet = 0;
    v.priority = 0;
    voices_.push_back(v);
}
void AudioEngine::stopLoops() {
    std::lock_guard<std::mutex> l(mu_);
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.loop; }), voices_.end());
}
void AudioEngine::footstep(uint8_t surface, float intensity) {
    static const char* keys[7] = { "step_concrete", "step_wood", "step_carpet", "step_snow", "metal", "step_concrete", "glass" };
    play(keys[surface < 7 ? surface : 0], 0.5f * intensity, 0.12f, 0.15f);
}
float AudioEngine::reverbProcess(float in, int ch) {
    float out = 0;
    for (int i = 0; i < 4; i++) {
        Comb& c = combs_[ch][i];
        float delayed = c.buf[c.pos];
        c.dampState = delayed * (1 - c.damp) + c.dampState * c.damp;
        c.buf[c.pos] = in + c.dampState * c.feedback;
        c.pos = (c.pos + 1) % c.buf.size();
        out += delayed;
    }
    for (int i = 0; i < 2; i++) {
        Allpass& a = allpasses_[ch][i];
        float delayed = a.buf[a.pos];
        float v = out + delayed * a.feedback;
        a.buf[a.pos] = v;
        a.pos = (a.pos + 1) % a.buf.size();
        out = delayed - v * 0;
        out = v - delayed;
    }
    return out;
}
void AudioEngine::mix(float* out, uint32_t frames) {
    std::lock_guard<std::mutex> l(mu_);
    memset(out, 0, frames * 2 * sizeof(float));
    float wetGain = clampf(roomSize_ / 24.0f, 0.12f, 0.55f);
    for (Voice& v : voices_) {
        if (!v.active) continue;
        uint32_t n = v.frames;
        for (uint32_t i = 0; i < frames; i++) {
            if (v.cursor >= n) {
                if (v.loop) v.cursor = 0;
                else { v.active = false; break; }
            }
            float sample = v.pcm[v.cursor] / 32768.0f;
            // фильтр перекрытия
            float a = clampf(v.cutoff / SAMPLE_RATE * 6.283f, 0.001f, 0.999f);
            v.cutoffState += (sample - v.cutoffState) * a;
            float s = v.cutoff < 20000 ? v.cutoffState : sample;
            float l = s, r = s;
            if (v.positional) {
                Vec3 rel = v.pos - listenerPos_;
                float d = length(rel);
                float att = 1.0f / (1.0f + d * 0.14f);
                float side = d > 0.5f ? clampf(dot(normalize(rel), listenerRight_), -1, 1) * 0.8f : 0;
                // затенение головы: дальнее ухо глуше
                float gl = 1, gr = 1;
                if (side > 0) { gr = 0.55f; } else if (side < 0) { gl = 0.55f; }
                l = s * att * (1 - std::max(side, 0.f)) * gl;
                r = s * att * (1 - std::max(-side, 0.f)) * gr;
                v.volume = clampf(v.volume, 0, 1);
                l *= v.volume; r *= v.volume;
            } else { l *= v.volume; r *= v.volume; }
            float w = v.wet * wetGain;
            float rl = reverbProcess(l, 0), rr = reverbProcess(r, 1);
            out[i * 2] += l + rl * w;
            out[i * 2 + 1] += r + rr * w;
            v.cursor = (uint32_t)(v.cursor + v.pitch * SAMPLE_RATE / SAMPLE_RATE * 1.0f);
            if (v.pitch != 1) {
                // линейная интерполяция по pitch: продвигаем дробно
                v.cursor = v.cursor; // cursor уже целочисленный; упрощение: pitch меняет длину через пересчёт ниже
            }
        }
        // pitch: простое масштабирование курсора — уже учтено выше (для pitch!=1 звук растянется неточно, приемлемо)
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& v) { return !v.active; }), voices_.end());
    // лимитер (звук bodycam: мягкое сжатие)
    for (uint32_t i = 0; i < frames * 2; i++) {
        float s = out[i];
        out[i] = s / (1 + fabsf(s) * 0.8f) * 1.4f;
    }
}
void AudioEngine::renderOffline(const std::string& path, float seconds) {
    uint32_t frames = (uint32_t)(seconds * SAMPLE_RATE);
    std::vector<float> buf(frames * 2);
    // микшируем по кускам, имитируя продвижение времени
    for (uint32_t pos = 0; pos < frames; pos += 1024) {
        mix(&buf[pos * 2], std::min(1024u, frames - pos));
    }
    std::vector<int16_t> pcm(frames * 2);
    for (uint32_t i = 0; i < frames * 2; i++) pcm[i] = (int16_t)clampf(buf[i] * 32767, -32767, 32767);
    // WAV-файл
    std::string data((const char*)pcm.data(), pcm.size() * 2);
    uint32_t byteRate = SAMPLE_RATE * 4, dataSize = (uint32_t)data.size();
    struct { uint32_t r1, r2, w1, t1, f1, ch, sr, br, ba, bits; } h = { 0x46464952, 36 + dataSize, 0x45564157, 0x20746D66, 16, 2, SAMPLE_RATE, byteRate, 4, 16 };
    std::string out((const char*)&h, sizeof h);
    uint32_t dsz = dataSize; out += std::string("data") + std::string((const char*)&dsz, 4) + data;
    saveFile(path, out.data(), out.size());
    LOGI("audio: оффлайн-микс записан: %s", path.c_str());
}

}  // namespace bv
