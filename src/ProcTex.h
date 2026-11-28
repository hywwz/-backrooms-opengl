#ifndef PROCTEX_H
#define PROCTEX_H

#include <glad/glad.h>
#include <cstdint>
#include <cmath>
#include <vector>

// 运行时算法生成纹理：哈希随机 + 值噪声 + 周期条纹，无任何外部图片
namespace proctex {

    inline float hash2(int x, int y) {
        uint32_t h = (uint32_t)(x * 374761393 + y * 668265263);
        h = (h ^ (h >> 13)) * 1274126177u;
        return ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
    }

    inline float smooth(float t) { return t * t * (3 - 2 * t); }

    inline float vnoise(float x, float y) {
        int ix = (int)std::floor(x), iy = (int)std::floor(y);
        float fx = smooth(x - ix), fy = smooth(y - iy);
        float a = hash2(ix, iy), b = hash2(ix + 1, iy);
        float c = hash2(ix, iy + 1), d = hash2(ix + 1, iy + 1);
        return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
    }

    inline float fbm(float x, float y) {
        return 0.55f * vnoise(x, y) + 0.3f * vnoise(x * 2.1f, y * 2.1f) + 0.15f * vnoise(x * 4.3f, y * 4.3f);
    }

    inline float sstep(float a, float b, float x) {
        float t = std::fmin(1.0f, std::fmax(0.0f, (x - a) / (b - a)));
        return t * t * (3 - 2 * t);
    }

    const int SZ = 256;

    inline GLuint upload(const std::vector<unsigned char>& rgb) {
        GLuint tex;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, SZ, SZ, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        return tex;
    }

    // 泛黄墙纸：竖向条纹 + 噪声污渍 + 霉斑
    inline GLuint wallpaper() {
        std::vector<unsigned char> px(SZ * SZ * 3);
        for (int y = 0; y < SZ; y++)
            for (int x = 0; x < SZ; x++) {
                float stripe = (x % 32 < 2) ? 0.88f : 1.0f;
                stripe *= 1.0f + 0.03f * std::sin(x * 6.28318f / 64.0f);
                float n = 0.88f + 0.24f * fbm(x / 38.0f, y / 38.0f);
                float stain = sstep(0.66f, 0.82f, fbm(x / 85.0f + 7.3f, y / 85.0f + 3.1f));
                float r = 0.78f * stripe * n, g = 0.70f * stripe * n, b = 0.45f * stripe * n;
                r = r * (1 - stain * 0.38f) + 0.40f * stain * 0.38f;
                g = g * (1 - stain * 0.38f) + 0.39f * stain * 0.38f;
                b = b * (1 - stain * 0.38f) + 0.27f * stain * 0.38f;
                int i = (y * SZ + x) * 3;
                px[i] = (unsigned char)(r * 255); px[i + 1] = (unsigned char)(g * 255); px[i + 2] = (unsigned char)(b * 255);
            }
        return upload(px);
    }

    // 潮湿地毯：高频颗粒 + 深色水渍
    inline GLuint carpet() {
        std::vector<unsigned char> px(SZ * SZ * 3);
        for (int y = 0; y < SZ; y++)
            for (int x = 0; x < SZ; x++) {
                float grain = 0.80f + 0.40f * fbm(x / 5.0f, y / 5.0f);
                float damp = sstep(0.64f, 0.80f, fbm(x / 70.0f + 11.7f, y / 70.0f + 5.2f));
                float r = 0.60f * grain, g = 0.53f * grain, b = 0.34f * grain;
                float k = 1 - damp * 0.38f;
                int i = (y * SZ + x) * 3;
                px[i] = (unsigned char)(r * k * 255); px[i + 1] = (unsigned char)(g * k * 255); px[i + 2] = (unsigned char)(b * k * 255);
            }
        return upload(px);
    }

    // 天花板吊顶：方格板缝 + 轻微噪声
    inline GLuint ceiling() {
        std::vector<unsigned char> px(SZ * SZ * 3);
        for (int y = 0; y < SZ; y++)
            for (int x = 0; x < SZ; x++) {
                float seam = (x % 64 < 2 || y % 64 < 2) ? 0.68f : 1.0f;
                float n = 0.93f + 0.14f * fbm(x / 30.0f + 2.0f, y / 30.0f + 9.0f);
                float v = seam * n;
                int i = (y * SZ + x) * 3;
                px[i] = (unsigned char)(0.80f * v * 255); px[i + 1] = (unsigned char)(0.78f * v * 255); px[i + 2] = (unsigned char)(0.70f * v * 255);
            }
        return upload(px);
    }

    // 荧光灯板：亮底 + 扩散格栅
    inline GLuint panel() {
        std::vector<unsigned char> px(SZ * SZ * 3);
        for (int y = 0; y < SZ; y++)
            for (int x = 0; x < SZ; x++) {
                float grid = (x % 16 < 1 || y % 16 < 1) ? 0.90f : 1.0f;
                float n = 0.96f + 0.08f * vnoise(x / 12.0f, y / 12.0f);
                float v = grid * n;
                int i = (y * SZ + x) * 3;
                px[i] = (unsigned char)(std::fmin(1.0f, v) * 255);
                px[i + 1] = (unsigned char)(std::fmin(1.0f, v * 0.99f) * 255);
                px[i + 2] = (unsigned char)(std::fmin(1.0f, v * 0.88f) * 255);
            }
        return upload(px);
    }

    // 深色木（椅子）
    inline GLuint darkwood() {
        std::vector<unsigned char> px(SZ * SZ * 3);
        for (int y = 0; y < SZ; y++)
            for (int x = 0; x < SZ; x++) {
                float grain = 0.85f + 0.3f * vnoise(x / 8.0f, y / 40.0f);
                float line = 1.0f + 0.08f * std::sin(y * 6.28318f / 24.0f + vnoise(x / 20.0f, y / 20.0f) * 3.0f);
                float v = grain * line;
                int i = (y * SZ + x) * 3;
                px[i] = (unsigned char)(0.26f * v * 255); px[i + 1] = (unsigned char)(0.20f * v * 255); px[i + 2] = (unsigned char)(0.15f * v * 255);
            }
        return upload(px);
    }
}

#endif