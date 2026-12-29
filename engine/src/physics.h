// BODYCAM ULTRA — физика: статический мир (AABB + сетка), капсульный контроллер,
// динамические тела (ящики/бочки/гранаты), импульсные контакты, трение, отскоки.
#pragma once
#include "core.h"

namespace bv {

enum Surface : uint8_t { SURF_STONE = 0, SURF_WOOD = 1, SURF_HARD = 2, SURF_WATER = 3, SURF_METAL = 4, SURF_DIRT = 5, SURF_GLASS = 6 };

struct Collider {
    AABB box;
    uint8_t surface = SURF_STONE;
    uint8_t doorId = 0xFF;   // принадлежность двери (дверь двигается)
};

struct RayHit {
    float t = -1;
    Vec3 pos, normal;
    uint32_t collider = UINT32_MAX;
    uint8_t surface = SURF_STONE;
};

struct PhysBody {
    Vec3 pos, vel;
    Vec3 half;              // половины размеров (AABB тела, поворот только вокруг Y для вида)
    float yaw = 0, yawVel = 0;
    float mass = 20;
    float restitution = 0.15f;
    float friction = 0.8f;
    bool sleeping = false;
    bool active = true;
    uint8_t surface = SURF_WOOD;
    uint8_t kind = 0;       // 0 ящик, 1 бочка, 2 граната, 3 гильза
    float timer = 0;        // для гранаты
    int mesh = -1, material = -1;
};

class PhysicsWorld {
public:
    std::vector<Collider> colliders;
    std::vector<PhysBody> bodies;
    // хеш-сетка
    static constexpr float CELL = 4.0f;
    std::map<uint64_t, std::vector<uint32_t>> grid;
    AABB worldBounds{ Vec3(-64, -1, -64), Vec3(64, 40, 64) };
    float gravity = 12.0f;

    void rebuildGrid();
    std::vector<uint32_t> queryCells(const AABB& b) const;
    void addBox(const AABB& b, uint8_t surface, uint8_t doorId = 0xFF) { colliders.push_back({ b, surface, doorId }); }
    void updateDoorBox(uint32_t idx, const AABB& b) { if (idx < colliders.size()) colliders[idx].box = b; }

    // луч против мира (только статические коллайдеры + тела)
    RayHit raycast(Vec3 o, Vec3 d, float maxT, bool hitBodies = false);
    // капсульный контроллер: pos — позиция ног
    struct CharMove { Vec3 pos; bool grounded = false, hitWall = false, stepped = false; };
    CharMove moveCharacter(Vec3 pos, Vec3 vel, float dt, float radius, float height, float stepHeight = 0.35f);
    bool groundAt(Vec3 pos, float radius, float maxDrop, float* y = nullptr);
    // тела
    void stepBodies(float dt);
    void addBody(const PhysBody& b) { bodies.push_back(b); }
    void explode(Vec3 pos, float radius, float damage, class Game* game);
    int collideSphere(Vec3 c, float r, Vec3* outVel, Vec3* outPos, float restitution = 0.3f);
};

}  // namespace bv
