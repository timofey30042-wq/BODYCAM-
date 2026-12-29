// BODYCAM ULTRA — аудио: собственный софт-микшер (44.1 кГц, стерео),
// 3D-позиционирование (затухание, панорама, затенение головы),
// низкочастотный фильтр перекрытия (raycast), реверберация Шрёдера,
// поверхностные шаги, эмбиент. Вывод: waveOut (Windows) / WAV-рендер (тест).
#pragma once
#include "core.h"
#include "assets.h"

namespace bv {

struct Voice {
    const int16_t* pcm = nullptr;
    uint32_t frames = 0;
    uint32_t cursor = 0;
    float volume = 1;
    float pitch = 1;
    bool loop = false;
    bool active = true;
    // 3D
    Vec3 pos; bool positional = false;
    float cutoff = 20000;          // Гц (перекрытие)
    float cutoffState = 0;
    float wet = 0;                 // доля реверберации
    int priority = 0;
};

class AudioEngine {
public:
    bool init();
    void shutdown();
    void setListener(Vec3 pos, Vec3 fwd, Vec3 right);
    // играет вариант звука (ключ, если несколько — случайный)
    void play(const std::string& key, float volume = 1, float pitchJitter = 0.06f, float wet = 0.2f);
    void playAt(const std::string& key, Vec3 pos, float volume = 1, float occlusionDist = -1, float wet = 0.5f);
    void playLoop(const std::string& key, float volume);
    void stopLoops();
    void setRoom(float sizeHint) { roomSize_ = sizeHint; }   // средний пробег луча, м
    // шаги по поверхности
    void footstep(uint8_t surface, float intensity);
    // оффлайн-микс (для тестов): N секунд текущих голосов -> WAV
    void renderOffline(const std::string& path, float seconds);
    // вызывается звуковым потоком
    void mix(float* out, uint32_t frames);
    size_t activeVoices() const { return voices_.size(); }

    // обратный вызов перекрытия: расстояние стены (движок ставит через физику)
    void setOcclusionFn(float (*fn)(Vec3 from, Vec3 to)) { occlusionFn_ = fn; }

private:
    std::vector<Voice> voices_;
    std::mutex mu_;
    Vec3 listenerPos_, listenerFwd_, listenerRight_;
    float roomSize_ = 8;
    float (*occlusionFn_)(Vec3, Vec3) = nullptr;
    // реверб: линии задержки
    struct Comb { std::vector<float> buf; uint32_t pos = 0; float feedback = 0.82f; float damp = 0.2f; float dampState = 0; };
    struct Allpass { std::vector<float> buf; uint32_t pos = 0; float feedback = 0.5f; };
    Comb combs_[2][4]; Allpass allpasses_[2][2];
    void initReverb();
    float reverbL_ = 0, reverbR_ = 0;
    float reverbProcess(float in, int ch);
    // огибающие для циклов
    float ambientGain_ = 0;
#ifdef _WIN32
    void* waveOut_ = nullptr;
    std::thread thread_;
    bool running_ = false;
#endif
};

extern AudioEngine g_audio;

}  // namespace bv
