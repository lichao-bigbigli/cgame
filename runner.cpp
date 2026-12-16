// NEON RUNNER - 科幻霓虹风跑酷游戏
// 编译: clang++ -std=c++17 runner.cpp -o runner -I/opt/homebrew/include -L/opt/homebrew/lib -lraylib \
//       -framework OpenGL -framework Cocoa -framework IOKit -framework CoreAudio -framework CoreVideo
#include "raylib.h"
#include "rlgl.h"
#include <math.h>
#include <vector>
#include <deque>
#include <stdlib.h>

#if defined(PLATFORM_WEB)
    #include <emscripten/emscripten.h>
#endif

//----------------------------------------------------------------------------------
// 常量
//----------------------------------------------------------------------------------
#define W 960
#define H 540
#define GROUND_Y 420
#define GRAVITY 2600.0f
#define JUMP_VEL -880.0f
#define DOUBLE_JUMP_VEL -760.0f

//----------------------------------------------------------------------------------
// 数据结构
//----------------------------------------------------------------------------------
enum GameState { MENU, PLAYING, GAMEOVER };

struct Obstacle {
    Rectangle rect;
    int type;       // 0=地面尖刺 1=低空飞弹 2=高台 3=导弹(追踪高度)
    float phase;    // 飞弹上下浮动相位
    bool passed;
};

struct Particle {
    Vector2 pos, vel;
    float life, maxLife, size;
    Color color;
    bool glow;
};

struct Coin {
    Vector2 pos;
    float t;
    bool taken;
};

struct Star { Vector2 pos; float size; float speed; Color color; };

//----------------------------------------------------------------------------------
// 全局状态
//----------------------------------------------------------------------------------
static GameState state = MENU;
static Rectangle player = { 150, GROUND_Y - 46, 34, 46 };
static Vector2 playerVel = { 0, 0 };
static bool onGround = true;
static bool canDoubleJump = false;
static bool sliding = false;
static float slideTimer = 0;
static float runTime = 0;
static int score = 0;
static int coins = 0;
static int bestScore = 0;
static float gameSpeed = 380.0f;
static float shake = 0.0f;
static float slowmoTimer = 0.0f;   // 死亡慢动作
static float hitStopTimer = 0.0f;
static float worldX = 0;           // 世界滚动距离
static float nextSpawnX = 600;
static float nextCoinX = 400;
static float menuT = 0;

static Color NEON_CYAN   = { 0, 230, 255, 255 };
static Color NEON_PINK   = { 255, 60, 140, 255 };
static Color NEON_YELLOW = { 255, 220, 60, 255 };
static Color NEON_PURPLE = { 170, 80, 255, 255 };
static Color BG_TOP      = { 12, 8, 30, 255 };
static Color BG_BOTTOM   = { 35, 10, 50, 255 };

static std::vector<Obstacle> obstacles;
static std::vector<Coin> coinList;
static std::deque<Particle> particles;
static std::deque<Particle> ghosts;              // 冲刺残影
static std::vector<Star> stars;
static std::vector<Rectangle> buildings1, buildings2;  // 视差建筑

static float GhostTimer(float dt) { static float t = 0; t += dt; return t; }

//----------------------------------------------------------------------------------
// 特效工具
//----------------------------------------------------------------------------------
static void SpawnParticles(Vector2 pos, int n, Color c, float spread, float speed, float life, float size, bool glow) {
    for (int i = 0; i < n; i++) {
        Particle p;
        p.pos = pos;
        float a = (float)(rand() % 628) / 100.0f;
        float v = speed * (0.3f + (float)(rand() % 100) / 100.0f);
        p.vel = { cosf(a) * spread * v, sinf(a) * v };
        p.maxLife = life * (0.5f + (float)(rand() % 100) / 100.0f);
        p.life = p.maxLife;
        p.size = size * (0.5f + (float)(rand() % 100) / 100.0f);
        p.color = c;
        p.glow = glow;
        if (particles.size() > 300) particles.pop_front();  // 限制粒子总量,防止批处理过载
        particles.push_back(p);
    }
}

static void AddGhost() {
    Particle g;
    g.pos = { player.x, player.y };
    g.vel = { 0, 0 };
    g.life = g.maxLife = 0.28f;
    g.size = 0;
    g.color = NEON_CYAN;
    g.glow = false;
    ghosts.push_back(g);
    if (ghosts.size() > 14) ghosts.pop_front();
}

static void InitBackground() {
    stars.clear();
    for (int i = 0; i < 90; i++) {
        Star s;
        s.pos = { (float)(rand() % W), (float)(rand() % (GROUND_Y - 60)) };
        s.size = 1 + rand() % 3;
        s.speed = 8 + rand() % 30;
        s.color = (rand() % 3 == 0) ? NEON_CYAN : ((rand() % 3 == 1) ? NEON_PURPLE : WHITE);
        s.color.a = (unsigned char)(100 + rand() % 155);
        stars.push_back(s);
    }
    buildings1.clear(); buildings2.clear();
    float x = 0;
    while (x < W + 200) {
        float bw = 60 + rand() % 120;
        float bh = 80 + rand() % 180;
        buildings1.push_back({ x, GROUND_Y - bh, bw, bh });
        x += bw + 20 + rand() % 60;
    }
    x = 0;
    while (x < W + 200) {
        float bw = 80 + rand() % 100;
        float bh = 40 + rand() % 90;
        buildings2.push_back({ x, GROUND_Y - bh, bw, bh });
        x += bw + 30 + rand() % 80;
    }
}

static void ResetGame() {
    player = { 150, GROUND_Y - 46, 34, 46 };
    playerVel = { 0, 0 };
    onGround = true; canDoubleJump = false; sliding = false; slideTimer = 0;
    runTime = 0; score = 0; coins = 0; gameSpeed = 380.0f;
    shake = 0; slowmoTimer = 0; hitStopTimer = 0; worldX = 0;
    nextSpawnX = 700; nextCoinX = 500;
    obstacles.clear(); coinList.clear(); particles.clear(); ghosts.clear();
    InitBackground();
}

static void Die() {
    state = GAMEOVER;
    shake = 18.0f;
    slowmoTimer = 1.2f;
    if (score > bestScore) bestScore = score;
    SpawnParticles({ player.x + 17, player.y + 23 }, 60, NEON_PINK, 1.0f, 420, 1.0f, 6, true);
    SpawnParticles({ player.x + 17, player.y + 23 }, 40, NEON_YELLOW, 1.0f, 300, 0.8f, 4, true);
}

//----------------------------------------------------------------------------------
// 生成障碍与金币
//----------------------------------------------------------------------------------
static void SpawnStuff() {
    // 障碍
    if (worldX + W > nextSpawnX) {
        Obstacle o;
        int roll = rand() % 100;
        float diff = gameSpeed / 380.0f;
        if (roll < 40) {                       // 地面尖刺排
            int n = 1 + rand() % (int)(1 + diff);
            o.type = 0;
            o.rect = { nextSpawnX - worldX, GROUND_Y - 30, 26.0f * n, 30 };
        } else if (roll < 65) {                // 低空飞弹(需滑铲)
            o.type = 1;
            o.rect = { nextSpawnX - worldX, GROUND_Y - 92, 46, 34 };
            o.phase = (float)(rand() % 628) / 100.0f;
        } else if (roll < 85) {                // 高台(需跳)
            o.type = 2;
            o.rect = { nextSpawnX - worldX, GROUND_Y - 70, 60, 70 };
        } else {                               // 导弹(任意高度, 上下浮动)
            o.type = 3;
            o.rect = { nextSpawnX - worldX, GROUND_Y - 130, 40, 20 };
            o.phase = (float)(rand() % 628) / 100.0f;
        }
        obstacles.push_back(o);
        float gap = (260 + rand() % 260) * (520.0f / gameSpeed + 0.4f);
        nextSpawnX = worldX + W + gap;
    }
    // 金币串
    if (worldX + W > nextCoinX) {
        int n = 3 + rand() % 4;
        float cy = GROUND_Y - 60 - rand() % 120;
        for (int i = 0; i < n; i++)
            coinList.push_back({ { nextCoinX + i * 42 - worldX, cy }, (float)i, false });
        nextCoinX = worldX + W + 400 + rand() % 600;
    }
}

//----------------------------------------------------------------------------------
// 更新
//----------------------------------------------------------------------------------
static void UpdateGame(float dt) {
    menuT += dt;
    runTime += dt;
    worldX += gameSpeed * dt;
    gameSpeed += dt * 7.0f;                      // 难度递增
    if (gameSpeed > 950) gameSpeed = 950;

    shake *= powf(0.001f, dt);
    if (shake < 0.3f) shake = 0;

    // ---- 玩家控制 ----
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        if (onGround) {
            playerVel.y = JUMP_VEL;
            onGround = false; canDoubleJump = true;
            SpawnParticles({ player.x + 17, GROUND_Y }, 14, NEON_CYAN, 0.6f, 200, 0.4f, 4, false);
            shake = 4;
        } else if (canDoubleJump) {
            playerVel.y = DOUBLE_JUMP_VEL;
            canDoubleJump = false;
            SpawnParticles({ player.x + 17, player.y + 40 }, 18, NEON_PURPLE, 0.8f, 240, 0.5f, 5, true);
            shake = 5;
        }
    }
    sliding = (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) && !onGround == false || (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) && onGround;
    // 滑铲: 仅在地面
    bool slideKey = IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S);
    sliding = slideKey && onGround;
    if (sliding) {
        if (player.height != 24) {
            player.y += (46 - 24);
            player.height = 24;
        }
        slideTimer = 0.1f;
        if (GhostTimer(dt) > 0.0f && (int)(runTime * 30) % 2 == 0) AddGhost();
    } else if (player.height != 46) {
        // 起身前检查头顶
        bool blocked = false;
        for (auto &o : obstacles) {
            Rectangle head = { player.x, player.y - 22, player.width, 22 };
            if (CheckCollisionRecs(head, o.rect)) { blocked = true; break; }
        }
        if (!blocked) { player.y -= (46 - 24); player.height = 46; }
        else if (slideTimer > 0) slideTimer -= dt;
    }
    slideTimer -= dt;

    // ---- 重力 ----
    playerVel.y += GRAVITY * dt;
    player.y += playerVel.y * dt;
    if (player.y + player.height >= GROUND_Y) {
        if (!onGround && playerVel.y > 300) {
            SpawnParticles({ player.x + 17, GROUND_Y }, 10, NEON_CYAN, 0.5f, 160, 0.35f, 3, false);
            shake = 3;
        }
        player.y = GROUND_Y - player.height;
        playerVel.y = 0;
        onGround = true;
        canDoubleJump = false;
    }

    // ---- 跑动粒子 ----
    if (onGround && (int)(runTime * 20) % 2 == 0)
        SpawnParticles({ player.x, player.y + player.height - 4 }, 2,
                       onGround ? NEON_CYAN : NEON_PURPLE, 0.3f, 90, 0.3f, 2.5f, false);

    // ---- 障碍 ----
    Rectangle hitbox = { player.x + 4, player.y + 4, player.width - 8, player.height - 8 };
    for (int i = (int)obstacles.size() - 1; i >= 0; i--) {
        Obstacle &o = obstacles[i];
        o.rect.x -= gameSpeed * dt;
        if (o.type == 1 || o.type == 3) {
            o.phase += dt * 6;
            if (o.type == 3) o.rect.y = GROUND_Y - 130 + sinf(o.phase) * 90;
            else o.rect.y = GROUND_Y - 92 + sinf(o.phase) * 8;
        }
        if (CheckCollisionRecs(hitbox, o.rect)) { Die(); return; }
        if (!o.passed && o.rect.x + o.rect.width < player.x) {
            o.passed = true;
            score += 10;
            SpawnParticles({ o.rect.x + o.rect.width, o.rect.y + o.rect.height / 2 }, 6, NEON_YELLOW, 0.5f, 150, 0.4f, 3, true);
        }
        if (o.rect.x + o.rect.width < -100) obstacles.erase(obstacles.begin() + i);
    }

    // ---- 金币 ----
    for (int i = (int)coinList.size() - 1; i >= 0; i--) {
        Coin &c = coinList[i];
        c.pos.x -= gameSpeed * dt;
        c.t += dt;
        if (CheckCollisionCircleRec({ c.pos.x, c.pos.y + sinf(c.t * 5) * 5 }, 13, hitbox)) {
            coinList.erase(coinList.begin() + i);
            coins++;
            score += 5;
            SpawnParticles(c.pos, 10, NEON_YELLOW, 0.7f, 180, 0.4f, 3, true);
            continue;
        }
        if (c.pos.x < -50) coinList.erase(coinList.begin() + i);
    }

    // ---- 残影 ----
    for (int i = (int)ghosts.size() - 1; i >= 0; i--) {
        ghosts[i].life -= dt;
        if (ghosts[i].life <= 0) ghosts.erase(ghosts.begin() + i);
    }

    SpawnStuff();

    // ---- 星空 & 建筑(视差) ----
    for (auto &s : stars) {
        s.pos.x -= s.speed * dt * (gameSpeed / 380.0f);
        if (s.pos.x < 0) { s.pos.x = W; s.pos.y = (float)(rand() % (GROUND_Y - 60)); }
    }
    for (auto &b : buildings2) { b.x -= gameSpeed * 0.15f * dt; }
    for (int i = (int)buildings2.size() - 1; i >= 0; i--) {
        if (buildings2[i].x + buildings2[i].width < 0) {
            float maxX = 0;
            for (auto &b : buildings2) if (b.x > maxX) maxX = b.x;
            Rectangle nb = buildings2[i];
            nb.x = maxX + nb.width + 30 + rand() % 80;
            nb.height = 40 + rand() % 90;
            nb.y = GROUND_Y - nb.height;
            buildings2.erase(buildings2.begin() + i);
            buildings2.push_back(nb);
            break;
        }
    }
    for (auto &b : buildings1) { b.x -= gameSpeed * 0.35f * dt; }
    for (int i = (int)buildings1.size() - 1; i >= 0; i--) {
        if (buildings1[i].x + buildings1[i].width < 0) {
            float maxX = 0;
            for (auto &b : buildings1) if (b.x > maxX) maxX = b.x;
            Rectangle nb = buildings1[i];
            nb.x = maxX + nb.width + 20 + rand() % 60;
            nb.height = 80 + rand() % 180;
            nb.y = GROUND_Y - nb.height;
            buildings1.erase(buildings1.begin() + i);
            buildings1.push_back(nb);
            break;
        }
    }

    // ---- 粒子 ----
    for (int i = (int)particles.size() - 1; i >= 0; i--) {
        Particle &p = particles[i];
        p.life -= dt;
        if (p.life <= 0) { particles.erase(particles.begin() + i); continue; }
        p.pos.x += p.vel.x * dt - gameSpeed * dt * 0.4f;
        p.pos.y += p.vel.y * dt;
        p.vel.y += 400 * dt;
    }
}

//----------------------------------------------------------------------------------
// 绘制
//----------------------------------------------------------------------------------
static void DrawGlowCircle(Vector2 c, float r, Color col, int layers = 4) {
    for (int i = layers; i >= 1; i--) {
        Color g = col;
        g.a = (unsigned char)(30 * i / layers);
        DrawCircleV(c, r * (1.0f + i * 0.45f), g);
    }
    DrawCircleV(c, r, col);
}

static void DrawNeonRect(Rectangle r, Color edge, Color fill, float thick = 2.0f) {
    DrawRectangleRec(r, fill);
    Rectangle lines[4] = {
        { r.x, r.y, r.width, thick }, { r.x, r.y + r.height - thick, r.width, thick },
        { r.x, r.y, thick, r.height }, { r.x + r.width - thick, r.y, thick, r.height }
    };
    for (auto &l : lines) DrawRectangleRec(l, edge);
}

static void DrawEverything() {
    BeginDrawing();
    ClearBackground(BG_TOP);
    // 背景渐变
    DrawRectangleGradientV(0, 0, W, H, BG_TOP, BG_BOTTOM);

    // 屏幕震动
    float sx = shake > 0 ? (float)(rand() % 100) / 100.0f * shake - shake / 2 : 0;
    float sy = shake > 0 ? (float)(rand() % 100) / 100.0f * shake - shake / 2 : 0;
    Camera2D cam = { 0 };
    cam.offset = { sx, sy };
    cam.target = { 0, 0 };
    cam.zoom = 1.0f;
    BeginMode2D(cam);

    // 星星
    for (auto &s : stars) DrawCircleV(s.pos, s.size, s.color);

    // 远景建筑
    for (auto &b : buildings2)
        DrawRectangleRec(b, (Color){ 45, 20, 75, 160 });
    for (auto &b : buildings2) { // 窗户
        for (int wy = (int)b.y + 12; wy < GROUND_Y - 14; wy += 22)
            for (int wx = (int)b.x + 10; wx < b.x + b.width - 12; wx += 20)
                if ((wx * 7 + wy * 13) % 5 < 2)
                    DrawRectangle(wx, wy, 6, 8, (Color){ 255, 200, 120, 90 });
    }
    // 近景建筑
    for (auto &b : buildings1)
        DrawRectangleRec(b, (Color){ 25, 12, 48, 230 });
    for (auto &b : buildings1) {
        DrawRectangle((int)b.x, (int)b.y, 3, (int)b.height, (Color){ NEON_PURPLE.r, NEON_PURPLE.g, NEON_PURPLE.b, 120 });
        for (int wy = (int)b.y + 14; wy < GROUND_Y - 16; wy += 26)
            for (int wx = (int)b.x + 12; wx < b.x + b.width - 14; wx += 24)
                if ((wx * 11 + wy * 17) % 4 < 2)
                    DrawRectangle(wx, wy, 8, 10, (Color){ NEON_CYAN.r, NEON_CYAN.g, NEON_CYAN.b, 110 });
    }

    // 地面
    DrawRectangle(0, GROUND_Y, W, H - GROUND_Y, (Color){ 18, 10, 36, 255 });
    DrawRectangle(0, GROUND_Y, W, 4, NEON_CYAN);
    // 地面网格线
    float scroll = fmodf(worldX, 60);
    for (float x = -scroll; x < W + 60; x += 60)
        DrawLineEx((Vector2){ x, (float)GROUND_Y + 4 }, (Vector2){ x - 26, (float)H }, 2, (Color){ NEON_CYAN.r, NEON_CYAN.g, NEON_CYAN.b, 45 });
    for (int y = GROUND_Y + 24; y < H; y += 26)
        DrawRectangle(0, y, W, 1, (Color){ NEON_PURPLE.r, NEON_PURPLE.g, NEON_PURPLE.b, 40 });

    // 金币
    for (auto &c : coinList) {
        Vector2 p = { c.pos.x, c.pos.y + sinf(c.t * 5) * 5 };
        float sq = fabsf(cosf(c.t * 4));
        DrawGlowCircle(p, 11 * sq + 2, NEON_YELLOW, 2);
        DrawEllipse(p.x, p.y, 11 * sq + 0.5f, 12, (Color){ 90, 60, 0, 255 });
    }

    // 障碍
    for (auto &o : obstacles) {
        if (o.type == 0) {  // 尖刺
            int n = (int)(o.rect.width / 26);
            for (int i = 0; i < n; i++) {
                float bx = o.rect.x + i * 26;
                Vector2 tri[3] = { { bx, GROUND_Y }, { bx + 26, GROUND_Y }, { bx + 13, GROUND_Y - 30 } };
                DrawTriangle(tri[0], tri[1], tri[2], NEON_PINK);
                DrawTriangleLines(tri[0], tri[1], tri[2], WHITE);
            }
            DrawGlowCircle({ o.rect.x + o.rect.width / 2, o.rect.y + 10 }, 8, NEON_PINK, 2);
        } else if (o.type == 1) {  // 低空飞弹
            DrawGlowCircle({ o.rect.x + o.rect.width / 2, o.rect.y + o.rect.height / 2 }, 10, NEON_PINK, 3);
            DrawRectangleRec(o.rect, (Color){ 120, 20, 60, 220 });
            DrawRectangleLinesEx(o.rect, 2, NEON_PINK);
            // 尾焰
            for (int i = 1; i <= 3; i++)
                DrawCircleV({ o.rect.x + o.rect.width + i * 12, o.rect.y + o.rect.height / 2 + sinf(o.phase * 3) * 3 },
                            6 - i * 1.5f, (Color){ 255, 120, 60, (unsigned char)(200 - i * 55) });
        } else if (o.type == 2) {  // 高台
            DrawNeonRect(o.rect, NEON_PURPLE, (Color){ 60, 20, 100, 230 }, 3);
            for (float x = o.rect.x + 8; x < o.rect.x + o.rect.width - 6; x += 14)
                DrawRectangle((int)x, (int)o.rect.y + 8, 6, 6, (Color){ NEON_PURPLE.r, NEON_PURPLE.g, NEON_PURPLE.b, 150 });
        } else {  // 追踪导弹
            float ang = sinf(o.phase) * 0.3f;
            DrawGlowCircle({ o.rect.x + 20, o.rect.y + 10 }, 9, (Color){ 255, 90, 40, 255 }, 3);
            DrawRectanglePro({ o.rect.x, o.rect.y, o.rect.width, o.rect.height }, { 20, 10 }, ang * 57.3f, (Color){ 140, 30, 30, 240 });
            DrawRectanglePro({ o.rect.x - 14, o.rect.y + 4, 16, 12 }, { 0, 6 }, ang * 57.3f, (Color){ 255, 160, 60, 200 });
        }
    }

    // 残影
    for (auto &g : ghosts) {
        float a = g.life / g.maxLife;
        Color c = NEON_CYAN; c.a = (unsigned char)(90 * a);
        Rectangle gr = { g.pos.x, g.pos.y, 34, 46 };
        DrawRectangleRec(gr, c);
    }

    // 玩家(赛博忍者小方块)
    if (state != GAMEOVER || slowmoTimer > 0) {
        Rectangle pr = player;
        // 光环
        DrawGlowCircle({ pr.x + pr.width / 2, pr.y + pr.height / 2 }, 16, onGround ? NEON_CYAN : NEON_PURPLE, 3);
        // 身体
        DrawNeonRect(pr, WHITE, onGround && !sliding ? NEON_CYAN : NEON_PURPLE, 2);
        // 眼睛
        DrawRectangle((int)pr.x + 20, (int)pr.y + 8, 8, 5, WHITE);
        // 跑动腿部动画
        if (onGround && !sliding) {
            float leg = sinf(runTime * 22) * 6;
            DrawRectangle((int)pr.x + 4, (int)(pr.y + pr.height), 8, 6 + leg, NEON_CYAN);
            DrawRectangle((int)pr.x + 20, (int)(pr.y + pr.height), 8, 6 - leg, NEON_CYAN);
        }
        if (sliding) { // 滑铲火花
            if ((int)(runTime * 30) % 2 == 0)
                SpawnParticles({ pr.x, pr.y + pr.height }, 2, NEON_YELLOW, 0.4f, 120, 0.25f, 2, false);
        }
    }

    // 粒子
    for (auto &p : particles) {
        float a = p.life / p.maxLife;
        Color c = p.color; c.a = (unsigned char)(255 * a);
        if (p.glow) DrawGlowCircle(p.pos, p.size * a, c, 2);
        else DrawCircleV(p.pos, p.size * a, c);
    }

    EndMode2D();

    // ---- HUD ----
    if (state == PLAYING || state == GAMEOVER) {
        DrawText(TextFormat("SCORE %06d", score), 24, 20, 30, WHITE);
        DrawText(TextFormat("BEST  %06d", bestScore), 24, 54, 16, (Color){ 255, 255, 255, 140 });
        DrawGlowCircle({ W - 190, 36 }, 10, NEON_YELLOW, 2);
        DrawText(TextFormat("x %d", coins), W - 168, 24, 26, NEON_YELLOW);
        // 速度表
        float sp = (gameSpeed - 380) / 570.0f;
        DrawRectangle(W - 250, H - 40, 200, 10, (Color){ 255, 255, 255, 40 });
        DrawRectangle(W - 250, H - 40, (int)(200 * sp), 10, sp > 0.8f ? NEON_PINK : NEON_CYAN);
        DrawText("SPEED", W - 250, H - 58, 12, (Color){ 255, 255, 255, 120 });
    }

    // ---- 菜单 ----
    if (state == MENU) {
        float pulse = 1.0f + sinf(menuT * 3) * 0.05f;
        const char *title = "NEON RUNNER";
        int fs = 72;
        int tw = MeasureText(title, fs);
        // 霓虹标题(多层错位)
        DrawText(title, W / 2 - tw / 2 + 4, 110 + 4, fs, NEON_PINK);
        DrawText(title, W / 2 - tw / 2 - 4, 110 - 4, fs, NEON_CYAN);
        DrawText(title, W / 2 - tw / 2, 110, fs, WHITE);
        const char *sub = "- CYBERPARKOUR PROTOCOL -";
        DrawText(sub, W / 2 - MeasureText(sub, 20) / 2, 200, 20, NEON_PURPLE);
        const char *s1 = "[SPACE]  jump / double jump";
        const char *s2 = "[DOWN]   slide";
        DrawText(s1, W / 2 - MeasureText(s1, 22) / 2, 300, 22, WHITE);
        DrawText(s2, W / 2 - MeasureText(s2, 22) / 2, 332, 22, WHITE);
        const char *go = "PRESS SPACE TO RUN";
        int gw = MeasureText(go, 28);
        if ((int)(menuT * 2) % 2 == 0)
            DrawText(go, W / 2 - gw / 2, 420, 28, NEON_YELLOW);
        (void)pulse;
    }

    // ---- 游戏结束 ----
    if (state == GAMEOVER) {
        DrawRectangle(0, 0, W, H, (Color){ 10, 5, 20, 160 });
        const char *gt = "SYSTEM CRASH";
        int fs = 60;
        int tw = MeasureText(gt, fs);
        DrawText(gt, W / 2 - tw / 2 + 3, 170 + 3, fs, NEON_PINK);
        DrawText(gt, W / 2 - tw / 2, 170, fs, WHITE);
        DrawText(TextFormat("SCORE: %d   BEST: %d   COINS: %d", score, bestScore, coins),
                 W / 2 - MeasureText(TextFormat("SCORE: %d   BEST: %d   COINS: %d", score, bestScore, coins), 24) / 2, 270, 24, NEON_YELLOW);
        const char *again = "PRESS SPACE TO RETRY";
        int aw = MeasureText(again, 26);
        if ((int)(menuT * 2) % 2 == 0)
            DrawText(again, W / 2 - aw / 2, 340, 26, NEON_CYAN);
    }

    // 暗角(四边半透明条替代 DrawRectangleGradientEx)
    DrawRectangle(0, 0, W, 30, (Color){ 0, 0, 0, 60 });
    DrawRectangle(0, H - 30, W, 30, (Color){ 0, 0, 0, 60 });
    DrawRectangle(0, 0, 30, H, (Color){ 0, 0, 0, 60 });
    DrawRectangle(W - 30, 0, 30, H, (Color){ 0, 0, 0, 60 });
    EndDrawing();
}

//----------------------------------------------------------------------------------
// 主循环
//----------------------------------------------------------------------------------
void UpdateDrawFrame() {
    float dt = GetFrameTime();
    if (dt > 0.05f) dt = 0.05f;

    if (state == PLAYING) {
        UpdateGame(dt);
        if (state == GAMEOVER) slowmoTimer = 1.2f;
    } else {
        menuT += dt;
        shake *= powf(0.001f, dt);
        // 背景保持缓慢滚动
        worldX += 120 * dt;
        for (auto &s : stars) {
            s.pos.x -= s.speed * dt * 0.4f;
            if (s.pos.x < 0) { s.pos.x = W; s.pos.y = (float)(rand() % (GROUND_Y - 60)); }
        }
        for (auto &b : buildings2) b.x -= 18 * dt;
        for (auto &b : buildings1) b.x -= 42 * dt;
        // 菜单里跑步的小人动画
        player.x = 150;
        if (state == MENU) { player.y = GROUND_Y - 46; player.height = 46; }
        if (state == GAMEOVER && slowmoTimer > 0) slowmoTimer -= dt;
        for (int i = (int)particles.size() - 1; i >= 0; i--) {
            Particle &p = particles[i];
            p.life -= dt;
            if (p.life <= 0) { particles.erase(particles.begin() + i); continue; }
            p.pos.x += p.vel.x * dt; p.pos.y += p.vel.y * dt;
            p.vel.y += 400 * dt;
        }

        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
            if (state == GAMEOVER && slowmoTimer > 0) { /* 死亡瞬间禁止立刻重开 */ }
            else { ResetGame(); state = PLAYING; }
        }
    }
    DrawEverything();
}

int main() {
    InitWindow(W, H, "NEON RUNNER - Cyber Parkour");
    SetTargetFPS(60);
    InitBackground();
    ResetGame();
    state = MENU;

#if defined(PLATFORM_WEB)
    emscripten_set_main_loop(UpdateDrawFrame, 0, 1);
#else
    while (!WindowShouldClose()) UpdateDrawFrame();
#endif
    CloseWindow();
    return 0;
}
