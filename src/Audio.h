#ifndef AUDIO_H
#define AUDIO_H

#include <windows.h>
#include <mmsystem.h>
#include <atomic>
#include <thread>
#include <cmath>
#include <cstdint>
#include <random>

// 运行时合成音频（waveOut 流式），不加载任何外部音频文件
class Audio {
public:
    static const int SR = 22050, NS = 2205, NB = 6;

    bool start() {
        WAVEFORMATEX fmt{};
        fmt.wFormatTag = WAVE_FORMAT_PCM;
        fmt.nChannels = 1;
        fmt.nSamplesPerSec = SR;
        fmt.wBitsPerSample = 16;
        fmt.nBlockAlign = 2;
        fmt.nAvgBytesPerSec = SR * 2;
        evt = CreateEventA(nullptr, FALSE, FALSE, nullptr);
        if (!evt) return false;
        if (waveOutOpen(&ho, WAVE_MAPPER, &fmt, (DWORD_PTR)evt, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            CloseHandle(evt); evt = nullptr;
            return false;
        }
        for (int i = 0; i < NB; i++) {
            hdr[i] = {};
            hdr[i].lpData = (LPSTR)buf[i];
            hdr[i].dwBufferLength = sizeof(buf[i]);
            waveOutPrepareHeader(ho, &hdr[i], sizeof(hdr[i]));
            fill(buf[i], NS);
            waveOutWrite(ho, &hdr[i], sizeof(hdr[i]));
        }
        running = true;
        th = std::thread([this] { loop(); });
        return true;
    }

    void stop() {
        if (!evt) return;
        running = false;
        waveOutReset(ho);
        if (th.joinable()) th.join();
        for (int i = 0; i < NB; i++) waveOutUnprepareHeader(ho, &hdr[i], sizeof(hdr[i]));
        waveOutClose(ho);
        CloseHandle(evt);
        evt = nullptr;
    }

    void setHum(float g) { hum.store(g, std::memory_order_relaxed); }
    void setMute(bool m) { mute.store(m, std::memory_order_relaxed); }
    void step(float loud) {
        stepLoud.store(loud, std::memory_order_relaxed);
        steps.fetch_add(1, std::memory_order_relaxed);
    }

private:
    void loop() {
        while (running) {
            WaitForSingleObject(evt, INFINITE);
            if (!running) break;
            for (int i = 0; i < NB; i++)
                if (hdr[i].dwFlags & WHDR_DONE) {
                    fill(buf[i], NS);
                    waveOutWrite(ho, &hdr[i], sizeof(hdr[i]));
                }
        }
    }

    struct StepVoice { float age = 1e9f, loud = 0, s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, k = 1; };

    void fill(int16_t* out, int n) {
        std::uniform_real_distribution<float> u(-1.0f, 1.0f);
        unsigned sc = steps.load(std::memory_order_relaxed);
        while (doneSteps != sc) {
            doneSteps++;
            for (auto& v : voices)
                if (v.age > 0.3f) {
                    v.age = 0; v.loud = stepLoud.load(std::memory_order_relaxed);
                    v.s0 = v.s1 = v.s2 = v.s3 = v.s4 = 0;
                    v.k = 0.85f + (u(rng) * 0.5f + 0.5f) * 0.3f;
                    break;
                }
        }
        float hg = hum.load(std::memory_order_relaxed);
        bool muted = mute.load(std::memory_order_relaxed);
        for (int s = 0; s < n; s++) {
            float dt = 1.0f / SR;
            t += dt;
            // 灯管嗡嗡：100Hz 基频 + 谐波，幅度跟着闪烁灯增益走
            float sig = (std::sin(6.28318f * 100 * t) + 0.35f * std::sin(6.28318f * 200 * t)
                + 0.12f * std::sin(6.28318f * 300 * t))
                * 0.020f * (0.65f + 0.35f * hg) * (0.9f + 0.1f * std::sin(6.28318f * 6.3f * t));
            // 楼体风噪：一阶低通白噪 + 极慢起伏
            droneLp += 0.025f * (u(rng) - droneLp);
            sig += droneLp * 0.055f * (0.75f + 0.25f * std::sin(6.28318f * 0.05f * t));
            // 脚步：落地轻击 + 低频体感 + 稍晚的擦地尾音，全噪声、无音高无共振峰
            for (auto& v : voices) {
                if (v.age > 0.35f) continue;
                v.age += dt;
                float w = u(rng);
                v.s0 += 0.04f * v.k * (w - v.s0);
                v.s1 += 0.30f * v.k * (w - v.s1);
                v.s2 += 0.30f * v.k * (v.s1 - v.s2);
                v.s3 += 0.15f * v.k * (w - v.s3);
                v.s4 += 0.15f * v.k * (v.s3 - v.s4);
                float envTap = (1.0f - std::exp(-v.age * 700.0f)) * std::exp(-v.age * 42.0f);
                float envBody = (1.0f - std::exp(-v.age * 500.0f)) * std::exp(-v.age * 35.0f);
                float ts = v.age - 0.03f;
                float envScuff = ts > 0 ? (1.0f - std::exp(-ts * 180.0f)) * std::exp(-ts * 18.0f) : 0.0f;
                sig += v.loud * (v.s2 * 0.32f * envTap + v.s0 * 0.35f * envBody + v.s4 * 0.18f * envScuff);
            }
            if (muted) sig = 0;
            sig = std::fmax(-0.95f, std::fmin(0.95f, sig));
            out[s] = (int16_t)(sig * 32767);
        }
    }

    HWAVEOUT ho = nullptr;
    HANDLE evt = nullptr;
    WAVEHDR hdr[NB]{};
    int16_t buf[NB][NS]{};
    std::thread th;
    std::atomic<bool> running{ false }, mute{ false };
    std::atomic<float> hum{ 1 }, stepLoud{ 0 };
    std::atomic<unsigned> steps{ 0 };
    unsigned doneSteps = 0;
    std::mt19937 rng{ 12345 };
    StepVoice voices[4];
    double t = 0;
    float droneLp = 0;
};

#endif