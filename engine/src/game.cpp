#include "game.h"
#include <fstream>
#include <sstream>

namespace bv {

Game g_game;

// название, урон, темп, магазин, перезарядка, дробь, разброс, ствол, отдача, прицел, авто, модель, звук, хват1, хват2, zoom
const WeaponDef WPN_DEFS[] = {
    { "M4", 34, .11f, 30, 1.8f, 1, .02f, .34f, 1.0f, 1, 1, "m4", "ar", Vec3(0, 0.05f, 0.1f), Vec3(-0.02f, 0.02f, 0.18f), 55 },
    { "MP5", 22, .07f, 35, 1.5f, 1, .045f, .16f, 0.6f, 1, 1, "smg", "smg", Vec3(0, 0.04f, 0.08f), Vec3(-0.02f, 0.02f, 0.14f), 60 },
    { "Mossberg 500", 20, .8f, 8, 2.2f, 8, .1f, .42f, 2.5f, 0, 0, "shotgun", "pump", Vec3(0, 0.04f, 0.1f), Vec3(-0.02f, 0.02f, 0.2f), 62 },
    { "Glock 17", 34, .28f, 15, 1.2f, 1, .015f, .06f, 1.1f, 0, 0, "pistol", "glock", Vec3(0, 0.03f, 0.02f), Vec3(0, 0, 0), 62 },
    { "AWP", 150, 1.3f, 5, 3.0f, 1, .001f, .62f, 3.0f, 2, 0, "sniper", "bolt", Vec3(0, 0.05f, 0.1f), Vec3(-0.02f, 0.02f, 0.22f), 24 },
    { "AK-74", 38, .11f, 30, 2.0f, 1, .025f, .34f, 1.3f, 1, 1, "ak", "ak", Vec3(0, 0.05f, 0.1f), Vec3(-0.02f, 0.02f, 0.18f), 55 },
    { "RPG-7", 160, 2.0f, 1, 4.0f, 1, .01f, .5f, 3.0f, 0, 0, "rpg", "ar", Vec3(0, 0.06f, 0.12f), Vec3(0, 0, 0), 60 },
};
const int N_WEAPONS = (int)(sizeof(WPN_DEFS) / sizeof(WPN_DEFS[0]));
static const char* CHAR_NAMES[6] = { "cap", "shades", "goggles", "nvg", "elder", "farmer" };

// ---------------------------------------------------------------- настройки
void Settings::save(const std::string& path) {
    std::ofstream f(path);
    f << "width=" << width << "\nheight=" << height << "\nfullscreen=" << fullscreen << "\nquality=" << quality
        << "\nautoquality=" << autoQuality
        << "\nsensitivity=" << sensitivity << "\nfov=" << fovBase << "\ndynamicres=" << dynamicRes << "\nvolume=" << volume << "\n";
}
void Settings::load(const std::string& path) {
    std::ifstream f(path);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "width") width = atoi(v.c_str());
        else if (k == "height") height = atoi(v.c_str());
        else if (k == "fullscreen") fullscreen = atoi(v.c_str()) != 0;
        else if (k == "quality") quality = clampi(atoi(v.c_str()), 0, 3);
        else if (k == "autoquality") autoQuality = atoi(v.c_str()) != 0;
        else if (k == "sensitivity") sensitivity = (float)atof(v.c_str());
        else if (k == "fov") fovBase = (float)atof(v.c_str());
        else if (k == "dynamicres") dynamicRes = atoi(v.c_str()) != 0;
        else if (k == "volume") volume = atoi(v.c_str());
    }
}

// ---------------------------------------------------------------- init
bool Game::init(bool headless, const Settings& s) {
    headless_ = headless;
    settings = s;
    settings.save(appDir() + "/settings.ini");
    if (g_assets.raw("mesh/cap_hi.bcm") == nullptr && !g_assets.init(appDir() + "/assets.pak")) { LOGE("assets.pak не найден"); return false; }
    g_r.quality().applyProfile(settings.quality);
    g_r.dynamicRes = settings.dynamicRes;
    g_r.autoQuality = settings.autoQuality;
    LOGI("init: рендерер...");
    if (!g_r.init(settings.width, settings.height, headless)) { LOGE("init: рендерер не стартовал"); return false; }
    if (settings.autoQuality) settings.quality = g_r.quality().profile;   // синхронизируем меню с автопрофилем
    LOGI("init: рендерер готов (GPU: %s)", g_r.gpuName());
    // материалы мира
    matWall = g_r.createMaterialFromAsset("brick", Vec4(1, 1, 1, 0), Vec4(0.45f, 1, 0, 1), Vec4(0.12f, 0, 3, 0));
    matFloor = g_r.createMaterialFromAsset("concrete", Vec4(1, 1, 1, 0), Vec4(0.5f, 1, 0, 1), Vec4(0.15f, 0, 3, 0));
    matDoor = g_r.createMaterialFromAsset("wood_planks", Vec4(1, 1, 1, 0), Vec4(0.4f, 1, 0, 1), Vec4(0.1f, 0, 1, 0));
    matCrate = g_r.createMaterialFromAsset("wood", Vec4(1, 1, 1, 0), Vec4(0.5f, 1, 0, 1), Vec4(0.08f, 0, 3, 0));
    matMetal = g_r.createMaterialFromAsset("rustmetal", Vec4(1, 1, 1, 0), Vec4(0.4f, 1, 0, 1), Vec4(0.1f, 0, 3, 0));
    // материалы персонажей (tint по tmask)
    struct CharTint { Vec3 c; float amt; } tints[3] = { { Vec3(0.05f, 0.06f, 0.05f), 0.9f }, { Vec3(0.55f, 0.48f, 0.33f), 0.85f }, { Vec3(0.24f, 0.26f, 0.29f), 0.92f } };
    for (int i = 0; i < 6; i++) {
        charMeshHi[i] = g_r.addMeshFromAsset(std::string(CHAR_NAMES[i]) + "_hi", true);
        charMeshLo[i] = g_r.addMeshFromAsset(std::string(CHAR_NAMES[i]) + "_lo", true);
        g_r.createMaterialFromAsset(CHAR_NAMES[i], Vec4(tints[i % 3].c, tints[i % 3].amt), Vec4(1, 1, 1, 1), Vec4(0.3f, 0, 8, 0));
    }
    medMat_ = g_r.createMaterialFromAsset("fabric", Vec4(0.2f, 1.2f, 0.3f, 0), Vec4(1, 1, 1, 1), Vec4(0, 1, 32, 0));
    // оружие
    const char* gunNames[7] = { "m4", "ak", "pistol", "shotgun", "smg", "sniper", "rpg" };
    for (int i = 0; i < 7; i++) {
        // модели оружия состоят из партов с несколькими материалами: собираем через .bgn
        gunMeshIds[i] = loadGunModel(gunNames[i], matGunMats[i]);
    }
    // двери
    {
        MeshBuilder d;
        d.addBox(Vec3(1.1f, 2.1f, 0.05f), Vec3(0.45f, 0.45f, 0.45f), 0.015f);
        // ручка
        d.addLathe({ {0, .01f}, {0.02f, .01f}, {0.02f, .07f}, {0, .08f} }, 8);
        d.transform(Mat4::translation(Vec3(0.95f, 1.0f, 0.06f)));
        meshDoor = g_r.addProceduralMesh(d);
    }
    LOGI("init: материалы и меши готовы");
    armsSkel.bind(g_assets.skeleton("arms"));
    if (!headless) { LOGI("init: аудио..."); g_audio.init(); }
    LOGI("init: игра готова");
    return true;
}

void Game::shutdown() {
    g_audio.shutdown();
    g_r.shutdown();
    g_vk.shutdown();
}

// загрузка составной модели оружия из .bgn (парта + материалы)
int Game::loadGunModel(const std::string& gun, int& firstMat) {
    size_t sz;
    LOGI("оружие: %s", gun.c_str());
    uint8_t* data = (uint8_t*)g_assets.raw("gun/" + gun + ".bgn", &sz);
    if (!data) return -1;
    uint32_t matCount, partCount;
    memcpy(&matCount, data, 4); memcpy(&partCount, data + 4, 4);
    // имена текстур
    std::vector<std::string> names(matCount);
    std::vector<int> matIds;
    for (uint32_t i = 0; i < matCount; i++) {
        char c[65], n[65], r[65];
        memcpy(c, data + 8 + (size_t)i * 192, 64);
        memcpy(n, data + 8 + (size_t)i * 192 + 64, 64);
        memcpy(r, data + 8 + (size_t)i * 192 + 128, 64);
        auto z = [](const char* s) { return std::string(s); };
        names[i] = z(c);
        std::string base = names[i];
        for (const char* suf : { "_c", "_n", "_r" }) {
            size_t p2 = base.rfind(suf);
            if (p2 != std::string::npos && p2 + 2 == base.size()) base = base.substr(0, p2);
        }
        matIds.push_back(g_r.createMaterialFromAsset(base, Vec4(1, 1, 1, 0), Vec4(1, 1, 1, 1), Vec4(0.5f, 0, 0, 0)));
    }
    gunMatIds_ = matIds;
    uint8_t* p = data + 8 + matCount * 192;
    int firstMesh = -1;
    for (uint32_t i = 0; i < partCount; i++) {
        uint32_t matIdx, mag, partIdx;
        memcpy(&matIdx, p, 4); memcpy(&mag, p + 4, 4); memcpy(&partIdx, p + 8, 4);
        (void)partIdx;
        // депакетируем меш: glm формат через assets (используем тот же декодер)
        // секция: 12 байт + mesh blob
        uint32_t header[3]; memcpy(header, p + 12, 4); memcpy(header + 1, p + 16, 4); memcpy(header + 2, p + 20, 4);
        uint32_t vc = header[0], ic = header[1];
        if (vc > 100000 || ic > 400000) { LOGW("парт %s/%u мусорный (%u/%u)", gun.c_str(), i, vc, ic); return firstMesh; }
        size_t blobSz = 36 + (size_t)vc * (24 + (header[2] ? 8 : 0)) + (size_t)ic * (vc < 65536 ? 2 : 4);
        // временно регистрируем blob как меш
        static int fakeId = 0;
        std::string fakeName = "gunpart_" + std::to_string(fakeId++);
        // сохраняем blob в assets как entry (простой способ: через временный mesh-парсер)
        extern int addMeshFromBlob(const void* blob, size_t size, const std::string& name);
        int meshId = addMeshFromBlob(p + 12, blobSz, fakeName);
        if (meshId >= 0) {
            if (firstMesh < 0) firstMesh = meshId;
            GunPart gpp{ meshId, matIdx < matIds.size() ? matIds[matIdx] : matIds[0], (int)mag }; gunParts_.push_back(gpp);
        }
        p += 12 + blobSz;
    }
    return firstMesh;
}

// ---------------------------------------------------------------- уровни
bool Game::loadLevel(int idx) {
    curLevel_ = idx;
    // физика/уровень заново
    level_.phys = &g_physics;
    level_.phys->bodies.clear();
    Rng lrng(1000 + idx * 77);
    level_.generate(idx, lrng);
    level_.bake();
    playerPos = level_.playerSpawn;
    playerVel = Vec3();
    health = 100;
    kills = 0;
    wave = 0;
    // оружие игрока: M4 + пистолет + дробовик
    weapons[0] = { 0, WPN_DEFS[0].mag, 120 };
    weapons[1] = { 3, WPN_DEFS[3].mag, 60 };
    weapons[2] = { 2, WPN_DEFS[2].mag, 32 };
    curWeapon = 0;
    fireCd = 0; reloadT = 0;
    grenades = 2;
    // враги
    enemies.clear();
    pickups.clear();
    int n = level_.kind_ == 0 ? 8 : level_.kind_ == 1 ? 10 : 0;
    for (int i = 0; i < n && i < (int)level_.enemySpawns.size(); i++) spawnEnemy(level_.enemySpawns[i % level_.enemySpawns.size()], false);
    enemiesLeft = n;
    // аптечки
    for (Vec3 p : level_.pickupSpots) pickups.push_back({ p, (int)(p.x) % 2, false, -1 });
    levelMesh_ = level_.bakedMesh;
    state = GameState::PLAYING;
    setMsg(level_.kind_ == 0 ? "Зачистить помещение" : level_.kind_ == 1 ? "Пережить ночь" : "Огневой рубеж", 4);
    return true;
}

void Game::spawnEnemy(Vec3 pos, bool zombie) {
    Enemy e;
    e.pos = pos + Vec3(0, 0.1f, 0);
    e.zombie = zombie;
    e.hp = zombie ? 80 : 100;
    e.charIdx = zombie ? 4 + (rng.u32() % 2) : (rng.u32() % 4);
    e.gunModel = rng.u32() % 2;
    e.skel.bind(g_assets.skeleton(CHAR_NAMES[e.charIdx]));
    e.skel.play(zombie ? "Zombie_Idle_Loop" : "Idle_Loop", 0, 1, true, 1);
    enemies.push_back(std::move(e));
    Enemy& ref = enemies.back();
    ref.instanceId = g_r.addInstance(charMeshHi[ref.charIdx], g_r.materialByName(CHAR_NAMES[ref.charIdx]), Mat4::identity(), 1, 0);
    if (!zombie) {
        ref.gunInstance = g_r.addInstance(gunMeshIds[ref.gunModel ? 0 : 3], matGunMats[ref.gunModel ? 0 : 3], Mat4::identity(), 1, 0);
    }
}

// ---------------------------------------------------------------- главный кадр
void Game::frame(InputState& in, float dt) {
    input = in;
    time_ += dt;
    g_r.setPerfDt(dt);   // для динамического разрешения
    if (curLevel_ < 0 && state != GameState::MENU) loadLevel(0);
    if (state == GameState::MENU) {
        processMenuInput(in);
        if (quit_) return;
        if (curLevel_ < 0) { loadLevel(0); state = GameState::MENU; }
        menuCam();
        g_r.beginFrame(cam);
        fillCamera();
        addSceneInstances(true);
        renderMenu(in);
        g_r.endFrame();
        if (!headless_) g_r.present();
        return;
    }
    if (state == GameState::PAUSED) {
        if (in.keyPressed[VK_P()]) state = GameState::PLAYING;
        if (in.keyPressed[VK_Q()]) { state = GameState::MENU; }
        renderPausedFrame();
        return;
    }
    // PLAYING / DEAD / WIN
    if (in.keyPressed[VK_P()]) state = GameState::PAUSED;
    updatePlayer(in, dt);
    updateWeapon(in, dt);
    updateEnemies(dt);
    updateDoors(dt);
    updateViewmodel(dt);
    for (Pickup& p : pickups) p.bobT += dt;
    // трассеры
    for (Tracer& t : tracers_) t.t -= dt;
    tracers_.erase(std::remove_if(tracers_.begin(), tracers_.end(), [](const Tracer& t) { return t.t <= 0; }), tracers_.end());
    msgTimer -= dt;
    damageFlash = std::max(0.f, damageFlash - dt * 1.5f);
    renderWorld();
    renderHUD();
    g_r.endFrame();
    if (!headless_) g_r.present();
}

// меню: камера вращается вокруг сцены
void Game::menuCam() {
    float a = time_ * 0.1f;
    Vec3 pos = playerPos + Vec3(cosf(a) * 5, 2.2f, sinf(a) * 5);
    Mat4 view = Mat4::identity();
    Vec3 at = playerPos + Vec3(0, 1.2f, 0);
    Vec3 f = normalize(at - pos);
    Vec3 r = normalize(cross(f, Vec3(0, 1, 0)));
    Vec3 u = cross(r, f);
    Mat4 rot = Mat4::identity();
    rot.m[0] = r.x; rot.m[1] = u.x; rot.m[2] = -f.x;
    rot.m[4] = r.y; rot.m[5] = u.y; rot.m[6] = -f.y;
    rot.m[8] = r.z; rot.m[9] = u.z; rot.m[10] = -f.z;
    Mat4 tr = Mat4::translation(pos * -1);
    view = rot * tr;
    Mat4 proj = Mat4::perspective(rad(60), (float)settings.width / settings.height, 0.05f, 120);
    cam.view = view; cam.proj = proj;
    cam.viewProj = proj * view;
    cam.invViewProj = cam.viewProj.inverse();
    cam.prevViewProj = cam.viewProj;
}

void Game::renderPausedFrame() {
    g_r.beginFrame(cam);
    fillCamera();
    addSceneInstances(false);
    g_r.uiRect(0, 0, (float)settings.width, (float)settings.height, Vec4(0, 0, 0, 0.6f));
    renderHUD();
    g_r.endFrame();
    g_r.present();
}

Vec3 Game::eyePos() {
    float h = crouch ? 1.15f : 1.62f;
    return playerPos + Vec3(0, h, 0);
}

Mat4 Game::cameraMatrix() {
    Vec3 e = eyePos();
    // bodycam: крепление на груди — лёгкий наклон и запаздывание
    Mat4 rot = Mat4::rotationY(-yaw) * Mat4::rotationX(-pitch);
    Vec3 sway(swayX.x * 0.03f, swayY.x * 0.02f, 0);
    Mat4 tr = Mat4::translation(e + Vec3(0, -0.12f, 0) + sway);
    Mat4 tilt = Mat4::rotationZ(camRoll.x * 0.15f) * Mat4::rotationX(0.035f);
    return rot * tilt * tr;
}

void Game::fillCamera() {
    float aspect = (float)settings.width / settings.height;
    float fov = settings.fovBase * (1 - adsBlend * (WPN_DEFS[weapons[curWeapon].def].fov / settings.fovBase - 1) * 0.0f);
    float targetFov = lerpf(settings.fovBase, WPN_DEFS[weapons[curWeapon].def].fov, adsBlend);
    cam.proj = Mat4::perspective(rad(targetFov), aspect, 0.05f, 120, true);
    Mat4 viewM = cameraMatrix();
    cam.view = viewM;
    cam.viewProj = cam.proj * viewM;
    cam.invViewProj = cam.viewProj.inverse();
    Vec3 sunDir = level_.kind_ == 1 ? Vec3(0.35f, 0.5f, 0.2f) : Vec3(0.4f, 0.8f, 0.3f);
    if (level_.kind_ == 0) sunDir = Vec3(0.5f, 0.9f, 0.25f);
    cam.sunDir = sunDir;
    cam.sunColor = level_.kind_ == 1 ? Vec3(0.5f, 0.62f, 0.85f) : Vec3(1, 0.93f, 0.82f);
    cam.sunIntensity = level_.kind_ == 1 ? 0.35f : 1.6f;
    cam.ambient = level_.kind_ == 0 ? 0.5f : 0.6f;
    cam.fogDensity = level_.kind_ == 0 ? 0.045f : level_.kind_ == 1 ? 0.03f : 0.02f;
    cam.fogHeight = 1;
    cam.rain = level_.kind_ == 1 ? 1 : 0;
    cam.distortion = 0.9f;
    cam.chroma = 1;
    cam.time = time_;
    cam.zNear = 0.05f;
    cam.zFar = 120;
    cam.frameIndex = time_;
    // CSM
    Vec3 lightDir = -sunDir;
    float splits[5] = { 0, 8, 22, 50, 110 };
    for (int c = 0; c < 4; c++) {
        float zn = splits[c], zf = splits[c + 1];
        // ортографическая камера вокруг игрока
        Vec3 center = eyePos() + normalize(Vec3(sunDir.x, 0, sunDir.z)) * (zn + zf) * 0.4f;
        float ext = 8 + c * 14;
        Mat4 lightView = Mat4::identity();
        Vec3 f = lightDir;
        Vec3 r = normalize(cross(Vec3(0, 1, 0), f));
        Vec3 u = cross(f, r);
        Mat4 rot = Mat4::identity();
        rot.m[0] = r.x; rot.m[1] = u.x; rot.m[2] = -f.x;
        rot.m[4] = r.y; rot.m[5] = u.y; rot.m[6] = -f.y;
        rot.m[8] = r.z; rot.m[9] = u.z; rot.m[10] = -f.z;
        Mat4 tr = Mat4::translation(center * -1);
        Mat4 ortho = Mat4::ortho(-ext, ext, -ext, ext, -40, 60);
        cam.shadowVP[c] = ortho * rot * tr;
    }
}

void Game::addSceneInstances(bool menuMode) {
    skinListCache_.clear();
    // статика уровня: instances уже добавлены в loadLevel через level_.bake? — уровень пишет мешы через addProceduralMesh,
    // инстанс одного большого меша:
    if (levelMesh_ >= 0) {
        static Mat4 id = Mat4::identity();
        g_r.addInstance(levelMesh_, matFloor, id, 0);
    }
    // двери
    for (size_t i = 0; i < level_.doors.size(); i++) {
        DoorDef& d = level_.doors[i];
        Vec3 fwd = Vec3(cosf(d.yawBase * BV_DEG), 0, sinf(d.yawBase * BV_DEG));
        Vec3 side = Vec3(-fwd.z, 0, fwd.x);
        float a = d.angle * BV_DEG;
        Vec3 dir = fwd * cosf(a) + side * sinf(a);
        Mat4 m = Mat4::rotationY(-(d.yawBase * BV_DEG + a)) * Mat4::translation(d.hinge);
        g_r.addInstance(meshDoor, matDoor, m, 0, (uint32_t)i);
    }
    // враги
    for (Enemy& e : enemies) {
        if (!e.alive) continue;
        Mat4 m = Mat4::translation(e.pos) * Mat4::rotationY(-e.yaw);
        g_r.addInstance(charMeshHi[e.charIdx], g_r.materialByName(CHAR_NAMES[e.charIdx]), m, 1, 0);
        g_r.setInstanceUserData(e.instanceId, (uint32_t)e.instanceId * 8000);
        skinListCache_.push_back({ (uint32_t)e.instanceId, g_r.meshSkinSrc(charMeshHi[e.charIdx]), g_r.meshVertexCount(charMeshHi[e.charIdx]), (uint32_t)e.instanceId * 8000 });
        // палитра костей
        g_r.setSkinPalette(e.instanceId, e.skel.palette.data(), (int)e.skel.palette.size());
        if (e.gunInstance >= 0) {
            // оружие в руке: у груди
            Vec3 gunPos = e.pos + Mat4::rotationY(-e.yaw).transformDir(Vec3(0.15f, 1.25f, 0.35f));
            Mat4 gm = Mat4::translation(gunPos) * Mat4::rotationY(-e.yaw + BV_PI * 0.5f) * Mat4::scaling(Vec3(1));
            g_r.addInstance(gunMeshIds[e.gunModel ? 0 : 3], matGunMats[e.gunModel ? 0 : 3], gm, 0, 0);
        }
    }
    // аптечки (мелкие боксы с эмиссией)
    for (Pickup& p : pickups) {
        if (p.taken) continue;
        static int medMesh = -1;
        if (medMesh < 0) {
            MeshBuilder mb;
            mb.addBox(Vec3(0.3, 0.18, 0.22), Vec3(1, 1, 1), 0.02f);
            medMesh = g_r.addProceduralMesh(mb);
        }
        Mat4 m = Mat4::translation(p.pos + Vec3(0, 0.5f + sinf(p.bobT * 2) * 0.05f, 0)) * Mat4::rotationY(p.bobT);
        g_r.addInstance(medMesh, medMat_, m, 0);
        g_r.addLight(p.pos + Vec3(0, 0.55f, 0), Vec3(0.2f, 1.2f, 0.3f), 2.5f, 1.5f);
    }
    // лампы уровня
    for (Vec3 l : level_.lampLights) g_r.addLight(l, Vec3(1, 0.85f, 0.6f), 9, 2.2f);
    // гильзы/физтела
    for (const PhysBody& b : g_physics.bodies) {
        if (!b.active) continue;
        Mat4 m = Mat4::translation(b.pos) * Mat4::rotationY(b.yaw);
        if (b.mesh >= 0) g_r.addInstance(b.mesh, b.material, m, 0);
    }
}

void Game::renderWorld() {
    g_r.beginFrame(cam);
    fillCamera();
    addSceneInstances(false);
    // вьюмодель (руки+оружие)
    pushViewmodel();
    // частицы (дождь, пыль, удары)
    emitFrameParticles();
    g_r.addInstance(levelMesh_, matFloor, Mat4::identity(), 0);
    g_r.endFrame();
}

void Game::pushViewmodel() {
    // инстансы уже добавлены в updateViewmodel
}

PhysicsWorld g_physics;

int addMeshFromBlob(const void* blob, size_t size, const std::string& name) {
    (void)name;
    return g_r.addMeshFromBlob(blob, size);
}

}  // namespace bv
