// BODYCAM ULTRA — процедурная геометрия.
// MeshBuilder: runtime-генерация мешей (скруглённые/фаски, тела вращения,
// выдавливание, сферы/капсулы), Loop-подразбиение, QEM-упрощение (LOD),
// оптимизация вершинного кэша, расчёт нормалей и кривизны.
#pragma once
#include "core.h"

namespace bv {

// генерируемая вершина
struct GVertex { Vec3 p, n; Vec2 uv; float curvature = 128; };

class MeshBuilder {
public:
    std::vector<GVertex> v;
    std::vector<uint32_t> idx;
    void clear() { v.clear(); idx.clear(); }
    uint32_t addVertex(const Vec3& p, const Vec3& n, const Vec2& uv, float curv = 128) { v.push_back({ p, n, uv, curv }); return (uint32_t)v.size() - 1; }
    void addTri(uint32_t a, uint32_t b, uint32_t c) { idx.push_back(a); idx.push_back(b); idx.push_back(c); }
    void addQuad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { addTri(a, b, c); addTri(a, c, d); }

    // --- примитивы ---
    // коробка со скруглением (r>0) или фаской (chamfer), UV по граням в метрах
    void addBox(const Vec3& size, const Vec3& uvScale = Vec3(1, 1, 1), float bevel = 0.02f, bool chamfer = false, int seg = 4);
    // тело вращения по профилю [[y, r], ...]; depthScale сдавливает по Z (овал)
    void addLathe(const std::vector<Vec2>& profile, int segs = 16, float depthScale = 1);
    void addSphere(const Vec3& center, float r, int segs = 16, float sz = 1, float sy = 1);
    void addCapsule(const Vec3& a, const Vec3& b, float r, int segs = 10);
    void addCylinder(const Vec3& base, const Vec3& top, float r0, float r1, int segs = 12, bool caps = true);
    void addCone(const Vec3& base, const Vec3& tip, float r, int segs = 10);
    void addTorus(const Vec3& center, float R, float r, int segs = 16, int side = 10);
    // выдавливание многоугольника (CCW в XY) по Z с фаской
    void addPrism(const std::vector<Vec2>& poly, float depth, float bevel = 0, float uvScale = 1);
    // труба по пути (в мировых координатах)
    void addPipe(const std::vector<Vec3>& path, float r, int segs = 8, bool caps = true);
    // пол с сеткой UV в метрах
    void addPlaneY(const Vec3& center, float w, float d, float uvScale = 1, int subd = 1);
    // скатная плита
    void addSlab(const Vec3& center, const Vec3& size, const Vec3& uvScale = Vec3(1, 1, 1), float bevel = .01f);

    // --- обработка ---
    void transform(const Mat4& m);                       // с запечёнными нормалями
    void mergeFrom(const MeshBuilder& o, const Mat4& m = Mat4::identity());
    void computeNormals(bool smooth = true, float angleLimitDeg = 60);  // если сглаживание не нужно
    void computeCurvature();                             // 128 нейтрально, >128 выпукло, <128 вогнуто (край)
    void loopSubdiv(int iterations);                     // subdivision surface
    void weld(float eps = 1e-4f);                        // склейка дублей вершин
    void optimizeVertexCache();                          // Tipsify
    void simplify(float targetRatio);                    // QEM edge-collapse
    void append(MeshBuilder& dst) const { dst.v.insert(dst.v.end(), v.begin(), v.end()); uint32_t o = (uint32_t)dst.v.size() - (uint32_t)v.size(); for (uint32_t i : idx) dst.idx.push_back(o + i); }
    AABB bounds() const { AABB b; for (const GVertex& g : v) b.expand(g.p); return b; }
};

// утилита: применить builder как «штамп» (после fill) к общему набору
using GeomFn = std::function<void(MeshBuilder&)>;

}  // namespace bv
