// BODYCAM ULTRA — игровой слой: контроллер bodycam, оружие, ИИ (солдаты/зомби),
// двери, аптечки, HUD-OSD, меню, настройки (сохранение в settings.ini).
#pragma once
#include "core.h"
#include "renderer.h"
#include "physics.h"
#include "anim.h"
#include "audio.h"
#include "level.h"

namespace bv {

struct InputState {
    float mouseDx = 0, mouseDy = 0;
    bool keys[256] = {};
    bool mouse[8] = {};
    bool mousePressed[8] = {};
    bool keyPressed[256] = {};
    float wheel = 0;
    bool quit = false;
    bool uiMouseClick = false;
    Vec2 uiMouse{ 0, 0 };
};

struct WeaponDef {
    const char* name;
    float damage, interval;
    int mag;
    float reload;
    int pellets;
    float spread;
    float barrel;      // длина ствола для muzzle
    float kick;
    int scope;         // 0 нет, 1 коллиматор, 2 оптика
    int auto_ = 1;
    const char* model;
    const char* sound;
    Vec3 grip;         // точка хвата в модели оружия
    Vec3 grip2;        // вторая рука
    float fov;         // zoom при прицеливании
};

struct Weapon {
    int def = -1;
    int ammo = 0;
    int reserve = 0;
};

struct Enemy {
    Vec3 pos, vel;
    float yaw = 0, pitch = 0;
    int hp = 100;
    bool zombie = false, alive = true, alerted = false;
    Skeletal skel;
    int instanceId = -1, gunInstance = -1;
    int charIdx = 0, gunModel = 1;
    Vec3 target;
    float think = 0, shootCd = 0, burst = 0, seeTimer = 0;
    int patrolIdx = 0;
    float pain = 0;
    float ragdollDelay = -1;
    float deathAnimT = -1;
};

struct Pickup {
    Vec3 pos;
    int kind = 0;      // 0 аптечка, 1 патроны
    bool taken = false;
    float bobT = 0;
    int instance = -1;
};

enum class GameState { MENU, PLAYING, PAUSED, DEAD, WIN };

static inline int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

struct Settings {
    int width = 1280, height = 720;
    bool fullscreen = false;
    int quality = 3;              // 0..3 (0 СЛАБЫЙ ПК, 3 УЛЬТРА)
    int autoQuality = 1;          // 1 = выбирать профиль по GPU при запуске
    float sensitivity = 1.0f;
    float fovBase = 78;
    bool dynamicRes = true;
    int volume = 80;
    void save(const std::string& path);
    void load(const std::string& path);
};

class Game {
public:
    GameState state = GameState::MENU;
    bool grabFrame(std::vector<uint8_t>& rgba) { return g_r.grabFrame(rgba); }
    bool init(bool headless, const Settings& s);
    void shutdown();
    void runHeadless(const std::string& outPrefix, int frames, int level);
    // платформенный слой задаёт input и вызывает frame()
    void frame(InputState& in, float dt);
    bool wantsQuit() const { return quit_; }
    Settings settings;

private:
    // меню / состояние
    int menuSel = 0, levelSel = 0;
    bool quit_ = false;
    bool headless_ = false;
    // уровень
    Level level_;
    Rng rng{ 1234567 };
    // игрок
    Vec3 playerPos{ 4, 0.2f, 4 }, playerVel;
    float yaw = 0, pitch = 0;
    float health = 100, stamina = 100;
    bool crouch = false, sprinting = false, grounded = true;
    float bobPhase = 0, bobAmp = 0;
    Spring swayX, swayY, recoilSpring, camRoll, tiltX;
    float heartbeat = 0;
    // оружие
    Weapon weapons[3];
    int curWeapon = 0;
    float fireCd = 0, reloadT = 0, adsBlend = 0, kickBack = 0;
    int grenades = 2;
    float nadeCd = 0;
    // вьюмодель
    int armsInstance = -1, gunInstance = -1, gunDef = -1;
    Skeletal armsSkel;
    Vec3 gunLocalPos, gunLocalRotEuler;
    Spring gunSwayX, gunSwayY, gunSwayZ;
    float reloadAnim = -1;
    // враги и объекты
    std::vector<Enemy> enemies;
    std::vector<Pickup> pickups;
    // материалы/меши
    int matWall = -1, matFloor = -1, matDoor = -1, matCrate = -1, matMetal = -1, matGunMats[7] = {};
    int meshDoor = -1;
    int charMeshHi[6] = {}, charMeshLo[6] = {};
    int gunMeshIds[7] = {};
    // камеры/рендер
    CameraParams cam;
    float time_ = 0;
    int wave = 0, enemiesLeft = 0;
    float msgTimer = 0;
    std::string msg;
    float damageFlash = 0;
    int kills = 0;
    // трассеры/эффекты
    struct Tracer { Vec3 a, b; float t; };
    std::vector<Tracer> tracers_;
    // загруженный уровень
    int curLevel_ = -1;
    // UI-навигация
    int hoverBtn = -1;
    bool loadLevel(int idx);
    void updatePlayer(InputState& in, float dt);
    void updateWeapon(InputState& in, float dt);
    void updateEnemies(float dt);
    void updateDoors(float dt);
    void updateViewmodel(float dt);
    void fireWeapon();
    void throwGrenade();
    void damagePlayer(float dmg, Vec3 from);
    void killEnemy(Enemy& e);
    void spawnWave();
    void renderWorld();
    void renderHUD();
    void renderMenu(InputState& in);
    void pushBodycamEffects(float dt, InputState& in);
    void processMenuInput(InputState& in);
    void cycleQuality();
    int loadGunModel(const std::string& gun, int& firstMat);
    void spawnEnemy(Vec3 pos, bool zombie);
    void menuCam();
    void renderMenuScene();
    void fillCamera();
    void addSceneInstances(bool menuMode);
    void pushViewmodel();
    void emitFrameParticles();
    void renderPausedFrame();
    // helpers
    Mat4 cameraMatrix();
    Vec3 eyePos();
    void playFootstep();
    void setMsg(const std::string& m, float t = 2.5f) { msg = m; msgTimer = t; }
    Vec3 gunWorldGrip(int def, const Mat4& gunMat, Vec3 gripLocal);
    bool uiHit(float x, float y, float w, float h) const { return input.uiMouse.x >= x && input.uiMouse.x <= x + w && input.uiMouse.y >= y && input.uiMouse.y <= y + h; }
    InputState input;
    // клавиши
    static int KEY_CTRL() { return 0x11; }
    static int KEY_SHIFT() { return 0x10; }
    static int KEY_SPACE() { return 0x20; }
    static int KEY_RETURN() { return 0x0D; }
    static int VK_P() { return 'P'; }
    static int VK_Q() { return 'Q'; }
    int medMat_ = -1;
    int levelMesh_ = -1;
    int gunMatId_ = -1;
    struct GunPart { int mesh; int mat; int mag; };
    std::vector<GunPart> gunParts_;
    std::vector<int> gunMatIds_;
    std::vector<std::array<uint32_t, 4>> skinListCache_;
    uint32_t skinBaseCursor_ = 0;
    std::map<int, uint32_t> skinMap_;
    uint32_t armsSkinBase_ = 0;
    bool magOut_ = false;
    int armsMeshId_ = -1;
    int armsMaterial_ = -1;
};

extern Game g_game;
extern PhysicsWorld g_physics;
extern const WeaponDef WPN_DEFS[];
extern const int N_WEAPONS;
int addMeshFromBlob(const void* blob, size_t size, const std::string& name);

}  // namespace bv
