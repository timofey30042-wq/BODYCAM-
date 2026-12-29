// BODYCAM ULTRA — процедурная генерация уровней: интерьер заброшенного здания
// (BSP-разбиение на комнаты с коридорами), ночной двор с процедурными фасадами,
// тир. Выпечка воксельной сетки (частицы) и зондов GI (CPU-raycast).
#pragma once
#include "core.h"
#include "physics.h"
#include "geom.h"
#include "renderer.h"

namespace bv {

struct DoorDef {
    Vec3 hinge;
    float width = 1.0f, height = 2.1f, thickness = 0.05f;
    float angle = 0, target = 0, angVel = 0;
    float yawBase = 0;
    uint32_t colliderIdx = 0;
    int mesh = -1, material = -1;
};

struct LevelDef {
    const char* name;
    const char* subtitle;
    int kind;                 // 0 интерьер, 1 двор, 2 тир
    Vec3 sunDir;
    Vec3 sunColor;
    float sunIntensity, ambient, fogDensity, rain, exposureBoost;
    Vec3 skyTint;
    int enemyCount;
    int zombieWaves;
};

class Level {
public:
    bool generate(int kind, Rng& rng);
    void bake();               // мешы в рендерер, коллайдеры в физику, воксели, GI-зонд
    // вращение двери возвращает AABB для коллайдера
    AABB doorBox(const DoorDef& d) const;
    std::vector<DoorDef> doors;
    PhysicsWorld* phys = nullptr;
    // для GI/вокселей
    AABB bounds{ Vec3(-2, -1, -2), Vec3(46, 14, 46) };
    int kind_ = 0;
    std::vector<Vec3> enemySpawns;
    std::vector<Vec3> patrolPoints;
    std::vector<Vec3> lampLights;    // позиции ламп (точечные источники)
    Vec3 playerSpawn{ 4, 0.1f, 4 };
    std::vector<Vec3> pickupSpots;   // аптечки/патроны
    // поверхностный тип в точке (для шагов)
    uint8_t surfaceAt(Vec3 p);
private:
    void genInterior(Rng& rng);
    void genYard(Rng& rng);
    void genRange(Rng& rng);
    MeshBuilder builder_;
    std::vector<Vec4> voxelList_;  // не нужен — воксели строим из коллайдеров
    void addRoomBox(Vec3 mn, Vec3 mx, uint8_t surface, MeshBuilder& b, const Vec3& uvScale, float bevel = 0.02f);
    void furnishing(Rng& rng, AABB room);
    void buildVoxelGrid();
    void bakeIrradiance();
public:
    int bakedMesh = -1;
    std::vector<uint8_t> voxelData_;
    std::vector<float> irrData_;
};

// хелперы геометрии-пропсов
namespace props {
    void crate(MeshBuilder& b, Vec3 pos, Vec3 size, float yaw);
    void barrel(MeshBuilder& b, Vec3 pos, float r, float h);
    void shelf(MeshBuilder& b, Vec3 pos, Vec3 size, float yaw);
    void table(MeshBuilder& b, Vec3 pos, Vec3 size);
    void pipeRun(MeshBuilder& b, Vec3 a, Vec3 b2, float r);
    void lampFixture(MeshBuilder& b, Vec3 pos, bool hanging);
    void radiator(MeshBuilder& b, Vec3 pos, float yaw);
    void chair(MeshBuilder& b, Vec3 pos, float yaw);
    void facadeWindow(MeshBuilder& b, Vec3 pos, Vec2 size, float yaw, bool broken);
}

}  // namespace bv
