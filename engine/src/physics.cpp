#include "physics.h"

namespace bv {

void PhysicsWorld::rebuildGrid() {
    grid.clear();
    for (uint32_t i = 0; i < colliders.size(); i++) {
        const Collider& c = colliders[i];
        int x0 = (int)floorf(c.box.mn.x / CELL), x1 = (int)floorf(c.box.mx.x / CELL);
        int z0 = (int)floorf(c.box.mn.z / CELL), z1 = (int)floorf(c.box.mx.z / CELL);
        for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
            uint64_t k = (uint64_t)(uint32_t)x << 32 | (uint32_t)(z & 0xFFFFFFFF);
            grid[k].push_back(i);
        }
    }
}
std::vector<uint32_t> PhysicsWorld::queryCells(const AABB& b) const {
    std::vector<uint32_t> r;
    int x0 = (int)floorf(b.mn.x / CELL), x1 = (int)floorf(b.mx.x / CELL);
    int z0 = (int)floorf(b.mn.z / CELL), z1 = (int)floorf(b.mx.z / CELL);
    for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
        uint64_t k = (uint64_t)(uint32_t)x << 32 | (uint32_t)(z & 0xFFFFFFFF);
        auto it = grid.find(k);
        if (it != grid.end()) r.insert(r.end(), it->second.begin(), it->second.end());
    }
    std::sort(r.begin(), r.end());
    r.erase(std::unique(r.begin(), r.end()), r.end());
    return r;
}

RayHit PhysicsWorld::raycast(Vec3 o, Vec3 d, float maxT, bool hitBodies) {
    RayHit best;
    // проходим по ячейкам вдоль луча (грубый вариант — берём AABB луча)
    AABB rayBox;
    rayBox.mn = minv(o, o + d * maxT); rayBox.mx = maxv(o, o + d * maxT);
    auto cells = queryCells(rayBox);
    for (uint32_t ci : cells) {
        float exit;
        float t = rayAABB(o, d, colliders[ci].box, maxT, &exit);
        if (t < 0) continue;
        if (t == 0 && exit <= 0) continue;
        if (best.t < 0 || t < best.t) {
            best.t = t;
            best.pos = o + d * t;
            // нормаль по ближайшей грани
            AABB b = colliders[ci].box;
            Vec3 c = b.center();
            Vec3 rel = best.pos - c;
            Vec3 hs = b.size() * 0.5f + Vec3(0.001f);
            Vec3 n(0);
            float bx = hs.x - fabsf(rel.x), by = hs.y - fabsf(rel.y), bz = hs.z - fabsf(rel.z);
            if (bx < by && bx < bz) n = Vec3(signf(rel.x), 0, 0);
            else if (by < bz) n = Vec3(0, signf(rel.y), 0);
            else n = Vec3(0, 0, signf(rel.z));
            best.normal = n;
            best.collider = ci;
            best.surface = colliders[ci].surface;
        }
    }
    if (hitBodies) {
        for (uint32_t i = 0; i < bodies.size(); i++) {
            const PhysBody& bd = bodies[i];
            if (!bd.active) continue;
            AABB bb(bd.pos - bd.half, bd.pos + bd.half);
            float t = rayAABB(o, d, bb, maxT);
            if (t >= 0 && (best.t < 0 || t < best.t)) {
                best.t = t; best.pos = o + d * t; best.normal = Vec3(0, 1, 0);
                best.collider = UINT32_MAX; best.surface = bd.surface;
            }
        }
    }
    return best;
}

PhysicsWorld::CharMove PhysicsWorld::moveCharacter(Vec3 pos, Vec3 vel, float dt, float radius, float height, float stepHeight) {
    CharMove r;
    r.pos = pos;
    Vec3 half(radius, height * 0.5f, radius);
    Vec3 move = vel * dt;
    // ось за осью (X, Z, затем Y) со скольжением
    for (int axis = 0; axis < 3; axis++) {
        Vec3 delta(0);
        delta[axis] = move[axis];
        if (fabsf(delta[axis]) < 1e-9f) continue;
        Vec3 target = r.pos + delta;
        AABB body(target - half, target + half);
        bool blocked = false;
        float liftY = 0;
        auto cells = queryCells(body);
        for (uint32_t ci : cells) {
            const AABB& b = colliders[ci].box;
            AABB inter(maxv(body.mn, b.mn), minv(body.mx, b.mx));
            if (inter.mn.x > inter.mx.x || inter.mn.y > inter.mx.y || inter.mn.z > inter.mx.z) continue;
            if (inter.mx.y - inter.mn.y < stepHeight && inter.mx.y - target.y < stepHeight + 0.01f) {
                liftY = std::max(liftY, inter.mx.y);
                continue;
            }
            blocked = true;
        }
        if (!blocked) {
            r.pos = target;
        } else if (axis != 1) {
            r.hitWall = true;
            // ступенька: если препятствие низкое — поднимаем
            if (liftY > 0 && liftY - r.pos.y <= stepHeight) {
                AABB lifted(target + Vec3(0, liftY - target.y + 0.01f, 0) - half, target + Vec3(0, liftY - target.y + 0.01f, 0) + half);
                bool clear = true;
                for (uint32_t ci : queryCells(lifted)) {
                    const AABB& b = colliders[ci].box;
                    AABB inter(maxv(lifted.mn, b.mn), minv(lifted.mx, b.mx));
                    if (inter.mn.x <= inter.mx.x && inter.mn.y <= inter.mx.y && inter.mn.z <= inter.mx.z && inter.mx.y - inter.mn.y > stepHeight) { clear = false; break; }
                }
                if (clear) { r.pos = target + Vec3(0, liftY - target.y + 0.01f, 0); r.stepped = true; continue; }
            }
            move[axis] = 0;
        } else move[axis] = 0;
    }
    // вертикаль: гравитация обрабатывается вызывающим, здесь только коллизия
    {
        AABB body(r.pos - half, r.pos + half);
        auto cells = queryCells(body);
        for (uint32_t ci : cells) {
            const AABB& b = colliders[ci].box;
            AABB inter(maxv(body.mn, b.mn), minv(body.mx, b.mx));
            if (inter.mn.x > inter.mx.x || inter.mn.y > inter.mx.y || inter.mn.z > inter.mx.z) continue;
            float up = inter.mx.y - r.pos.y;         // выталкивание вверх
            float down = r.pos.y + height - inter.mn.y;  // упор в потолок
            if (up < down && up < height) { r.pos.y = inter.mx.y; r.grounded = true; }
            else { r.pos.y = inter.mn.y - height; }
        }
    }
    // пол мира
    if (r.pos.y <= worldBounds.mn.y + 0.01f) { r.pos.y = worldBounds.mn.y; r.grounded = true; }
    return r;
}

bool PhysicsWorld::groundAt(Vec3 pos, float radius, float maxDrop, float* y) {
    AABB probe(pos + Vec3(-radius, -maxDrop, -radius), pos + Vec3(radius, 0.1f, radius));
    auto cells = queryCells(probe);
    float bestY = worldBounds.mn.y;
    bool found = false;
    for (uint32_t ci : cells) {
        const AABB& b = colliders[ci].box;
        if (pos.x + radius < b.mn.x || pos.x - radius > b.mx.x || pos.z + radius < b.mn.z || pos.z - radius > b.mx.z) continue;
        if (b.mx.y <= pos.y + 0.5f && b.mx.y >= pos.y - maxDrop && b.mx.y > bestY) { bestY = b.mx.y; found = true; }
    }
    if (y) *y = bestY;
    return found;
}

int PhysicsWorld::collideSphere(Vec3 c, float r, Vec3* outVel, Vec3* outPos, float restitution) {
    int hits = 0;
    AABB probe(c - Vec3(r + 0.2f), c + Vec3(r + 0.2f));
    auto cells = queryCells(probe);
    for (uint32_t ci : cells) {
        const AABB& b = colliders[ci].box;
        Vec3 closest = clampv(c, b.mn, b.mx);
        Vec3 d = c - closest;
        float dist = length(d);
        if (dist >= r || dist < 1e-9f) continue;
        Vec3 n = d / dist;
        float pen = r - dist;
        c = c + n * pen;
        float vn = dot(*outVel, n);
        if (vn < 0) *outVel = *outVel - n * (vn * (1 + restitution));
        hits++;
    }
    if (c.y - r < worldBounds.mn.y) { c.y = worldBounds.mn.y + r; if (outVel->y < 0) outVel->y = -outVel->y * restitution; hits++; }
    *outPos = c;
    return hits;
}

void PhysicsWorld::stepBodies(float dt) {
    for (PhysBody& b : bodies) {
        if (!b.active || b.sleeping) continue;
        b.vel.y -= gravity * dt;
        b.vel *= std::pow(0.02f, dt) < 1 ? 1.f - 0.4f * dt : 1.f;
        // интеграция со столкновениями (сфера-аппроксимация для гильз, AABB для остального)
        if (b.kind == 2) {   // граната — сфера
            Vec3 p = b.pos, v = b.vel;
            int hits = collideSphere(p, b.half.x, &v, &p, 0.45f);
            b.pos = p; b.vel = v;
            if (hits) b.timer -= dt;   // у земли тикает быстрее? нет: таймер общий
        } else {
            Vec3 half = b.half;
            // по осям
            for (int axis = 0; axis < 3; axis++) {
                Vec3 delta(0); delta[axis] = b.vel[axis] * dt;
                if (fabsf(delta[axis]) < 1e-9f) continue;
                Vec3 t = b.pos + delta;
                AABB box(t - half, t + half);
                auto cells = queryCells(box);
                bool blocked = false;
                Vec3 pushN(0);
                float push = 0;
                for (uint32_t ci : cells) {
                    const AABB& cb = colliders[ci].box;
                    AABB inter(maxv(box.mn, cb.mn), minv(box.mx, cb.mx));
                    if (inter.mn.x > inter.mx.x || inter.mn.y > inter.mx.y || inter.mn.z > inter.mx.z) continue;
                    blocked = true;
                    float along = axis == 0 ? (delta.x > 0 ? cb.mn.x - t.x - half.x : cb.mx.x - t.x + half.x)
                        : axis == 1 ? (delta.y > 0 ? cb.mn.y - t.y - half.y : cb.mx.y - t.y + half.y)
                        : (delta.z > 0 ? cb.mn.z - t.z - half.z : cb.mx.z - t.z + half.z);
                    if (fabsf(along) > fabsf(push) || push == 0) { push = along; pushN = Vec3(0); pushN[axis] = -signf(delta[axis]); }
                }
                if (blocked) {
                    t = b.pos + pushN * 0.0f; t[axis] = b.pos[axis] + push * (push != 0 ? 1.f : 0.f);
                    b.pos[axis] = t[axis];
                    float vn = b.vel[axis] * -signf(delta[axis]);
                    if (vn > 0) b.vel[axis] = -b.vel[axis] * b.restitution;
                    if (axis == 0) b.yawVel += (rand() % 100 - 50) * 0.001f * b.restitution;
                    if (fabsf(b.vel[axis]) < 0.3f) b.vel[axis] = 0;
                } else b.pos = t;
            }
            b.yaw += b.yawVel * dt;
            b.yawVel *= std::pow(0.1f, dt);
        }
        // отдых
        if (lengthSq(b.vel) < 0.01f && b.kind != 2) {
            bool grounded = groundAt(b.pos, b.half.x + 0.05f, b.half.y + 0.3f);
            if (grounded) { b.vel = Vec3(0); b.sleeping = true; }
        }
    }
}

void PhysicsWorld::explode(Vec3 pos, float radius, float damage, class Game* game) {
    (void)game;
    for (PhysBody& b : bodies) {
        if (!b.active) continue;
        Vec3 d = b.pos - pos;
        float dist = length(d);
        if (dist > radius) continue;
        Vec3 n = dist > 1e-3f ? d / dist : Vec3(0, 1, 0);
        float falloff = 1 - dist / radius;
        b.vel += n * (14.f * falloff + 4.f);
        b.sleeping = false;
        b.active = true;
    }
}

}  // namespace bv
