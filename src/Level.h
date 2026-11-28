#ifndef LEVEL_H
#define LEVEL_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>
#include <cmath>
#include <random>

// 网格尺寸与常量
static const int GRID = 26;          // 每边格子数
static const float CELL = 3.0f;      // 格子边长(米)，即走廊宽度
static const float WALL_H = 3.1f;    // 层高
static const float RAMP_H = 1.1f;    // 每级坡道高差
static const float PLAYER_R = 0.35f; // 玩家碰撞半径
static const float EYE_H = 1.6f;     // 视线高度

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
    float mat;
    float lightIdx;
};

struct Light {
    glm::vec3 pos;
    glm::vec3 color;
    float intensity;
    int kind; // 0正常 1闪烁 2远处渐暗
};

struct AABB {
    float minX, maxX, minZ, maxZ;
};

// 材质编号: 0墙纸 1地毯 2天花板 3灯板 4深色木
class Level {
public:
    bool walkable[GRID][GRID] = {};
    float cellLevel[GRID][GRID] = {};
    float nodeH[GRID + 1][GRID + 1] = {};
    std::vector<Vertex> verts;
    std::vector<Light> lights;
    std::vector<AABB> obstacles;

    // 供截图/出生点使用的关键位置
    glm::vec3 startPos, startDir;
    glm::vec3 rampPos, rampDir, junctionPos, roomPos, chairPos, longPos, longDir;
    int flickerIdx = -1, brownoutIdx = -1;
    unsigned int seed = 0;

    void generate(unsigned int s) {
        seed = s;
        std::mt19937 rng(s);
        auto rnd = [&](int a, int b) { return a + (int)(rng() % (b - a + 1)); };

        for (int i = 0; i < GRID; i++)
            for (int j = 0; j < GRID; j++) { walkable[i][j] = false; cellLevel[i][j] = 0; }

        const int DX[4] = { 1, 0, -1, 0 };
        const int DZ[4] = { 0, 1, 0, -1 };

        int cx = rnd(GRID / 2 - 3, GRID / 2 + 3);
        int cz = rnd(GRID / 2 - 3, GRID / 2 + 3);
        int dir = rnd(0, 3);
        float level = 0;
        walkable[cx][cz] = true;

        std::vector<std::pair<int, int>> mainCells;
        mainCells.push_back({ cx, cz });
        std::vector<std::pair<int, int>> turnCells;
        bool rampFound = false;
        std::pair<int, int> longestRunStart = { cx, cz };
        int longestRun = 0; int longestDir = dir;

        // 主路径：8~10 段直走廊，段间转弯，部分段带坡
        int segs = rnd(8, 10);
        for (int s = 0; s < segs; s++) {
            int len = rnd(2, 5);
            if (s >= 1 && len > longestRun) { longestRun = len; longestRunStart = { cx, cz }; longestDir = dir; }
            float dLevel = 0;
            if (!rampFound && s >= 2 && rnd(0, 99) < 45) {
                dLevel = (rnd(0, 1) ? 1.0f : -1.0f);
                if (level + dLevel > 2 || level + dLevel < -2) dLevel = -dLevel;
                rampFound = true;
            }
            for (int k = 0; k < len; k++) {
                int nx = cx + DX[dir], nz = cz + DZ[dir];
                if (nx < 1 || nx >= GRID - 1 || nz < 1 || nz >= GRID - 1) break;
                cx = nx; cz = nz;
                level += dLevel / len;
                walkable[cx][cz] = true;
                cellLevel[cx][cz] = level;
                mainCells.push_back({ cx, cz });
                if (dLevel != 0 && k == len / 2) {
                    rampPos = cellCenter(cx, cz);
                    rampDir = glm::vec3(DX[dir], 0, DZ[dir]);
                }
            }
            // 转弯：多为 90 度，偶尔直行
            if (rnd(0, 99) < 80) {
                dir = (dir + (rnd(0, 1) ? 1 : 3)) % 4;
                turnCells.push_back({ cx, cz });
            }
        }
        if (!rampFound) { // 保证一定有坡：把主路径中段改成坡
            int n = (int)mainCells.size();
            for (int i = n / 3; i < 2 * n / 3; i++) {
                float t = (float)(i - n / 3) / (2 * n / 3 - n / 3);
                cellLevel[mainCells[i].first][mainCells[i].second] = t;
            }
            rampPos = cellCenter(mainCells[n / 2].first, mainCells[n / 2].second);
            if (n / 2 + 1 < n)
                rampDir = glm::normalize(cellCenter(mainCells[n / 2 + 1].first, mainCells[n / 2 + 1].second) - rampPos);
        }

        // 分支：从主路径上挑 2~3 个点向外延伸
        int branches = rnd(2, 3);
        std::pair<int, int> junction = mainCells[rnd(2, (int)mainCells.size() - 3)];
        for (int b = 0; b < branches; b++) {
            auto pick = mainCells[rnd(1, (int)mainCells.size() - 2)];
            int bx = pick.first, bz = pick.second;
            float bl = cellLevel[bx][bz];
            int bdir = rnd(0, 3);
            if (b == 0) junction = pick;
            int bsegs = rnd(2, 3);
            for (int s = 0; s < bsegs; s++) {
                int len = rnd(2, 4);
                for (int k = 0; k < len; k++) {
                    int nx = bx + DX[bdir], nz = bz + DZ[bdir];
                    if (nx < 1 || nx >= GRID - 1 || nz < 1 || nz >= GRID - 1) break;
                    bx = nx; bz = nz;
                    if (!walkable[bx][bz]) { walkable[bx][bz] = true; cellLevel[bx][bz] = bl; }
                }
                bdir = (bdir + (rnd(0, 1) ? 1 : 3)) % 4;
            }
        }
        junctionPos = cellCenter(junction.first, junction.second);

        // 房间：主路径终点扩成 3x2 开间，放一把椅子
        auto end = mainCells.back();
        int rx = end.first, rz = end.second;
        float rl = cellLevel[rx][rz];
        for (int i = -1; i <= 1; i++)
            for (int j = 0; j <= 1; j++) {
                int x = rx + i, z = rz + j;
                if (x >= 1 && x < GRID - 1 && z >= 1 && z < GRID - 1) {
                    walkable[x][z] = true; cellLevel[x][z] = rl;
                }
            }
        roomPos = cellCenter(rx, rz);

        // 节点高度 = 相邻可走格子标高的平均，坡道自然过渡
        for (int i = 0; i <= GRID; i++)
            for (int j = 0; j <= GRID; j++) {
                float sum = 0; int cnt = 0;
                for (int a = i - 1; a <= i; a++)
                    for (int b = j - 1; b <= j; b++)
                        if (a >= 0 && a < GRID && b >= 0 && b < GRID && walkable[a][b]) {
                            sum += cellLevel[a][b]; cnt++;
                        }
                nodeH[i][j] = cnt ? (sum / cnt) * RAMP_H : 0;
            }

        startPos = cellCenter(mainCells[0].first, mainCells[0].second);
        startDir = glm::vec3(DX[longestDir], 0, DZ[longestDir]);
        // 出生朝向：沿第一段走廊
        if (mainCells.size() > 1) {
            auto d = mainCells[1];
            startDir = glm::normalize(cellCenter(d.first, d.second) - startPos);
        }
        longPos = cellCenter(longestRunStart.first, longestRunStart.second);
        longDir = glm::vec3(DX[longestDir], 0, DZ[longestDir]);

        buildGeometry(rng);
        placeChair(rx, rz, rl);
        buildLights(rng);
    }

    glm::vec3 cellCenter(int cx, int cz) const {
        return glm::vec3((cx + 0.5f) * CELL, 0, (cz + 0.5f) * CELL);
    }

    float floorAt(float x, float z) const {
        int cx = (int)std::floor(x / CELL), cz = (int)std::floor(z / CELL);
        if (cx < 0 || cx >= GRID || cz < 0 || cz >= GRID) return 0;
        float fx = x / CELL - cx, fz = z / CELL - cz;
        float h00 = nodeH[cx][cz], h10 = nodeH[cx + 1][cz];
        float h01 = nodeH[cx][cz + 1], h11 = nodeH[cx + 1][cz + 1];
        return (h00 * (1 - fx) + h10 * fx) * (1 - fz) + (h01 * (1 - fx) + h11 * fx) * fz;
    }

    bool canStand(float x, float z) const {
        int cx = (int)std::floor(x / CELL), cz = (int)std::floor(z / CELL);
        if (cx < 0 || cx >= GRID || cz < 0 || cz >= GRID || !walkable[cx][cz]) return false;
        float fx = x - cx * CELL, fz = z - cz * CELL;
        if (fx < PLAYER_R && (cx == 0 || !walkable[cx - 1][cz])) return false;
        if (fx > CELL - PLAYER_R && (cx == GRID - 1 || !walkable[cx + 1][cz])) return false;
        if (fz < PLAYER_R && (cz == 0 || !walkable[cx][cz - 1])) return false;
        if (fz > CELL - PLAYER_R && (cz == GRID - 1 || !walkable[cx][cz + 1])) return false;
        for (const auto& o : obstacles)
            if (x > o.minX - PLAYER_R && x < o.maxX + PLAYER_R &&
                z > o.minZ - PLAYER_R && z < o.maxZ + PLAYER_R) return false;
        return true;
    }

    // 分轴尝试移动，碰墙时沿墙滑动
    void tryMove(glm::vec3& p, float dx, float dz) const {
        if (canStand(p.x + dx, p.z)) p.x += dx;
        if (canStand(p.x, p.z + dz)) p.z += dz;
    }

private:
    void pushQuad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
        const glm::vec3& n, float mat,
        const glm::vec2& ua, const glm::vec2& ub, const glm::vec2& uc, const glm::vec2& ud,
        float lidx = -1.0f) {
        verts.push_back({ a, n, ua, mat, lidx });
        verts.push_back({ b, n, ub, mat, lidx });
        verts.push_back({ c, n, uc, mat, lidx });
        verts.push_back({ a, n, ua, mat, lidx });
        verts.push_back({ c, n, uc, mat, lidx });
        verts.push_back({ d, n, ud, mat, lidx });
    }

    void addBox(const glm::vec3& center, const glm::vec3& size, float mat) {
        float hx = size.x / 2, hy = size.y / 2, hz = size.z / 2;
        glm::vec3 p[8] = {
            center + glm::vec3(-hx, -hy, -hz), center + glm::vec3(hx, -hy, -hz),
            center + glm::vec3(hx, -hy, hz),  center + glm::vec3(-hx, -hy, hz),
            center + glm::vec3(-hx, hy, -hz), center + glm::vec3(hx, hy, -hz),
            center + glm::vec3(hx, hy, hz),   center + glm::vec3(-hx, hy, hz)
        };
        auto uv = [](const glm::vec3& q, int axis) {
            if (axis == 0) return glm::vec2(q.z, q.y) * 0.5f;
            if (axis == 1) return glm::vec2(q.x, q.z) * 0.5f;
            return glm::vec2(q.x, q.y) * 0.5f;
        };
        pushQuad(p[4], p[5], p[6], p[7], { 0, 1, 0 }, mat, uv(p[4], 1), uv(p[5], 1), uv(p[6], 1), uv(p[7], 1));
        pushQuad(p[0], p[3], p[2], p[1], { 0, -1, 0 }, mat, uv(p[0], 1), uv(p[3], 1), uv(p[2], 1), uv(p[1], 1));
        pushQuad(p[0], p[1], p[5], p[4], { 0, 0, -1 }, mat, uv(p[0], 2), uv(p[1], 2), uv(p[5], 2), uv(p[4], 2));
        pushQuad(p[2], p[3], p[7], p[6], { 0, 0, 1 }, mat, uv(p[2], 2), uv(p[3], 2), uv(p[7], 2), uv(p[6], 2));
        pushQuad(p[3], p[0], p[4], p[7], { -1, 0, 0 }, mat, uv(p[3], 0), uv(p[0], 0), uv(p[4], 0), uv(p[7], 0));
        pushQuad(p[1], p[2], p[6], p[5], { 1, 0, 0 }, mat, uv(p[1], 0), uv(p[2], 0), uv(p[6], 0), uv(p[5], 0));
    }

    void buildGeometry(std::mt19937& rng) {
        for (int cx = 0; cx < GRID; cx++)
            for (int cz = 0; cz < GRID; cz++) {
                if (!walkable[cx][cz]) continue;
                float x0 = cx * CELL, x1 = x0 + CELL, z0 = cz * CELL, z1 = z0 + CELL;
                float h00 = nodeH[cx][cz], h10 = nodeH[cx + 1][cz];
                float h01 = nodeH[cx][cz + 1], h11 = nodeH[cx + 1][cz + 1];
                glm::vec2 u00(x0 * 0.5f, z0 * 0.5f), u10(x1 * 0.5f, z0 * 0.5f);
                glm::vec2 u01(x0 * 0.5f, z1 * 0.5f), u11(x1 * 0.5f, z1 * 0.5f);
                // 地毯
                pushQuad({ x0, h00, z0 }, { x1, h10, z0 }, { x1, h11, z1 }, { x0, h01, z1 },
                    { 0, 1, 0 }, 1, u00, u10, u11, u01);
                // 天花板
                pushQuad({ x0, h00 + WALL_H, z0 }, { x0, h01 + WALL_H, z1 }, { x1, h11 + WALL_H, z1 }, { x1, h10 + WALL_H, z0 },
                    { 0, -1, 0 }, 2, u00, u01, u11, u10);
                // 四面墙：邻居不可走就立墙（墙脚踢脚线 + 偶尔一扇闭死的门）
                auto wall = [&](glm::vec3 a, glm::vec3 b, glm::vec3 n, int side) {
                    float L = glm::length(glm::vec2(b.x - a.x, b.z - a.z));
                    float bb = 0.12f;
                    glm::vec3 a2 = a + glm::vec3(0, bb, 0), b2 = b + glm::vec3(0, bb, 0);
                    pushQuad(a, b, b2, a2, n, 4,
                        { 0, a.y * 0.5f }, { L * 0.5f, b.y * 0.5f }, { L * 0.5f, b2.y * 0.5f }, { 0, a2.y * 0.5f });
                    pushQuad(a2, b2, { b.x, b.y + WALL_H, b.z }, { a.x, a.y + WALL_H, a.z }, n, 0,
                        { 0, a2.y * 0.5f }, { L * 0.5f, b2.y * 0.5f }, { L * 0.5f, (b.y + WALL_H) * 0.5f }, { 0, (a.y + WALL_H) * 0.5f });
                    uint32_t h = (uint32_t)(cx * 2654435761u ^ cz * 40503u ^ side * 97u ^ seed);
                    if (h % 4 == 0) {
                        glm::vec3 t = glm::normalize(b - a);
                        glm::vec3 m = (a + b) * 0.5f + n * 0.03f;
                        pushQuad(m - t * 0.45f, m + t * 0.45f, m + t * 0.45f + glm::vec3(0, 2.1f, 0), m - t * 0.45f + glm::vec3(0, 2.1f, 0),
                            n, 4, { 0, 0 }, { 0.9f, 0 }, { 0.9f, 2.1f }, { 0, 2.1f });
                    }
                };
                if (cz == 0 || !walkable[cx][cz - 1]) wall({ x0, h00, z0 }, { x1, h10, z0 }, { 0, 0, 1 }, 0);
                if (cz == GRID - 1 || !walkable[cx][cz + 1]) wall({ x1, h11, z1 }, { x0, h01, z1 }, { 0, 0, -1 }, 1);
                if (cx == 0 || !walkable[cx - 1][cz]) wall({ x0, h01, z1 }, { x0, h00, z0 }, { 1, 0, 0 }, 2);
                if (cx == GRID - 1 || !walkable[cx + 1][cz]) wall({ x1, h10, z0 }, { x1, h11, z1 }, { -1, 0, 0 }, 3);
                // 天花板管线：贴顶棱柱，两端高度取天花板插值，坡道段也随坡
                auto pipe = [&](glm::vec3 a, glm::vec3 b) {
                    glm::vec3 t = glm::normalize(glm::vec3(b.x - a.x, 0, b.z - a.z));
                    glm::vec3 s(-t.z, 0, t.x);
                    float hw = 0.08f, drop = 0.13f, embed = 0.05f;
                    glm::vec3 a0 = a + s * hw, a1 = a - s * hw, b0 = b + s * hw, b1 = b - s * hw;
                    auto D = [](glm::vec3 q, float dy) { return q + glm::vec3(0, dy, 0); };
                    auto uvB = [](glm::vec3 q) { return glm::vec2(q.x, q.z) * 0.5f; };
                    auto uvS = [](glm::vec3 q) { return glm::vec2(q.x + q.z, q.y) * 0.5f; };
                    pushQuad(D(a0, -drop), D(b0, -drop), D(b1, -drop), D(a1, -drop), { 0, -1, 0 }, 4,
                        uvB(a0), uvB(b0), uvB(b1), uvB(a1));
                    pushQuad(D(a0, -drop), D(a0, embed), D(b0, embed), D(b0, -drop), s, 4,
                        uvS(a0), uvS(D(a0, embed)), uvS(D(b0, embed)), uvS(b0));
                    pushQuad(D(b1, -drop), D(b1, embed), D(a1, embed), D(a1, -drop), -s, 4,
                        uvS(b1), uvS(D(b1, embed)), uvS(D(a1, embed)), uvS(a1));
                    pushQuad(D(a1, -drop), D(a1, embed), D(a0, embed), D(a0, -drop), -t, 4,
                        uvS(a1), uvS(D(a1, embed)), uvS(D(a0, embed)), uvS(a0));
                    pushQuad(D(b0, -drop), D(b0, embed), D(b1, embed), D(b1, -drop), t, 4,
                        uvS(b0), uvS(D(b0, embed)), uvS(D(b1, embed)), uvS(b1));
                };
                bool axisX = (cx > 0 && walkable[cx - 1][cz]) || (cx < GRID - 1 && walkable[cx + 1][cz]);
                bool axisZ = (cz > 0 && walkable[cx][cz - 1]) || (cz < GRID - 1 && walkable[cx][cz + 1]);
                float tz = 0.45f / CELL, tx = 0.45f / CELL;
                if (axisX) pipe({ x0, h00 + (h01 - h00) * tz + WALL_H, z0 + 0.45f },
                    { x1, h10 + (h11 - h10) * tz + WALL_H, z0 + 0.45f });
                if (axisZ) pipe({ x0 + 0.45f, h00 + (h10 - h00) * tx + WALL_H, z0 },
                    { x0 + 0.45f, h01 + (h11 - h01) * tx + WALL_H, z1 });
                // 墙角立柱（参与碰撞）
                bool wallZ = (cz == 0 || !walkable[cx][cz - 1]);
                bool wallX = (cx == 0 || !walkable[cx - 1][cz]);
                uint32_t hp = (uint32_t)(cx * 97u ^ cz * 2654435761u ^ seed);
                if (wallZ && wallX && hp % 6 == 0) {
                    addBox({ x0 + 0.22f, h00 + WALL_H * 0.5f, z0 + 0.22f }, { 0.3f, WALL_H, 0.3f }, 2);
                    obstacles.push_back({ x0 + 0.07f, x0 + 0.37f, z0 + 0.07f, z0 + 0.37f });
                }
            }
    }

    void placeChair(int rx, int rz, float rl) {
        // 椅子面壁：朝最近的墙摆放，避免嵌进墙体
        const int DX[4] = { 1, 0, -1, 0 }, DZ[4] = { 0, 1, 0, -1 };
        glm::vec3 fwd(0, 0, 1);
        for (int i = 0; i < 4; i++) {
            int nx = rx + DX[i], nz = rz + DZ[i];
            if (nx < 0 || nx >= GRID || nz < 0 || nz >= GRID || !walkable[nx][nz]) {
                fwd = glm::vec3(DX[i], 0, DZ[i]); break;
            }
        }
        glm::vec3 right(-fwd.z, 0, fwd.x);
        glm::vec3 c = cellCenter(rx, rz) + fwd * 1.0f;
        c.y = rl * RAMP_H;
        auto W = [&](float u, float y, float v) { return c + right * u + glm::vec3(0, y, 0) + fwd * v; };
        float seatH = 0.45f;
        addBox(W(0, seatH, 0), { 0.45f, 0.05f, 0.45f }, 4);
        glm::vec3 backSize = glm::abs(right) * 0.45f + glm::abs(fwd) * 0.05f;
        backSize.y = 0.55f;
        addBox(W(0, seatH + 0.3f, -0.2f), backSize, 4);
        for (int i = -1; i <= 1; i += 2)
            for (int j = -1; j <= 1; j += 2)
                addBox(W(i * 0.19f, seatH / 2, j * 0.19f), { 0.05f, seatH, 0.05f }, 4);
        chairPos = c;
        float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
        for (int i = -1; i <= 1; i += 2)
            for (int j = -1; j <= 1; j += 2) {
                glm::vec3 p = W(i * 0.25f, 0, j * 0.28f);
                minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
                minZ = std::min(minZ, p.z); maxZ = std::max(maxZ, p.z);
            }
        obstacles.push_back({ minX, maxX, minZ, maxZ });
    }

    void buildLights(std::mt19937& rng) {
        // 每 3 格左右一盏荧光灯，灯板嵌在天花板下
        for (int cx = 0; cx < GRID; cx++)
            for (int cz = 0; cz < GRID; cz++) {
                if (!walkable[cx][cz]) continue;
                uint32_t h = (uint32_t)(cx * 73856093 ^ cz * 19349663 ^ seed);
                if (h % 3 != 0) continue;
                glm::vec3 c = cellCenter(cx, cz);
                float fy = floorAt(c.x, c.z);
                float ly = fy + WALL_H - 0.06f;
                // 灯板几何（记录灯索引，亮度随光源变化）
                float hw = 0.6f, hd = 0.3f;
                float lidx = (float)lights.size();
                pushQuad({ c.x - hw, ly, c.z - hd }, { c.x + hw, ly, c.z - hd },
                    { c.x + hw, ly, c.z + hd }, { c.x - hw, ly, c.z + hd },
                    { 0, -1, 0 }, 3, { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, lidx);
                lights.push_back({ { c.x, ly - 0.1f, c.z }, { 1.0f, 0.97f, 0.82f }, 1.9f, 0 });
            }
        if (lights.size() < 2) { // 兜底：至少两盏
            glm::vec3 c = startPos;
            float ly = floorAt(c.x, c.z) + WALL_H - 0.16f;
            lights.push_back({ { c.x, ly, c.z }, { 1.0f, 0.97f, 0.82f }, 1.9f, 0 });
        }
        // 选闪烁灯：离分支口最近；渐暗灯：离出生点最远
        float bestJ = 1e9, bestF = -1;
        for (int i = 0; i < (int)lights.size(); i++) {
            float dj = glm::length(lights[i].pos - junctionPos);
            float df = glm::length(lights[i].pos - startPos);
            if (dj < bestJ) { bestJ = dj; flickerIdx = i; }
            if (df > bestF) { bestF = df; brownoutIdx = i; }
        }
        if (flickerIdx >= 0) lights[flickerIdx].kind = 1;
        if (brownoutIdx >= 0 && brownoutIdx != flickerIdx) lights[brownoutIdx].kind = 2;
    }
};

#endif