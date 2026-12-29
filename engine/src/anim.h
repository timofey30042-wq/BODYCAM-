// BODYCAM ULTRA — скелетная анимация: сэмплинг клипов, кроссфейды,
// процедурные наложения (приведение оружия, взгляд головы, раненое дыхание),
// двухзвенный IK, верлет-рэгдолл на смерти.
#pragma once
#include "core.h"
#include "assets.h"

namespace bv {

struct AnimLayer {
    const ClipAsset* clip = nullptr;
    float time = 0;
    float weight = 1;
    float fadeTarget = 0;
    float timeScale = 1;
    bool loop = true;
};

class Skeletal {
public:
    const SkeletonAsset* skel = nullptr;
    std::vector<Vec3> localPos;
    std::vector<Quat> localRot;
    std::vector<Vec3> globalPos;
    std::vector<Quat> globalRot;
    std::vector<Mat4> palette;      // глобальные * inverseBind
    std::vector<Mat4> inverseBind;
    // слои: 0 базовый, 1 наложение (hit flinch / aim)
    AnimLayer layers[3];

    void bind(const SkeletonAsset* s);
    void play(const std::string& clipName, int layer, float fade, bool loop = true, float timeScale = 1);
    void update(float dt, const Vec3& velWorld);
    // процедурные оверлеи
    void rotateBone(int bone, const Vec3& axis, float angle);
    int boneIndex(const std::string& name) const { auto it = skel->index.find(name); return it == skel->index.end() ? -1 : it->second; }
    Vec3 boneWorldPos(int i) const { return i >= 0 ? globalPos[i] : Vec3(); }
    Quat boneWorldRot(int i) const { return i >= 0 ? globalRot[i] : Quat(); }
    // двухзвенный IK: кость плеча (a) и локтя (b); возвращает локальные повороты
    bool twoBoneIK(int upper, int lower, const Vec3& target, const Vec3& pole);
    // весь скелет к позе привязки
    void bindPose();
    // рэгдолл (верлет): particles в порядке костей, simulate и применение к костям
    void ragdollInit(const Vec3& velocity);
    void ragdollStep(float dt, class PhysicsWorld* world);
    bool ragdollActive = false;

private:
    void sampleClip(const ClipAsset* c, float t, std::vector<Quat>& rot, Vec3& trans, int transBone);
    void computeGlobals();
    // верлет
    struct RagPart { Vec3 pos, prev; int bone; float radius; bool pinned; };
    struct RagLink { int a, b; float len; };
    std::vector<RagPart> ragParts_;
    std::vector<RagLink> ragLinks_;
    float ragTime_ = 0;
    std::vector<Vec3> bindWorldPos_;
};

// утилита: куда смотрит клип (или корневое смещение)
Quat clipRootRotation(const ClipAsset* c, float t);

}  // namespace bv
