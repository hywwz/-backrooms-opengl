#include <glad/glad.h>
#include <GLFW/glfw3.h>
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <imm.h>
#endif
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <vector>
#include <string>
#include <cstdio>
#include <ctime>
#include <cmath>
#include <algorithm>

#include "Shader.h"
#include "Camera.h"
#include "Level.h"
#include "ProcTex.h"
#include "Audio.h"

static Camera* gCam = nullptr;
static bool gFirstMouse = true;
static float gLastX = 0, gLastY = 0;

void mouseCallback(GLFWwindow*, double xpos, double ypos) {
    if (gFirstMouse) { gLastX = (float)xpos; gLastY = (float)ypos; gFirstMouse = false; }
    float dx = (float)xpos - gLastX, dy = gLastY - (float)ypos;
    gLastX = (float)xpos; gLastY = (float)ypos;
    if (gCam) gCam->ProcessMouseMovement(dx, dy);
}

void framebufferCallback(GLFWwindow*, int w, int h) { glViewport(0, 0, w, h); }

// 24 位 BMP 截图
bool saveBMP(const char* path, int w, int h) {
    std::vector<unsigned char> px(w * h * 3);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    int stride = (w * 3 + 3) & ~3;
    std::vector<unsigned char> row(stride);
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    unsigned char hdr[54] = { 0 };
    hdr[0] = 'B'; hdr[1] = 'M';
    int size = 54 + stride * h;
    hdr[2] = size & 255; hdr[3] = (size >> 8) & 255; hdr[4] = (size >> 16) & 255; hdr[5] = (size >> 24) & 255;
    hdr[10] = 54; hdr[14] = 40;
    hdr[18] = w & 255; hdr[19] = (w >> 8) & 255;
    hdr[22] = h & 255; hdr[23] = (h >> 8) & 255;
    hdr[26] = 1; hdr[28] = 24;
    fwrite(hdr, 1, 54, f);
    for (int y = 0; y < h; y++) { // GL 自底向上，BMP 也自底向上
        for (int x = 0; x < w; x++) {
            int s = (y * w + x) * 3;
            row[x * 3] = px[s + 2]; row[x * 3 + 1] = px[s + 1]; row[x * 3 + 2] = px[s];
        }
        fwrite(row.data(), 1, stride, f);
    }
    fclose(f);
    return true;
}

float lightIntensityAt(const Light& L, float t) {
    float k = L.intensity;
    if (L.kind == 1) {
        // 轻微高频抖动 + 每 7 秒一次短暂变暗（局部、不闪屏）
        k *= 0.88f + 0.12f * std::sin(t * 43.0f) * std::sin(t * 29.7f);
        float ph = std::fmod(t, 7.0f);
        if (ph > 6.75f && ph < 6.95f) k *= 0.35f;
    } else if (L.kind == 2) {
        // 远处灯每 30 秒缓慢暗下去几秒再恢复
        float ph = std::fmod(t, 30.0f);
        if (ph > 20.0f && ph < 26.0f) {
            float u = (ph - 20.0f) / 6.0f;
            float dip = std::sin(u * 3.14159f);
            k *= 1.0f - 0.85f * dip;
        }
    }
    return k;
}

void setCameraLook(Camera& cam, const glm::vec3& pos, const glm::vec3& dir, float pitchDeg) {
    cam.Position = pos;
    glm::vec3 d = glm::normalize(dir);
    cam.Yaw = glm::degrees(std::atan2(d.z, d.x));
    cam.Pitch = pitchDeg;
    cam.ProcessMouseMovement(0, 0);
}

// 找一个能站人的朝向：指向相邻可走格
glm::vec3 faceOpen(const Level& lv, const glm::vec3& p) {
    int cx = (int)std::floor(p.x / CELL), cz = (int)std::floor(p.z / CELL);
    const int DX[4] = { 1, 0, -1, 0 }, DZ[4] = { 0, 1, 0, -1 };
    for (int i = 0; i < 4; i++) {
        int nx = cx + DX[i], nz = cz + DZ[i];
        if (nx >= 0 && nx < GRID && nz >= 0 && nz < GRID && lv.walkable[nx][nz])
            return glm::vec3(DX[i], 0, DZ[i]);
    }
    return glm::vec3(1, 0, 0);
}

int main(int argc, char** argv) {
    unsigned int seed = (unsigned int)time(nullptr);
    bool tour = false, nofog = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--seed" && i + 1 < argc) seed = (unsigned int)atoi(argv[++i]);
        if (a == "--tour") tour = true;
        if (a == "--nofog") nofog = true;
    }

    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(1280, 720, "Backrooms", nullptr, nullptr);
    if (!window) { std::cout << "window failed\n"; glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
#ifdef _WIN32
    // 中文输入法会把 WASD 当拼音拦截，解除本窗口的 IME 关联
    ImmAssociateContext(glfwGetWin32Window(window), NULL);
#endif
    glfwSetFramebufferSizeCallback(window, framebufferCallback);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) { std::cout << "glad failed\n"; return -1; }
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSwapInterval(1);

    Audio audio;
    bool sndOn = true, mPrev = false;
    if (!tour) {
        if (audio.start()) std::cout << "audio: procedural waveOut stream on\n";
        else { sndOn = false; std::cout << "audio: output device unavailable, running silent\n"; }
    }

    Shader sceneShader("shaders/scene.vert", "shaders/scene.frag");
    Shader mapShader("shaders/map.vert", "shaders/map.frag");
    Shader postShader("shaders/post.vert", "shaders/post.frag");

    // 后期 pass：全屏三角形
    GLuint postVao, postVbo;
    glGenVertexArrays(1, &postVao); glGenBuffers(1, &postVbo);
    glBindVertexArray(postVao);
    glBindBuffer(GL_ARRAY_BUFFER, postVbo);
    float postTri[] = { -1, -1, 3, -1, -1, 3 };
    glBufferData(GL_ARRAY_BUFFER, sizeof(postTri), postTri, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);

    // 场景先画进 FBO，再经后期 pass 输出到屏幕
    GLuint fbo, fboTex, fboDepth;
    int fboW = 0, fboH = 0;
    glGenFramebuffers(1, &fbo);
    glGenTextures(1, &fboTex);
    glGenRenderbuffers(1, &fboDepth);
    auto resizeFbo = [&](int w, int h) {
        if (w == fboW && h == fboH) return;
        fboW = w; fboH = h;
        glBindTexture(GL_TEXTURE_2D, fboTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindRenderbuffer(GL_RENDERBUFFER, fboDepth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTex, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, fboDepth);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    };

    Level level;
    level.generate(seed);
    std::cout << "seed = " << seed << ", lights = " << level.lights.size() << std::endl;

    GLuint tex[5] = { proctex::wallpaper(), proctex::carpet(), proctex::ceiling(), proctex::panel(), proctex::darkwood() };

    // 场景网格
    GLuint vao, vbo;
    glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, level.verts.size() * sizeof(Vertex), level.verts.data(), GL_STATIC_DRAW);
    GLsizei stride = sizeof(Vertex);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, uv));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, mat));
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, lightIdx));

    // 小地图静态部分：背景 + 可走格 + 灯位
    std::vector<float> mapVerts; // x,y,r,g,b
    auto mapQuad = [&](float x0, float y0, float x1, float y1, float r, float g, float b) {
        float q[6][5] = { {x0,y0,r,g,b},{x1,y0,r,g,b},{x1,y1,r,g,b},{x0,y0,r,g,b},{x1,y1,r,g,b},{x0,y1,r,g,b} };
        for (auto& v : q) for (int i = 0; i < 5; i++) mapVerts.push_back(v[i]);
    };
    mapQuad(-0.5f, -0.5f, GRID + 0.5f, GRID + 0.5f, 0.05f, 0.05f, 0.06f);
    for (int cx = 0; cx < GRID; cx++)
        for (int cz = 0; cz < GRID; cz++)
            if (level.walkable[cx][cz]) {
                float k = std::min(1.0f, 0.45f + 0.13f * (level.cellLevel[cx][cz] + 2));
                mapQuad(cx + 0.06f, cz + 0.06f, cx + 0.94f, cz + 0.94f, 0.78f * k, 0.70f * k, 0.46f * k);
            }
    for (auto& L : level.lights)
        mapQuad(L.pos.x / CELL - 0.1f, L.pos.z / CELL - 0.1f, L.pos.x / CELL + 0.1f, L.pos.z / CELL + 0.1f, 1.0f, 0.95f, 0.6f);
    GLuint mapVao, mapVbo;
    glGenVertexArrays(1, &mapVao); glGenBuffers(1, &mapVbo);
    glBindVertexArray(mapVao);
    glBindBuffer(GL_ARRAY_BUFFER, mapVbo);
    glBufferData(GL_ARRAY_BUFFER, mapVerts.size() * sizeof(float), mapVerts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(2 * sizeof(float)));
    // 玩家箭头（动态）
    GLuint arrowVao, arrowVbo;
    glGenVertexArrays(1, &arrowVao); glGenBuffers(1, &arrowVbo);
    glBindVertexArray(arrowVao);
    glBindBuffer(GL_ARRAY_BUFFER, arrowVbo);
    glBufferData(GL_ARRAY_BUFFER, 3 * 5 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(2 * sizeof(float)));

    Camera camera(level.startPos + glm::vec3(0, EYE_H, 0));
    gCam = &camera;
    setCameraLook(camera, level.startPos + glm::vec3(0, EYE_H, 0), level.startDir, 0);

    glEnable(GL_DEPTH_TEST);
    glClearColor(0.05f, 0.048f, 0.038f, 1.0f);

    // 巡览截图视点
    struct VP { glm::vec3 pos, dir; float pitch; float t; const char* name; };
    std::vector<VP> vps;
    {
        glm::vec3 eye(0, EYE_H, 0);
        vps.push_back({ level.startPos + eye, level.startDir, 0, 10.0f, "start_corridor" });
        glm::vec3 rampView = level.rampPos - level.rampDir * 2.5f + eye;
        if (!level.canStand(rampView.x, rampView.z)) rampView = level.rampPos + eye;
        vps.push_back({ rampView, level.rampDir, -4.0f, 12.0f, "ramp" });
        vps.push_back({ level.junctionPos + eye, faceOpen(level, level.junctionPos), 0, 14.0f, "junction" });
        glm::vec3 toChair = level.chairPos - level.roomPos; toChair.y = 0;
        glm::vec3 cf = glm::normalize(toChair);
        glm::vec3 cr(-cf.z, 0, cf.x);
        glm::vec3 chairView = level.roomPos + eye;
        for (const glm::vec3& off : { -cf * 2.6f, -cf * 2.2f + cr * 1.2f, -cf * 2.2f - cr * 1.2f, -cf * 1.6f }) {
            glm::vec3 cand = level.chairPos + off + eye;
            if (level.canStand(cand.x, cand.z)) { chairView = cand; break; }
        }
        vps.push_back({ chairView, glm::normalize(level.chairPos + glm::vec3(0, 0.45f, 0) - chairView), -18.0f, 16.0f, "chair_room" });
        if (level.flickerIdx >= 0) {
            glm::vec3 lp = level.lights[level.flickerIdx].pos;
            glm::vec3 fp(lp.x, 0, lp.z);
            glm::vec3 vd = faceOpen(level, fp);
            glm::vec3 vp = fp - vd * 1.8f + eye;
            if (!level.canStand(vp.x, vp.z)) vp = fp + eye;
            vps.push_back({ vp, glm::normalize(lp - vp), 18.0f, 6.85f, "flicker_light" });
        }
        vps.push_back({ level.longPos + eye, level.longDir, 0, 23.0f, "fog_corridor" });
        if (nofog) {
            vps.erase(vps.begin() + 1, vps.end());
            vps[0].name = "fog_off_compare";
        }
    }

    float lastFrame = 0, titleTimer = 0, fpsAccum = 0; int fpsCount = 0;
    bool fogOn = !nofog, fPrev = false;
    glm::vec2 vel(0); float bobPhase = 0; int prevStepIdx = 0;
    int shotIdx = 0, tourFrame = 0;
    float simTime = 10.0f;
    int vpIndex = 0;
    if (tour) {
        auto& v = vps[0];
        setCameraLook(camera, v.pos, v.dir, v.pitch);
        simTime = v.t;
    }

    while (!glfwWindowShouldClose(window)) {
        float now = (float)glfwGetTime();
        float dt = std::min(0.05f, now - lastFrame); lastFrame = now;
        if (!tour) simTime += dt;

        if (!tour) {
            glfwPollEvents();
            if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);
            bool fNow = glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS;
            if (fNow && !fPrev) fogOn = !fogOn;
            fPrev = fNow;
            bool mNow = glfwGetKey(window, GLFW_KEY_M) == GLFW_PRESS;
            if (mNow && !mPrev) { sndOn = !sndOn; audio.setMute(!sndOn); }
            mPrev = mNow;
            float speed = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) ? 4.2f : 2.5f;
            glm::vec3 fwd(camera.Front.x, 0, camera.Front.z);
            if (glm::length(fwd) > 1e-4f) fwd = glm::normalize(fwd);
            glm::vec3 right = camera.Right;
            glm::vec3 move(0);
            if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) move += fwd;
            if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) move -= fwd;
            if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) move += right;
            if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) move -= right;
            glm::vec2 targetVel(0);
            if (glm::length(move) > 1e-4f) {
                move = glm::normalize(move);
                targetVel = glm::vec2(move.x, move.z) * speed;
            }
            // 加减速平滑，松键后惯性滑停
            vel += (targetVel - vel) * std::min(1.0f, 10.0f * dt);
            level.tryMove(camera.Position, vel.x * dt, vel.y * dt);
            // 走路头部起伏 + 站立时轻微呼吸
            float moveAmt = std::min(1.0f, glm::length(vel) / 2.5f);
            bobPhase += glm::length(vel) * dt * 3.6f;
            float bobY = std::sin(bobPhase) * 0.035f * moveAmt + std::sin(simTime * 0.9f) * 0.008f;
            float targetY = level.floorAt(camera.Position.x, camera.Position.z) + EYE_H + bobY;
            camera.Position.y += (targetY - camera.Position.y) * std::min(1.0f, 12.0f * dt);
            // 步频半周期触发一次脚步
            int stepIdx = (int)std::floor(bobPhase / 3.14159f);
            if (stepIdx != prevStepIdx) {
                if (moveAmt > 0.15f) audio.step(moveAmt);
                prevStepIdx = stepIdx;
            }

            if (glfwGetKey(window, GLFW_KEY_F12) == GLFW_PRESS) {
                static float lastShot = -1;
                if (now - lastShot > 0.5f) {
                    lastShot = now;
                    char path[256];
                    snprintf(path, sizeof(path), "screenshots/shot_%u_%d.bmp", seed, shotIdx++);
                    int w, h; glfwGetFramebufferSize(window, &w, &h);
                    if (saveBMP(path, w, h)) std::cout << "saved " << path << std::endl;
                }
            }
        } else {
            glfwPollEvents();
            tourFrame++;
            if (tourFrame > 40) {
                char path[256];
                snprintf(path, sizeof(path), "screenshots/tour_%u_%s.bmp", seed, vps[vpIndex].name);
                int w, h; glfwGetFramebufferSize(window, &w, &h);
                saveBMP(path, w, h);
                std::cout << "saved " << path << std::endl;
                vpIndex++; tourFrame = 0;
                if (vpIndex >= (int)vps.size()) break;
                auto& v = vps[vpIndex];
                setCameraLook(camera, v.pos, v.dir, v.pitch);
                simTime = v.t;
            }
        }

        int w, h; glfwGetFramebufferSize(window, &w, &h);
        resizeFbo(w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, w, h);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // ---- 场景 ----
        sceneShader.use();
        glm::mat4 proj = glm::perspective(glm::radians(camera.Zoom), (float)w / h, 0.1f, 120.0f);
        sceneShader.setMat4("uProj", proj);
        sceneShader.setMat4("uView", camera.GetViewMatrix());
        sceneShader.setVec3("uViewPos", camera.Position);
        float fogDensity = fogOn ? 0.095f + 0.008f * std::sin(simTime * 0.15f) : 0.0f;
        sceneShader.setVec3("uFogColor", 0.19f, 0.17f, 0.11f);
        sceneShader.setFloat("uFogDensity", fogDensity);
        if (level.flickerIdx >= 0) {
            const Light& FL = level.lights[level.flickerIdx];
            audio.setHum(lightIntensityAt(FL, simTime) / FL.intensity);
        }
        for (int i = 0; i < 5; i++) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, tex[i]);
            sceneShader.setInt("uTex" + std::to_string(i), i);
        }
        // 取离相机最近的 8 盏灯
        std::vector<int> idx(level.lights.size());
        for (int i = 0; i < (int)idx.size(); i++) idx[i] = i;
        std::sort(idx.begin(), idx.end(), [&](int a, int b) {
            return glm::length(level.lights[a].pos - camera.Position) < glm::length(level.lights[b].pos - camera.Position);
        });
        int n = std::min(8, (int)idx.size());
        sceneShader.setInt("uNumLights", n);
        for (int i = 0; i < n; i++) {
            const Light& L = level.lights[idx[i]];
            sceneShader.setVec3("uLightPos[" + std::to_string(i) + "]", L.pos);
            sceneShader.setVec3("uLightColor[" + std::to_string(i) + "]", L.color);
            sceneShader.setFloat("uLightIntensity[" + std::to_string(i) + "]", lightIntensityAt(L, simTime));
        }
        for (int i = 0; i < (int)level.lights.size() && i < 32; i++) {
            const Light& L = level.lights[i];
            sceneShader.setFloat("uPanelGain[" + std::to_string(i) + "]", lightIntensityAt(L, simTime) / L.intensity);
        }
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)level.verts.size());

        // ---- 后期 pass：暗角 + 颗粒 + 色偏 ----
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, w, h);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_DEPTH_TEST);
        postShader.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, fboTex);
        postShader.setInt("uScene", 0);
        postShader.setFloat("uTime", simTime);
        postShader.setVec2("uRes", (float)w, (float)h);
        glBindVertexArray(postVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glEnable(GL_DEPTH_TEST);

        // ---- 右上角俯视小地图 ----
        int ms = 180, mx = w - ms - 12, my = h - ms - 12;
        glViewport(mx, my, ms, ms);
        glDisable(GL_DEPTH_TEST);
        mapShader.use();
        mapShader.setMat4("uProj", glm::ortho(-0.5f, GRID + 0.5f, -0.5f, GRID + 0.5f, -1.0f, 1.0f));
        glBindVertexArray(mapVao);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(mapVerts.size() / 5));
        // 玩家箭头
        float px = camera.Position.x / CELL, pz = camera.Position.z / CELL;
        float yr = glm::radians(camera.Yaw);
        glm::vec2 d(std::cos(yr), std::sin(yr)), pp(-d.y, d.x);
        glm::vec2 tip = glm::vec2(px, pz) + d * 0.5f;
        glm::vec2 b1 = glm::vec2(px, pz) - d * 0.28f + pp * 0.26f;
        glm::vec2 b2 = glm::vec2(px, pz) - d * 0.28f - pp * 0.26f;
        float arrow[3][5] = { {tip.x, tip.y, 1, 0.25f, 0.15f}, {b1.x, b1.y, 1, 0.25f, 0.15f}, {b2.x, b2.y, 1, 0.25f, 0.15f} };
        glBindVertexArray(arrowVao);
        glBindBuffer(GL_ARRAY_BUFFER, arrowVbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(arrow), arrow);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glEnable(GL_DEPTH_TEST);
        glViewport(0, 0, w, h);

        // ---- 标题栏 FPS + 坐标 ----
        fpsAccum += dt; fpsCount++;
        titleTimer += dt;
        if (titleTimer > 0.5f) {
            float fps = fpsCount / fpsAccum;
            char title[256];
            snprintf(title, sizeof(title), "Backrooms v3 | FPS: %.0f | pos(%.1f, %.1f, %.1f) | fog %s | snd %s | seed %u",
                fps, camera.Position.x, camera.Position.y, camera.Position.z, fogOn ? "ON" : "OFF", sndOn ? "ON" : "OFF", seed);
            glfwSetWindowTitle(window, title);
            titleTimer = 0; fpsAccum = 0; fpsCount = 0;
        }

        glfwSwapBuffers(window);
    }

    audio.stop();
    glfwTerminate();
    return 0;
}