#include "level.h"
#include <set>

namespace bv {

// ------------------------------------------------------------------ пропсы
namespace props {

void crate(MeshBuilder& b, Vec3 pos, Vec3 size, float yaw) {
    MeshBuilder c;
    c.addBox(size, Vec3(0.5, 0.5, 0.5), 0.02f);
    // планки
    c.transform(Mat4::translation(pos) * Mat4::rotationY(yaw));
    b.mergeFrom(c);
}
void barrel(MeshBuilder& b, Vec3 pos, float r, float h) {
    MeshBuilder c;
    std::vector<Vec2> prof = { {0, .001f}, {r * .95f, 0}, {r, h * .08f}, {r, h * .9f}, {r * .95f, h}, {0, h} };
    // кольца жёсткости
    c.addLathe({ {0, .001f}, {r * .98f, 0}, {r, h * .06f}, {r, h * .47f}, {r * 1.04f, h * .5f}, {r, h * .53f}, {r, h * .94f}, {r * .95f, h}, {0, h} }, 20);
    c.transform(Mat4::translation(pos));
    b.mergeFrom(c);
}
void shelf(MeshBuilder& b, Vec3 pos, Vec3 size, float yaw) {
    MeshBuilder c;
    float th = 0.03f;
    int shelves = std::max(2, (int)(size.y / 0.45f));
    for (int i = 0; i <= shelves; i++) {
        c.addBox(Vec3(size.x, th, size.z), Vec3(0.7, 0.7, 0.7), 0.008f);
        c.transform(Mat4::translation(Vec3(0, i * (size.y - th) / shelves, 0)));
        b.mergeFrom(c);
    }
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        MeshBuilder leg;
        leg.addBox(Vec3(0.05, size.y, 0.05), Vec3(1, 1, 1), 0.008f);
        leg.transform(Mat4::translation(Vec3(sx * (size.x * .5f - 0.03f), size.y * .5f, sz * (size.z * .5f - 0.03f))));
        b.mergeFrom(leg);
    }
    b.mergeFrom(c, Mat4::translation(pos) * Mat4::rotationY(yaw));
}
void table(MeshBuilder& b, Vec3 pos, Vec3 size) {
    MeshBuilder c;
    c.addBox(Vec3(size.x, 0.04, size.z), Vec3(0.6, 0.6, 0.6), 0.01f);
    c.transform(Mat4::translation(Vec3(0, size.y, 0)));
    b.mergeFrom(c);
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        MeshBuilder leg;
        leg.addBox(Vec3(0.06, size.y, 0.06), Vec3(1, 1, 1), 0.01f);
        leg.transform(Mat4::translation(Vec3(sx * (size.x * .5f - 0.05f), size.y * .5f, sz * (size.z * .5f - 0.05f))));
        b.mergeFrom(leg);
    }
    b.mergeFrom(c, Mat4::translation(pos));
}
void pipeRun(MeshBuilder& b, Vec3 a, Vec3 b2, float r) {
    MeshBuilder c;
    std::vector<Vec3> path = { a, Vec3((a.x + b2.x) * .5f, (a.y + b2.y) * .5f, (a.z + b2.z) * .5f), b2 };
    c.addPipe(path, r, 10);
    b.mergeFrom(c);
}
void lampFixture(MeshBuilder& b, Vec3 pos, bool hanging) {
    MeshBuilder c;
    if (hanging) {
        c.addCylinder(pos + Vec3(0, 0.6f, 0), pos, 0.01f, 0.01f, 6, false);
        c.addLathe({ {0, .02f}, {0.05f, .02f}, {0.14f, .1f}, {0.17f, .18f}, {0.02f, .2f} }, 14);
        c.transform(Mat4::translation(pos));
    } else {
        MeshBuilder arm;
        arm.addCylinder(pos + Vec3(0.3f, 0.1f, 0), pos + Vec3(0.05f, -0.05f, 0), 0.02f, 0.02f, 8, false);
        b.mergeFrom(arm);
        c.addLathe({ {0, .02f}, {0.08f, .06f}, {0.12f, .12f}, {0.02f, .13f} }, 12);
        c.transform(Mat4::translation(pos + Vec3(0.05f, -0.06f, 0)));
    }
    b.mergeFrom(c);
}
void radiator(MeshBuilder& b, Vec3 pos, float yaw) {
    MeshBuilder c;
    for (int i = 0; i < 12; i++) {
        c.addBox(Vec3(0.06, 0.5, 0.1), Vec3(1.2, 1.2, 1.2), 0.01f);
        c.transform(Mat4::translation(Vec3(i * 0.075f, 0.3, 0)));
        b.mergeFrom(c);
    }
    b.mergeFrom(c, Mat4::translation(pos) * Mat4::rotationY(yaw));
}
void chair(MeshBuilder& b, Vec3 pos, float yaw) {
    MeshBuilder c;
    c.addBox(Vec3(0.42, 0.04, 0.42), Vec3(0.8, 0.8, 0.8), 0.01f);
    c.transform(Mat4::translation(Vec3(0, 0.45, 0)));
    b.mergeFrom(c);
    MeshBuilder back;
    back.addBox(Vec3(0.42, 0.5, 0.04), Vec3(0.8, 0.8, 0.8), 0.01f);
    back.transform(Mat4::translation(Vec3(0, 0.7, -0.19)));
    b.mergeFrom(back);
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        MeshBuilder leg;
        leg.addBox(Vec3(0.04, 0.45, 0.04), Vec3(1, 1, 1), 0.008f);
        leg.transform(Mat4::translation(Vec3(sx * 0.18f, 0.225f, sz * 0.18f)));
        b.mergeFrom(leg);
    }
    b.mergeFrom(c, Mat4::translation(pos) * Mat4::rotationY(yaw));
}
void facadeWindow(MeshBuilder& b, Vec3 pos, Vec2 size, float yaw, bool broken) {
    MeshBuilder c;
    // рама с переплётом
    float fw = 0.06f;
    c.addBox(Vec3(size.x, fw, 0.08), Vec3(1, 1, 1), 0.01f);
    c.transform(Mat4::translation(Vec3(0, size.y * .5f, 0)));
    b.mergeFrom(c);
    c.clear();
    c.addBox(Vec3(size.x, fw, 0.08), Vec3(1, 1, 1), 0.01f);
    c.transform(Mat4::translation(Vec3(0, -size.y * .5f, 0)));
    b.mergeFrom(c);
    for (int sx = -1; sx <= 1; sx += 2) {
        c.clear();
        c.addBox(Vec3(fw, size.y, 0.08), Vec3(1, 1, 1), 0.01f);
        c.transform(Mat4::translation(Vec3(sx * (size.x * .5f - fw * .5f), 0, 0)));
        b.mergeFrom(c);
    }
    c.clear();
    c.addBox(Vec3(0.04, size.y, 0.06), Vec3(1, 1, 1), 0.008f);
    c.transform(Mat4::translation(Vec3(0, 0, 0)));
    b.mergeFrom(c);
    b.mergeFrom(c, Mat4::translation(pos) * Mat4::rotationY(yaw));
    if (!broken) {
        // стекло
        MeshBuilder g;
        g.addBox(Vec3(size.x - fw * 2, size.y - fw * 2, 0.01), Vec3(0.5, 0.5, 0.5), 0.005f);
        g.transform(Mat4::translation(pos) * Mat4::rotationY(yaw));
        b.mergeFrom(g);
    } else {
        // осколки по краям
        MeshBuilder g;
        g.addBox(Vec3(size.x * 0.3f, size.y * 0.35f, 0.01), Vec3(0.5, 0.5, 0.5), 0.005f);
        g.transform(Mat4::translation(pos + Vec3(-size.x * 0.25f, size.y * 0.2f, 0)) * Mat4::rotationY(yaw));
        b.mergeFrom(g);
    }
}

}  // namespace props

// ------------------------------------------------------------------ генерация
void Level::addRoomBox(Vec3 mn, Vec3 mx, uint8_t surface, MeshBuilder& b, const Vec3& uvScale, float bevel) {
    MeshBuilder c;
    Vec3 size = mx - mn;
    Vec3 center = (mn + mx) * 0.5f;
    c.addBox(size, uvScale, bevel);
    c.transform(Mat4::translation(center));
    b.mergeFrom(c);
    phys->addBox(AABB(mn, mx), surface);
}

// BSP: комнаты с дверными проёмами, коридор
void Level::genInterior(Rng& rng) {
    bounds = AABB(Vec3(0, 0, 0), Vec3(42, 12, 42));
    // пол/потолок
    addRoomBox(Vec3(-0.5, -1, -0.5), Vec3(42.5, 0, 42.5), SURF_STONE, builder_, Vec3(0.55, 0.55, 0.55), 0.005f);
    addRoomBox(Vec3(-0.5, 3.4, -0.5), Vec3(42.5, 3.8, 42.5), SURF_STONE, builder_, Vec3(0.6, 0.6, 0.6), 0.005f);
    // внешние стены
    struct Wall { Vec3 mn, mx; };
    std::vector<Wall> walls;
    auto solidWall = [&](Vec3 mn, Vec3 mx) { walls.push_back({ mn, mx }); };
    // генерация комнат: сетка 5x5 ячеек по 8м, случайные слияния
    const int N = 5; const float CS = 8.0f;
    int roomId[N][N];
    int nextRoom = 0;
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) roomId[i][j] = nextRoom++;
    // слияния
    for (int m = 0; m < 8; m++) {
        int i = rng.range(0, N - 2), j = rng.range(0, N - 1);
        bool vert = rng.f() < 0.5f;
        int a = vert ? roomId[i][j] : roomId[j][i];
        int b = vert ? roomId[i + 1][j] : roomId[j][i + 1];
        for (int x = 0; x < N; x++) for (int y = 0; y < N; y++) { if (roomId[x][y] == b) roomId[x][y] = a; if (!vert && roomId[y][x] == b) roomId[y][x] = a; }
    }
    std::set<int> uniqueRooms;
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) uniqueRooms.insert(roomId[i][j]);
    // стены между ячейками (с проёмами внутри комнат)
    auto cellMin = [&](int i, int j) { return Vec3(i * CS, 0, j * CS); };
    for (int i = 0; i <= N; i++) for (int j = 0; j < N; j++) {
        // вертикальные стены
        bool edge = i == 0 || i == N;
        int ra = i > 0 ? roomId[std::min(i - 1, N - 1)][j] : -1;
        int rb = i < N ? roomId[std::min(i, N - 1)][j] : -1;
        bool opening = !edge && ra == rb;
        float x = i * CS;
        if (opening) {
            // проём двери 1.1м
            float dz = (j + 0.5f) * CS + (rng.f() - 0.5f) * 2.0f;
            solidWall(Vec3(x - 0.15f, 0, j * CS), Vec3(x + 0.15f, 3.4, dz - 0.55f));
            solidWall(Vec3(x - 0.15f, 0, dz + 0.55f), Vec3(x + 0.15f, 3.4, (j + 1) * CS));
            solidWall(Vec3(x - 0.15f, 2.1f, dz - 0.55f), Vec3(x + 0.15f, 3.4, dz + 0.55f));
            // дверная коробка + дверь
            doors.push_back({ Vec3(x, 0, dz - 0.55f), 1.1f, 2.1f, 0.05f, 0, 0, 0, 0, 0 });
        } else {
            // окно случайного размера (во внешних стенах)
            solidWall(Vec3(x - 0.2f, 0, j * CS), Vec3(x + 0.2f, 3.4, (j + 1) * CS));
        }
    }
    for (int j = 0; j <= N; j++) for (int i = 0; i < N; i++) {
        bool edge = j == 0 || j == N;
        int ra = j > 0 ? roomId[i][std::min(j - 1, N - 1)] : -1;
        int rb = j < N ? roomId[i][std::min(j, N - 1)] : -1;
        bool opening = !edge && ra == rb;
        float z = j * CS;
        if (opening) {
            float dx = (i + 0.5f) * CS + (rng.f() - 0.5f) * 2.0f;
            solidWall(Vec3(i * CS, 0, z - 0.15f), Vec3(dx - 0.55f, 3.4, z + 0.15f));
            solidWall(Vec3(dx + 0.55f, 0, z - 0.15f), Vec3((i + 1) * CS, 3.4, z + 0.15f));
            solidWall(Vec3(dx - 0.55f, 2.1f, z - 0.15f), Vec3(dx + 0.55f, 3.4, z + 0.15f));
            doors.push_back({ Vec3(dx - 0.55f, 0, z), 1.1f, 2.1f, 0.05f, 0, 0, 0, 90, 0 });
        } else {
            solidWall(Vec3(i * CS, 0, z - 0.2f), Vec3((i + 1) * CS, 3.4, z + 0.2f));
        }
    }
    for (const Wall& w : walls) addRoomBox(w.mn, w.mx, SURF_STONE, builder_, Vec3(0.4, 0.4, 0.4));
    // обстановка: по комнате — случайный набор
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) {
        Vec3 c = cellMin(i, j) + Vec3(CS * .5f, 0, CS * .5f);
        enemySpawns.push_back(c + Vec3(rng.f() * 3 - 1.5f, 0, rng.f() * 3 - 1.5f));
        patrolPoints.push_back(c);
        int roll = rng.range(0, 3);
        if (roll == 0) props::shelf(builder_, c + Vec3(-2.5f, 0, -3.4f), Vec3(2.4, 1.8, 0.5), 0);
        else if (roll == 1) props::table(builder_, c, Vec3(1.6, 0.72, 0.8));
        else if (roll == 2) props::barrel(builder_, c + Vec3(1.5f, 0, 2.5f), 0.3, 0.9);
        if (rng.f() < 0.5f) props::chair(builder_, c + Vec3(1.2f, 0, 0.8f), rng.f() * 6.28f);
        if (rng.f() < 0.3f) props::radiator(builder_, cellMin(i, j) + Vec3(0.4f, 0, CS * 0.5f), 90);
        if (rng.f() < 0.7f) lampLights.push_back(c + Vec3(0, 3.0f, 0));
        if (rng.f() < 0.25f) pickupSpots.push_back(c);
        // мусор
        for (int k = 0; k < rng.range(2, 5); k++) {
            Vec3 p = cellMin(i, j) + Vec3(rng.f() * CS, 0, rng.f() * CS);
            props::crate(builder_, p, Vec3(rng.f() * 0.3f + 0.2f, rng.f() * 0.25f + 0.15f, rng.f() * 0.3f + 0.2f), rng.f() * 3.14f);
        }
    }
    // трубы под потолком
    for (int k = 0; k < 6; k++) {
        Vec3 a(rng.f() * 40, 3.1f, rng.f() * 40), b(rng.f() * 40, 3.1f, rng.f() * 40);
        props::pipeRun(builder_, a, b, 0.06f + rng.f() * 0.05f);
    }
    // лампы
    for (Vec3 l : lampLights) props::lampFixture(builder_, l, true);
    // двери в физику после bake (коллайдеры двигающиеся)
}

void Level::genYard(Rng& rng) {
    bounds = AABB(Vec3(-40, -1, -40), Vec3(40, 22, 40));
    addRoomBox(Vec3(-40, -1, -40), Vec3(40, 0, 40), SURF_DIRT, builder_, Vec3(0.5, 0.5, 0.5), 0.004f);
    // процедурные здания по периметру: 8 фасадов
    const char* sides[4] = { "N", "S", "E", "W" };
    for (int s = 0; s < 4; s++) {
        float along = -38;
        while (along < 36) {
            float w = 8 + rng.f() * 14;
            float d = 8 + rng.f() * 8;
            float h = 7 + rng.f() * 12;
            Vec3 base;
            float yaw = 0;
            if (s == 0) base = Vec3(along + w * .5f, 0, -34 - rng.f() * 2), yaw = 0;
            else if (s == 1) base = Vec3(along + w * .5f, 0, 34 + rng.f() * 2), yaw = 0;
            else if (s == 2) base = Vec3(34 + rng.f() * 2, 0, along + w * .5f), yaw = 90;
            else base = Vec3(-34 - rng.f() * 2, 0, along + w * .5f), yaw = 90;
            // корпус: бокс с фасками
            MeshBuilder body;
            Vec3 size = yaw == 0 ? Vec3(w, h, d) : Vec3(d, h, w);
            body.addBox(size, Vec3(0.35, 0.35, 0.35), 0.06f);
            body.transform(Mat4::translation(base + Vec3(0, h * .5f, 0)));
            builder_.mergeFrom(body);
            phys->addBox(AABB(base - size * 0.5f + Vec3(0, 0, 0), base + size * 0.5f), SURF_STONE);
            // окна по фасаду
            int rows = (int)(h / 3.0f);
            int cols = (int)(w / 2.5f);
            for (int r = 1; r <= rows; r++) for (int c = 1; c <= cols; c++) {
                Vec3 wp = base + Vec3((c - (cols + 1) * .5f) * 2.5f, r * 3.0f - 1.2f, 0);
                if (yaw != 0) wp = base + Vec3(0, r * 3.0f - 1.2f, (c - (cols + 1) * .5f) * 2.5f);
                float side = yaw == 0 ? (s == 0 ? 1 : -1) : (s == 2 ? -1 : 1);
                wp += yaw == 0 ? Vec3(0, 0, side * (size.z * .5f + 0.01f)) : Vec3(side * (size.x * .5f + 0.01f), 0, 0);
                bool lit = rng.f() < 0.25f;
                props::facadeWindow(builder_, wp, Vec2(1.3f, 1.7f), yaw == 0 ? (side > 0 ? 0 : 180) : (side > 0 ? -90 : 90), !lit && rng.f() < 0.4f);
                if (lit) lampLights.push_back(wp + (yaw == 0 ? Vec3(0, 0, side * 0.3f) : Vec3(side * 0.3f, 0, 0)));
            }
            // крыша-парапет и блоки на крыше
            MeshBuilder roof;
            roof.addBox(Vec3(size.x * 0.3f, 0.8f, size.z * 0.3f), Vec3(0.5, 0.5, 0.5), 0.03f);
            roof.transform(Mat4::translation(base + Vec3(rng.f() * 2 - 1, h + 0.4f, rng.f() * 2 - 1)));
            builder_.mergeFrom(roof);
            along += w + 1.5f;
        }
    }
    // контейнеры, бочки, машины-абстракции, забор
    for (int k = 0; k < 14; k++) {
        Vec3 p(rng.f() * 50 - 25, 0, rng.f() * 50 - 25);
        if (lengthSq(p) < 36) continue;
        int t = rng.range(0, 2);
        if (t == 0) {
            props::crate(builder_, p + Vec3(0, 0.6f, 0), Vec3(2.4, 1.2, 1.2), rng.f() * 3.14f);
            phys->addBox(AABB(p - Vec3(1.2f, 0, 0.6f), p + Vec3(1.2f, 1.2f, 0.6f)), SURF_METAL);
            if (rng.f() < 0.5f) {
                props::crate(builder_, p + Vec3(0.2f, 1.8f, 0.1f), Vec3(2.4, 1.2, 1.2), rng.f() * 3.14f);
            }
        } else if (t == 1) {
            props::barrel(builder_, p + Vec3(0, 0, 0), 0.32f, 0.95f);
            phys->addBox(AABB(p - Vec3(0.35f, 0, 0.35f), p + Vec3(0.35f, 0.95f, 0.35f)), SURF_METAL);
        } else {
            props::shelf(builder_, p, Vec3(2.2f, 1.9f, 0.6f), rng.f() * 3.14f);
        }
    }
    // фонари
    for (int k = 0; k < 6; k++) {
        Vec3 p(rng.f() * 40 - 20, 0, rng.f() * 40 - 20);
        MeshBuilder pole;
        pole.addCylinder(p + Vec3(0, 0, 0), p + Vec3(0, 4.5f, 0), 0.06f, 0.08f, 8);
        builder_.mergeFrom(pole);
        props::lampFixture(builder_, p + Vec3(0, 4.4f, 0), false);
        lampLights.push_back(p + Vec3(0.05f, 4.3f, 0));
        phys->addBox(AABB(p - Vec3(0.1f, 0, 0.1f), p + Vec3(0.1f, 4.5f, 0.1f)), SURF_METAL);
    }
    // лужи: метки поверхности — в шейдере по высоте; поставим пару плоских "бетонок"
    for (int k = 0; k < 5; k++) {
        Vec3 p(rng.f() * 40 - 20, 0.005f, rng.f() * 40 - 20);
        MeshBuilder c;
        c.addPlaneY(p, 3 + rng.f() * 3, 3 + rng.f() * 3, 0.4f);
        builder_.mergeFrom(c);
    }
    enemySpawns.push_back(Vec3(12, 0, 12)); enemySpawns.push_back(Vec3(-12, 0, 12));
    enemySpawns.push_back(Vec3(12, 0, -12)); enemySpawns.push_back(Vec3(-14, 0, -14));
    enemySpawns.push_back(Vec3(0, 0, 20)); enemySpawns.push_back(Vec3(-20, 0, 0));
    for (int k = 0; k < 12; k++) patrolPoints.push_back(Vec3(rng.f() * 44 - 22, 0, rng.f() * 44 - 22));
    for (int k = 0; k < 4; k++) pickupSpots.push_back(Vec3(rng.f() * 30 - 15, 0, rng.f() * 30 - 15));
    playerSpawn = Vec3(0, 0.1f, 0);
}

void Level::genRange(Rng& rng) {
    bounds = AABB(Vec3(-2, -1, -2), Vec3(30, 10, 60));
    addRoomBox(Vec3(-2, -1, -2), Vec3(30, 0, 60), SURF_STONE, builder_, Vec3(0.6, 0.6, 0.6), 0.005f);
    addRoomBox(Vec3(-2, 4, -2), Vec3(30, 4.5f, 60), SURF_STONE, builder_, Vec3(0.6, 0.6, 0.6), 0.005f);
    addRoomBox(Vec3(-2, 0, -2), Vec3(-1.5f, 4, 60), SURF_STONE, builder_, Vec3(0.5, 0.5, 0.5));
    addRoomBox(Vec3(29.5f, 0, -2), Vec3(30, 4, 60), SURF_STONE, builder_, Vec3(0.5, 0.5, 0.5));
    addRoomBox(Vec3(-2, 0, -2), Vec3(30, 4, -1.5f), SURF_STONE, builder_, Vec3(0.5, 0.5, 0.5));
    addRoomBox(Vec3(-2, 0, 58), Vec3(30, 4, 60), SURF_STONE, builder_, Vec3(0.5, 0.5, 0.5));
    // мишени
    for (int k = 0; k < 8; k++) {
        float z = 10 + k * 6;
        MeshBuilder t;
        t.addBox(Vec3(0.6, 0.9, 0.08), Vec3(0.5, 0.5, 0.5), 0.02f);
        t.transform(Mat4::translation(Vec3(4 + (k % 4) * 5.5f, 1.5f, z)));
        builder_.mergeFrom(t);
        MeshBuilder stand;
        stand.addBox(Vec3(0.08, 1.1f, 0.08), Vec3(0.5, 0.5, 0.5), 0.01f);
        stand.transform(Mat4::translation(Vec3(4 + (k % 4) * 5.5f, 0.55f, z)));
        builder_.mergeFrom(stand);
        patrolPoints.push_back(Vec3(4 + (k % 4) * 5.5f, 0, z));
    }
    // стол и стеллажи
    props::table(builder_, Vec3(8, 0, 3), Vec3(2, 0.75f, 1));
    props::shelf(builder_, Vec3(2, 0, 4), Vec3(2.4, 2, 0.5), 0);
    for (int k = 0; k < 6; k++) lampLights.push_back(Vec3(3 + (k % 3) * 10, 3.8f, 6 + (k / 3) * 20));
    playerSpawn = Vec3(14, 0.1f, 2);
}

bool Level::generate(int kind, Rng& rng) {
    kind_ = kind;
    phys->colliders.clear();
    builder_.clear();
    doors.clear();
    enemySpawns.clear();
    patrolPoints.clear();
    lampLights.clear();
    pickupSpots.clear();
    if (kind == 0) genInterior(rng);
    else if (kind == 1) genYard(rng);
    else genRange(rng);
    return true;
}

AABB Level::doorBox(const DoorDef& d) const {
    Vec3 fwd = Vec3(cosf(d.yawBase * BV_DEG), 0, sinf(d.yawBase * BV_DEG));
    Vec3 side = Vec3(-fwd.z, 0, fwd.x);
    // дверь повёрнута на angle вокруг петли
    float a = d.angle * BV_DEG;
    Vec3 dir = fwd * cosf(a) + side * sinf(a);
    Vec3 half = Vec3(fabsf(dir.x) * d.width * .5f + fabsf(side.x) * d.thickness * .5f,
        d.height * .5f,
        fabsf(dir.z) * d.width * .5f + fabsf(side.z) * d.thickness * .5f);
    Vec3 c = d.hinge + dir * (d.width * .5f) + Vec3(0, d.height * .5f, 0);
    return AABB(c - half, c + half);
}

uint8_t Level::surfaceAt(Vec3 p) {
    if (phys) {
        RayHit h = phys->raycast(p, Vec3(0, -1, 0), 0.5f);
        if (h.t >= 0) return h.surface;
    }
    return SURF_STONE;
}

void Level::buildVoxelGrid() {
    // 128x64x128 на мир 128м: 1 воксель = 1м
    voxelData_.assign(128 * 64 * 128, 0);
    for (const Collider& c : phys->colliders) {
        Vec3 mn = maxv(c.box.mn + Vec3(64, 32, 64), Vec3(0)), mx = minv(c.box.mx + Vec3(64, 32, 64), Vec3(128, 64, 128));
        for (int z = (int)mn.z; z < (int)mx.z; z++)
            for (int y = (int)mn.y; y < (int)mx.y; y++)
                for (int x = (int)mn.x; x < (int)mx.x; x++)
                    voxelData_[y * 128 * 128 + z * 128 + x] = 255;
    }
}

void Level::bakeIrradiance() {
    // зонд GI 64x16x64, мир 128x32x128; ambient = цвет неба * видимость неба + отражение от пола
    const int W = IRR_DIMS[0], H = IRR_DIMS[1], D = IRR_DIMS[2];
    irrData_.resize(W * H * D * 4);
    Vec3 skyBase = Vec3(0.25f, 0.32f, 0.45f);
    if (kind_ == 0) skyBase = Vec3(0.06f, 0.07f, 0.09f);
    if (kind_ == 1) skyBase = Vec3(0.05f, 0.06f, 0.09f);
    struct JobCtx { int y0, y1; };
    parallelFor(H, 1, [&](int begin, int end) {
        for (int y = begin; y < end; y++) {
            for (int z = 0; z < D; z++) for (int x = 0; x < W; x++) {
                Vec3 world = Vec3((x + .5f) * (IRR_EXTENTS[0] / W) - 64, (y + .5f) * (IRR_EXTENTS[1] / H), (z + .5f) * (IRR_EXTENTS[2] / D) - 64);
                // видимость неба: лучи вверх
                float vis = 0;
                static const Vec3 dirs[10] = {
                    Vec3(0, 1, 0), Vec3(0.5, 0.7, 0), Vec3(-0.5, 0.7, 0), Vec3(0, 0.7, 0.5), Vec3(0, 0.7, -0.5),
                    Vec3(0.7, 0.4, 0.3), Vec3(-0.7, 0.4, -0.3), Vec3(0.3, 0.4, 0.7), Vec3(-0.3, 0.4, -0.7), Vec3(0.6, 0.5, -0.4) };
                for (const Vec3& d : dirs) {
                    RayHit h = phys->raycast(world, d, 30);
                    if (h.t < 0) vis += 1;
                }
                vis /= BV_ARRAYSIZE(dirs);
                Vec3 ambient = skyBase * vis;
                // отражение от ближайшей поверхности внизу
                RayHit down = phys->raycast(world, Vec3(0, -1, 0), 20);
                if (down.t >= 0) ambient += skyBase * 0.25f * (1 - down.t / 20.0f);
                int idx = (y * D + z) * W + x;
                irrData_[idx * 4] = ambient.x; irrData_[idx * 4 + 1] = ambient.y; irrData_[idx * 4 + 2] = ambient.z; irrData_[idx * 4 + 3] = 1;
            }
        }
    });
}

void Level::bake() {
    // двери: коллайдеры
    for (DoorDef& d : doors) {
        d.colliderIdx = (uint32_t)phys->colliders.size();
        phys->addBox(doorBox(d), SURF_WOOD, (uint8_t)(&d - doors.data()));
    }
    phys->rebuildGrid();
    // меши в рендерер (с LOD для больших поверхностей)
    bakedMesh = g_r.addProceduralMesh(builder_, 3000);
    // пропсы уже в builder_ (merged); коллайдеры статических ящиков уже добавлены
    buildVoxelGrid();
    bakeIrradiance();
    g_r.updateVoxelGrid(voxelData_, 128, 64, 128);
    g_r.updateIrradiance(irrData_, IRR_DIMS[0], IRR_DIMS[1], IRR_DIMS[2]);
}

}  // namespace bv
