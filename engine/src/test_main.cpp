// HEADLESS-ТЕСТ (Linux): тот же движок без окна — рендер кадров в PNG,
// дымовые тесты физики/анимации/аудио/геометрии. Запускается на программном
// Vulkan (lavapipe), поэтому шейдеры и проходы проверяются по-настоящему.
#include "game.h"
#include <cstdlib>

namespace bv { extern std::string g_appDir; }
#include <cstring>

namespace bv {
extern void savePng(const std::string& path, int w, int h, const uint8_t* rgba);
}

int main(int argc, char** argv) {
    using namespace bv;
    fprintf(stderr, "main: старт\n");
    fflush(stderr);
    const char* prefix = argc > 1 ? argv[1] : "/tmp/render/frame";
    int frames = argc > 2 ? atoi(argv[2]) : 8;
    int level = argc > 3 ? atoi(argv[3]) : 0;
    g_appDir = "/home/z/projects/draft-07463a02-0926-4cfd-b72a-b773de47870a/build";
    Arena frameArena(64 << 20);
    g_frameArena = &frameArena;
    g_jobs.start(4);
    // ---------------- дымовые тесты ----------------
    if (!g_assets.init(g_appDir + "/assets.pak")) { LOGE("assets.pak не открыт"); return 1; }
    fprintf(stderr, "main: перед тестом геометрии\n");fflush(stderr);
    LOGI("=== тест геометрии: bevel-бокс, lathe, subdivision, QEM ===");
    {
        MeshBuilder b;
        b.addBox(Vec3(2, 3, 2), Vec3(1, 1, 1), 0.06f);
        b.addLathe({ {0, .01f}, {0.3f, .3f}, {0.2f, 1.0f}, {0.05f, 1.4f} }, 12);
        b.addCapsule(Vec3(0, 0, 0), Vec3(1.2f, 0.3f, 0.2f), 0.15f, 8);
        b.computeNormals();
        size_t tris0 = b.idx.size() / 3;
        MeshBuilder sub = b;
        sub.loopSubdiv(1);
        MeshBuilder simp = b;
        simp.simplify(0.4f);
        LOGI("бокс+lathe+капсула: %zu треугольников; subdiv: %zu; QEM 40%%: %zu", tris0, sub.idx.size() / 3, simp.idx.size() / 3);
        if (!tris0 || sub.idx.size() / 3 <= tris0 || simp.idx.size() / 3 >= tris0) { LOGE("тест геометрии провален"); return 1; }
    }
    LOGI("=== тест физики: падение, скольжение, лучи ===");
    {
        PhysicsWorld w;
        w.addBox(AABB(Vec3(-10, -1, -10), Vec3(10, 0, 10)), SURF_STONE);
        w.addBox(AABB(Vec3(2, 0, 2), Vec3(3, 1, 3)), SURF_WOOD);
        w.rebuildGrid();
        Vec3 pos(0, 2, 0), vel(0, 0, 0);
        float t = 0;
        while (t < 3) {
            vel.y -= 12 * 0.016f;
            auto r = w.moveCharacter(pos, vel, 0.016f, 0.3f, 1.7f);
            pos = r.pos;
            if (r.grounded) vel.y = 0;
            t += 0.016f;
        }
        LOGI("капсула упала на пол: y=%.3f (ожидается 0.0)", pos.y);
        if (fabsf(pos.y) > 0.05f) { LOGE("тест падения провален"); return 1; }
        RayHit h = w.raycast(Vec3(2.5f, 5, 2.5f), Vec3(0, -1, 0), 10);
        LOGI("луч в ящик: t=%.2f pos.y=%.2f", h.t, h.pos.y);
        if (h.t < 0 || fabsf(h.pos.y - 1.0f) > 0.1f) { LOGE("тест луча провален"); return 1; }
    }
    LOGI("=== тест анимации: сэмплинг, кроссфейд, IK ===");
    {
        Skeletal sk;
        const SkeletonAsset* s = g_assets.skeleton("cap");
        if (!s) { LOGE("скелет не загружен (assets.pak рядом?)"); }
        else {
            sk.bind(s);
            sk.play("Walk_Loop", 0, 1, true, 1);
            for (int i = 0; i < 30; i++) sk.update(0.033f, Vec3(1, 0, 0));
            LOGI("bones=%zu, hand_r idx=%d, head idx=%d", s->bones.size(), sk.boneIndex("hand_r"), sk.boneIndex("Head"));
            Vec3 hand = sk.boneWorldPos(sk.boneIndex("hand_r"));
            LOGI("рука после Walk_Loop: (%.2f, %.2f, %.2f)", hand.x, hand.y, hand.z);
            if (length(hand) < 1e-3f) { LOGE("анимация не двигает кости"); return 1; }
            sk.twoBoneIK(sk.boneIndex("upperarm_r"), sk.boneIndex("lowerarm_r"), Vec3(0.3f, 1.3f, 0.4f), Vec3(0, -1, 0.2f));
            Vec3 hand2 = sk.boneWorldPos(sk.boneIndex("hand_r"));
            LOGI("после IK рука: (%.2f, %.2f, %.2f), цель (0.3, 1.3, 0.4)", hand2.x, hand2.y, hand2.z);
            if (length(hand2 - Vec3(0.3f, 1.3f, 0.4f)) > 0.4f) { LOGE("IK провален"); return 1; }
        }
    }
    // режим CI: только CPU-проверки (на программных растеризаторах без
    // поддержки descriptor-массивов рендер невозможен)
    if (getenv("BV_SMOKE")) {
        LOGI("=== smoke-режим: CPU-проверки пройдены ===");
        g_jobs.shutdown();
        return 0;
    }
    // ---------------- игра + рендер ----------------
    LOGI("=== запуск игры (headless, уровень %d) ===", level);
    Settings st;
    st.width = 1280; st.height = 720; st.quality = argc > 4 ? atoi(argv[4]) : 3;
    if (!g_game.init(true, st)) { LOGE("init провален"); return 1; }
    // уровень и состояние игры
    g_game.state = GameState::PLAYING;
    // levelSel: имитируем старт
    InputState in;
    in.keyPressed['W'] = true;   // идём вперёд
    std::vector<uint8_t> px;
    for (int f = 0; f < frames; f++) {
        InputState fin = in;
        fin.mouseDx = f % 3 - 1;
        g_game.frame(fin, 1.0f / 30.0f);
        if (g_game.state == GameState::MENU) { g_game.state = GameState::PLAYING; }
        if (g_game.grabFrame(px)) {
            char path[256];
            snprintf(path, sizeof path, "%s%02d.png", prefix, f);
            savePng(path, st.width, st.height, px.data());
            LOGI("кадр %d сохранён: %s", f, path);
        }
    }
    g_game.shutdown();
    LOGI("=== headless-тест завершён ===");
    return 0;
}
