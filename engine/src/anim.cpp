#include "anim.h"
#include "physics.h"

namespace bv {

void Skeletal::bind(const SkeletonAsset* s) {
    skel = s;
    size_t n = s->bones.size();
    localPos.resize(n); localRot.resize(n);
    globalPos.resize(n); globalRot.resize(n);
    palette.resize(n); inverseBind.resize(n);
    bindWorldPos_ = s->bindPos;
    bindPose();
    ragdollActive = false;
    memset(layers, 0, sizeof layers);
}
void Skeletal::bindPose() {
    for (size_t i = 0; i < skel->bones.size(); i++) {
        localPos[i] = skel->bones[i].pos;
        localRot[i] = skel->bones[i].rot;
    }
    computeGlobals();
}
void Skeletal::computeGlobals() {
    for (size_t i = 0; i < skel->bones.size(); i++) {
        int p = skel->bones[i].parent;
        if (p < 0) { globalPos[i] = localPos[i]; globalRot[i] = localRot[i]; }
        else { globalPos[i] = globalPos[p] + globalRot[p].rotate(localPos[i]); globalRot[i] = globalRot[p] * localRot[i]; }
        palette[i] = Mat4::fromQuat(globalRot[i]);
        palette[i].m[12] = globalPos[i].x; palette[i].m[13] = globalPos[i].y; palette[i].m[14] = globalPos[i].z;
        // inverse bind из позы привязки
        Mat4 ib = Mat4::fromQuat(skel->bindRot[i]);
        ib.m[12] = skel->bindPos[i].x; ib.m[13] = skel->bindPos[i].y; ib.m[14] = skel->bindPos[i].z;
        inverseBind[i] = ib.inverse();
        palette[i] = palette[i] * inverseBind[i];
    }
}
void Skeletal::sampleClip(const ClipAsset* c, float t, std::vector<Quat>& rot, Vec3& trans, int transBone) {
    uint32_t f0 = (uint32_t)(t / c->fps);
    float frac = (t - f0 * c->fps) / c->fps;
    uint32_t n = c->frames;
    uint32_t f1 = (f0 + 1) % n;
    f0 %= n;
    (void)transBone;
    rot.resize(n == 0 ? 0 : rot.size());
    uint32_t bones = c->boneCount;
    rot.resize(bones);
    for (uint32_t b = 0; b < bones; b++) {
        Vec4 q0 = c->rot[f0 * bones + b], q1 = c->rot[f1 * bones + b];
        Quat a(q0.x, q0.y, q0.z, q0.w), bq(q1.x, q1.y, q1.z, q1.w);
        rot[b] = Quat::slerp(a, bq, frac);
    }
    uint32_t tf0 = std::min(f0, n - 1), tf1 = std::min(f1, n - 1);
    trans = lerp(c->trans[tf0], c->trans[tf1], frac);
}
void Skeletal::play(const std::string& clipName, int layer, float fade, bool loop, float timeScale) {
    const ClipAsset* c = g_assets.clip(clipName);
    if (!c || layer > 2) return;
    AnimLayer& l = layers[layer];
    if (l.clip != c) {
        // кроссфейд: текущий слой уходит в слой 2 (additive-память), новый включается
        if (layer == 0 && l.clip) {
            layers[2] = layers[0];
            layers[2].fadeTarget = 0;
        }
        l.clip = c; l.time = 0; l.weight = 0;
    }
    l.loop = loop; l.timeScale = timeScale;
    l.fadeTarget = 1;
    l.weight = lerpf(l.weight, 1, clampf(fade > 0 ? fade : 1, 0, 1));
    (void)fade;
}
void Skeletal::update(float dt, const Vec3& velWorld) {
    // скорость анимации ходьбы привязана к скорости движения (в оверлеи не пишем — timeScale)
    for (int i = 2; i >= 0; i--) {
        AnimLayer& l = layers[i];
        if (!l.clip) continue;
        if (l.fadeTarget == 0) { l.weight -= dt * 4; if (l.weight <= 0) { l.clip = nullptr; continue; } }
        if (!l.loop && l.time >= l.clip->duration()) { if (i != 0) { l.fadeTarget = 0; continue; } }
        l.time += dt * l.timeScale;
        if (l.loop) l.time = fmodf(l.time, l.clip->duration());
    }
    std::vector<Quat> rot;
    Vec3 trans;
    bool any = false;
    std::vector<Vec3> pos(localPos.size(), Vec3(0));
    std::vector<Quat> acc(localPos.size(), Quat());
    for (int i = 2; i >= 0; i--) {
        AnimLayer& l = layers[i];
        if (!l.clip || l.weight <= 0) continue;
        sampleClip(l.clip, l.time, rot, trans, l.clip->transBone);
        uint32_t bones = l.clip->boneCount;
        for (uint32_t b = 0; b < bones && b < acc.size(); b++) {
            // blend: слои выше перекрывают базу
            if (acc[b].w == 1 && any) continue;
            float w = l.weight;
            if (acc[b].w > 0) {   // смешение с уже применённой позой
                acc[b] = Quat::slerp(acc[b], rot[b], w);
            } else acc[b] = Quat::slerp(Quat(), rot[b], w);
            if (i == 0) pos[b] = localPos[b];
        }
        if (i == 0) { pos[0] = localPos[0]; pos[std::min<size_t>(1, pos.size() - 1)] = localPos[1]; }
        any = true;
        // корневое смещение (пеливис) — в базовом слое двигаем кость 1
        if (i == 0 && l.clip->transBone < acc.size()) {
            int tb = l.clip->transBone;
            Vec3 base = skel->bones[tb].pos;
            pos[tb] = base + trans;
        }
    }
    if (any) {
        for (size_t i = 0; i < localRot.size(); i++) localRot[i] = acc[i].w != 0 ? acc[i] : localRot[i];
        for (size_t i = 0; i < localPos.size(); i++) if (pos[i].x != 0 || pos[i].y != 0 || pos[i].z != 0) localPos[i] = pos[i];
    }
    computeGlobals();
}
void Skeletal::rotateBone(int bone, const Vec3& axis, float angle) {
    if (bone < 0) return;
    localRot[bone] = localRot[bone] * Quat::axisAngle(axis, angle);
}
bool Skeletal::twoBoneIK(int upper, int lower, const Vec3& target, const Vec3& pole) {
    if (upper < 0 || lower < 0) return false;
    int hand = skel->bones[lower].parent == upper ? -1 : -1;
    // мировые позиции
    Vec3 A = globalPos[upper];
    int mid = lower;
    Vec3 B = globalPos[mid];
    // длины из позы привязки
    float l1 = length(bindWorldPos_[mid] - bindWorldPos_[upper]);
    int endIdx = -1;
    for (size_t i = 0; i < skel->bones.size(); i++) if (skel->bones[i].parent == mid) { endIdx = (int)i; break; }
    float l2 = endIdx >= 0 ? length(bindWorldPos_[endIdx] - bindWorldPos_[mid]) : 0.25f;
    Vec3 D = target - A;
    float L = length(D);
    L = clampf(L, fabsf(l1 - l2) + 0.001f, l1 + l2 - 0.001f);
    Vec3 dir = lengthSq(D) > 1e-9f ? D / L : Vec3(0, 0, 1);
    float x = (l1 * l1 - l2 * l2 + L * L) / (2 * L);
    float h = sqrtf(std::max(0.f, l1 * l1 - x * x));
    Vec3 poleDir = pole - dir * dot(pole, dir);
    if (lengthSq(poleDir) < 1e-9f) poleDir = Vec3(0, 0, 1);
    poleDir = normalize(poleDir);
    Vec3 joint = A + dir * x + poleDir * h;
    Vec3 end = target;
    // ориентируем кость upper вдоль A->joint
    Vec3 upBind = globalRot[upper].rotate(Vec3(0, 1, 0));
    Vec3 dirA = joint - A; float la = length(dirA); if (la > 1e-9f) dirA /= la;
    Quat qU = Quat::fromTo(upBind, dirA);
    localRot[upper] = qU * localRot[upper];
    computeGlobals();
    // lower
    Vec3 dirB = end - joint; float lb = length(dirB); if (lb > 1e-9f) dirB /= lb;
    Vec3 lowBind = globalRot[lower].rotate(Vec3(0, 1, 0));
    Quat qL = Quat::fromTo(lowBind, dirB);
    localRot[lower] = qL * localRot[lower];
    computeGlobals();
    return true;
}

// -------------------------------------------------------------------- рэгдолл
void Skeletal::ragdollInit(const Vec3& velocity) {
    if (!skel || ragdollActive) return;
    ragParts_.clear(); ragLinks_.clear();
    auto add = [&](int bone, float radius, bool pinned = false) {
        RagPart p;
        p.bone = bone;
        p.pos = globalPos[bone];
        p.prev = p.pos - velocity * 0.016f;
        p.radius = radius;
        p.pinned = pinned;
        ragParts_.push_back(p);
        return (int)ragParts_.size() - 1;
    };
    int idx[64]; memset(idx, -1, sizeof idx);
    auto bi = [&](const char* n) { return boneIndex(n); };
    int torso = add(bi("spine_03"), 0.16f);
    int hips = add(bi("hips"), 0.16f);
    int head = add(bi("Head"), 0.12f);
    int lh = add(bi("lowerarm_l"), 0.07f), rh = add(bi("lowerarm_r"), 0.07f);
    int la = add(bi("upperarm_l"), 0.08f), ra = add(bi("upperarm_r"), 0.08f);
    int lt = add(bi("calf_l"), 0.09f), rt = add(bi("calf_r"), 0.09f);
    int lf = add(bi("foot_l"), 0.09f), rf = add(bi("foot_r"), 0.09f);
    auto link = [&](int a, int b) { if (a < 0 || b < 0) return; ragLinks_.push_back({ a, b, length(ragParts_[a].pos - ragParts_[b].pos) }); };
    link(torso, hips); link(torso, head); link(torso, la); link(torso, ra);
    link(la, lh); link(ra, rh); link(hips, lt); link(hips, rt); link(lt, lf); link(rt, rf);
    (void)idx;
    ragTime_ = 0;
    ragdollActive = true;
}
void Skeletal::ragdollStep(float dt, PhysicsWorld* world) {
    if (!ragdollActive) return;
    ragTime_ += dt;
    const int ITER = 4;
    float sub = dt / 1;
    for (RagPart& p : ragParts_) {
        Vec3 vel = (p.pos - p.prev) / sub * 0.98f;
        p.prev = p.pos;
        p.pos = p.pos + vel + Vec3(0, -(world ? world->gravity : 9.8f), 0) * sub * sub;
    }
    for (int it = 0; it < ITER; it++) {
        for (const RagLink& l : ragLinks_) {
            RagPart& a = ragParts_[l.a]; RagPart& b = ragParts_[l.b];
            Vec3 d = b.pos - a.pos;
            float dist = length(d);
            if (dist < 1e-6f) continue;
            float diff = (dist - l.len) / dist * 0.5f;
            if (!a.pinned) a.pos = a.pos + d * diff;
            if (!b.pinned) b.pos = b.pos - d * diff;
        }
        // столкновения с миром (грубое: сферы)
        if (world) {
            for (RagPart& p : ragParts_) {
                RayHit hit = world->raycast(p.pos, Vec3(0, -1, 0), p.radius + 0.05f);
                if (hit.t >= 0) p.pos.y = hit.pos.y + p.radius;
            }
        }
    }
    // применяем к костям: ориентации из пар точек
    for (size_t i = 0; i < ragParts_.size(); i++) {
        int bone = ragParts_[i].bone;
        if (bone < 0) continue;
        localPos[bone] = localPos[bone];   // локальные позиции не меняем — приводим через родителя
    }
    // прямое задание мировых позиций через кватернионы от привязки
    for (size_t i = 0; i < ragParts_.size(); i++) {
        int bone = ragParts_[i].bone;
        if (bone < 0) continue;
        int parent = skel->bones[bone].parent;
        Vec3 targetWorld = ragParts_[i].pos;
        Vec3 parentWorld = parent >= 0 ? globalPos[parent] : Vec3(0);
        // хотим, чтобы кость смотрела на соответствующий дочерний партикл
        Vec3 axis = globalRot[bone].rotate(Vec3(0, 1, 0));
        Vec3 want = targetWorld - parentWorld;
        if (lengthSq(want) > 1e-6f) {
            want = normalize(want);
            // приближаем: поворот от текущего направления кости к want
            Quat dq = Quat::fromTo(axis, want);
            localRot[bone] = dq * localRot[bone];
        }
        // смещение локальной позиции, чтобы сустав попал в точку партикла
        computeGlobals();
        Vec3 cur = globalPos[bone];
        Vec3 delta = targetWorld - cur;
        Vec3 localDelta = parent >= 0 ? globalRot[parent].conjugate().rotate(delta) : delta;
        localPos[bone] = localPos[bone] + localDelta;
        computeGlobals();
    }
}

}  // namespace bv
