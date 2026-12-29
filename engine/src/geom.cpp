#include "geom.h"
#include <unordered_map>
#include <queue>
#include <cmath>

namespace bv {

// ------------------------------------------------------------- коробка со скруглением/фаской
void MeshBuilder::addBox(const Vec3& size, const Vec3& uvScale, float bevel, bool chamfer, int seg) {
    Vec3 h = size * .5f; float r = std::min(bevel, std::min(std::min(h.x, h.y), h.z) * .45f);
    Vec3 c = h - Vec3(r);
    seg = std::max(1, seg);
    const int faceAxis[6][2] = { {1,2},{1,2},{0,2},{0,2},{0,1},{0,1} };  // оси в плоскости грани
    for (int f = 0; f < 6; f++) {
        int ax = f / 2, sgn = (f % 2) ? -1 : 1;
        uint32_t grid[16][16];
        for (int j = 0; j <= seg; j++) for (int i = 0; i <= seg; i++) {
            float a = -1 + 2.f * i / seg, b = -1 + 2.f * j / seg;
            Vec3 p;
            p[ax] = sgn * h[ax];
            p[faceAxis[f][0]] = a * h[faceAxis[f][0]];
            p[faceAxis[f][1]] = b * h[faceAxis[f][1]];
            Vec3 q = clampv(p, -c, c);
            Vec3 d = p - q;
            float dl = length(d);
            Vec3 n; Vec3 fp;
            if (dl > 1e-6f) {
                n = d / dl;
                fp = chamfer ? q + d * (r / dl) * 0.f + q + (p - q) : q + n * r;
                // фаска: плоская 45° лента; скругление: поверхность радиуса r
                fp = q + n * r;
                if (chamfer) { // позиции ленты — плоские: срез по диагонали
                    Vec3 dir = d / dl;
                    fp = q + dir * r;
                }
            } else {
                // внутренняя грань: нормаль — доминирующая ось
                Vec3 dd = absv(p) - c; float m = std::max(std::max(dd.x, dd.y), dd.z);
                if (m > 0) { n = Vec3(0); for (int k = 0; k < 3; k++) if (dd[k] > m - 1e-6f) n[k] = signf(p[k]); n = normalize(n); }
                else n = Vec3(0); n[ax] = (float)sgn;
                fp = p;
            }
            Vec2 uv;
            if (ax == 0) uv = Vec2(p.z, p.y); else if (ax == 1) uv = Vec2(p.x, p.z); else uv = Vec2(p.x, p.y);
            uv = { uv.x * uvScale.x, uv.y * uvScale.y };
            grid[j][i] = addVertex(fp, n, uv, 128 + r * 800);
        }
        for (int j = 0; j < seg; j++) for (int i = 0; i < seg; i++) addQuad(grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]);
    }
}

void MeshBuilder::addSlab(const Vec3& center, const Vec3& size, const Vec3& uvScale, float bevel) {
    MeshBuilder b; b.addBox(size, uvScale, bevel);
    b.transform(Mat4::translation(center));
    mergeFrom(b);
}

// ------------------------------------------------------------- тело вращения
void MeshBuilder::addLathe(const std::vector<Vec2>& profile, int segs, float depthScale) {
    int rows = (int)profile.size();
    if (rows < 2) return;
    std::vector<std::vector<uint32_t>> ring(rows);
    for (int j = 0; j < rows; j++) {
        float y = profile[j].x, r = profile[j].y;
        for (int i = 0; i <= segs; i++) {
            float a = (float)i / segs * BV_PI * 2;
            Vec3 p(sin(a) * r, y, cos(a) * r * depthScale);
            // нормаль по профилю
            int jp = std::max(0, j - 1), jn = std::min(rows - 1, j + 1);
            Vec2 d = Vec2(profile[jn].y - profile[jp].y, profile[jn].x - profile[jp].x);
            float l = sqrtf(d.x * d.x + d.y * d.y) + 1e-9f;
            Vec3 n(d.y / l, -d.x / l, 0);
            n = { n.x * cos(a) + n.z * sin(a), n.y, -n.x * sin(a) + n.z * cos(a) };
            ring[j].push_back(addVertex(p, n, Vec2((float)i / segs * 2, y * .5f)));
        }
    }
    for (int j = 0; j + 1 < rows; j++) for (int i = 0; i < segs; i++)
        if (profile[j].y > 1e-5f || profile[j + 1].y > 1e-5f) addQuad(ring[j][i], ring[j][i + 1], ring[j + 1][i + 1], ring[j + 1][i]);
}

void MeshBuilder::addSphere(const Vec3& center, float r, int segs, float sx, float sy) {
    std::vector<Vec2> prof;
    for (int j = 0; j <= segs; j++) { float a = (float)j / segs * BV_PI; prof.push_back({ cosf(a) * -r, sinf(a) * r }); }
    int base = (int)v.size();
    addLathe(prof, segs * 2);
    for (uint32_t i = base; i < v.size(); i++) { v[i].p = center + Vec3(v[i].p.x * sx, v[i].p.y, v[i].p.z * sx); v[i].uv = v[i].uv; }
}

void MeshBuilder::addCapsule(const Vec3& a, const Vec3& b, float r, int segs) {
    Vec3 d = b - a; float l = length(d); if (l < 1e-9f && r < 1e-9f) return; Vec3 dir = l > 1e-9f ? d / l : Vec3(0, 1, 0);
    int hs = std::max(2, segs / 2);
    std::vector<Vec2> prof;  // [y, r] снизу вверх: нижняя полусфера, цилиндр, верхняя полусфера
    prof.push_back({ 0, .001f });
    for (int j = hs; j >= 1; j--) { float ang = (float)j / hs * (BV_PI / 2); prof.push_back({ -cosf(ang) * r, sinf(ang) * r }); }
    prof.push_back({ l, r });
    for (int j = 1; j <= hs; j++) { float ang = (float)j / hs * (BV_PI / 2); prof.push_back({ l + sinf(ang) * r, cosf(ang) * r }); }
    prof.push_back({ l + r, .001f });
    MeshBuilder loc; loc.addLathe(prof, std::max(8, segs));
    loc.transform(Mat4::translation(a) * Mat4::fromQuat(Quat::fromTo(Vec3(0, 1, 0), dir)));
    mergeFrom(loc);
}

void MeshBuilder::addCylinder(const Vec3& base, const Vec3& top, float r0, float r1, int segs, bool caps) {
    Vec3 d = top - base; float l = length(d); if (l < 1e-9f) return; Vec3 dir = d / l;
    std::vector<Vec2> prof = { {0, 0}, {r1, 0}, {r0, l}, {0, l} };
    if (!caps) prof = { {r1, 0}, {r0, l} };
    MeshBuilder loc; loc.addLathe(prof, segs);
    Quat q = Quat::fromTo(Vec3(0, 1, 0), dir);
    loc.transform(Mat4::translation(base) * Mat4::fromQuat(q));
    mergeFrom(loc);
}

void MeshBuilder::addCone(const Vec3& base, const Vec3& tip, float r, int segs) { addCylinder(base, tip, 0.001f, r, segs, false); }

void MeshBuilder::addTorus(const Vec3& center, float R, float r, int segs, int side) {
    int base = (int)v.size();
    for (int i = 0; i <= segs; i++) {
        float a = (float)i / segs * BV_PI * 2; Vec3 ca(cosf(a), 0, sinf(a));
        for (int j = 0; j <= side; j++) {
            float b = (float)j / side * BV_PI * 2;
            Vec3 n(cosf(b) * ca.x, sinf(b), cosf(b) * ca.z);
            addVertex(center + ca * R + n * r, n, Vec2((float)i / segs * 2, (float)j / side * 2));
        }
    }
    for (int i = 0; i < segs; i++) for (int j = 0; j < side; j++)
        addQuad(base + i * (side + 1) + j, base + i * (side + 1) + j + 1, base + (i + 1) * (side + 1) + j + 1, base + (i + 1) * (side + 1) + j);
}

void MeshBuilder::addPrism(const std::vector<Vec2>& poly, float depth, float bevel, float uvScale) {
    int n = (int)poly.size();
    if (n < 3) return;
    for (int side = 0; side < 2; side++) {
        float z = side ? depth : 0; int s = side ? 1 : -1;
        int base = (int)v.size();
        for (int i = 0; i < n; i++) addVertex(Vec3(poly[i].x, poly[i].y, z), Vec3(0, 0, (float)s), Vec2(poly[i].x * uvScale, poly[i].y * uvScale));
        for (int i = 1; i + 1 < n; i++) if (s > 0) addTri(base, base + i, base + i + 1); else addTri(base, base + i + 1, base + i);
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        Vec2 e = poly[j] - poly[i]; Vec3 en = normalize(Vec3(e.y, -e.x, 0));
        Vec2 uvm = Vec2(length(e), depth) * uvScale;
        uint32_t a = addVertex(Vec3(poly[i].x, poly[i].y, 0), en, { 0, 0 });
        uint32_t b = addVertex(Vec3(poly[j].x, poly[j].y, 0), en, { uvm.x, 0 });
        uint32_t c = addVertex(Vec3(poly[j].x, poly[j].y, depth), en, { uvm.x, uvm.y });
        uint32_t d = addVertex(Vec3(poly[i].x, poly[i].y, depth), en, { 0, uvm.y });
        addQuad(a, b, c, d);
    }
    (void)bevel;
}

void MeshBuilder::addPipe(const std::vector<Vec3>& path, float r, int segs, bool caps) {
    if (path.size() < 2) return;
    // кадры Френе
    std::vector<Vec3> tangents, normals;
    for (size_t i = 0; i < path.size(); i++) {
        Vec3 t = i == 0 ? normalize(path[1] - path[0]) : i + 1 == path.size() ? normalize(path[i] - path[i - 1]) : normalize(path[i + 1] - path[i - 1]);
        tangents.push_back(t);
    }
    Vec3 ref = fabsf(tangents[0].y) < .9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0);
    normals.push_back(normalize(cross(tangents[0], ref)));
    for (size_t i = 1; i < path.size(); i++) {
        Vec3 n = normals.back() - tangents[i] * dot(normals.back(), tangents[i]);
        if (lengthSq(n) < 1e-8f) n = cross(tangents[i], ref); else n = normalize(n);
        normals.push_back(n);
    }
    int rows = (int)path.size();
    std::vector<uint32_t> ring0(rows), ring1;
    for (int j = 0; j < rows; j++) {
        ring1.clear();
        Vec3 bn = cross(tangents[j], normals[j]);
        for (int i = 0; i <= segs; i++) {
            float a = (float)i / segs * BV_PI * 2; Vec3 dir = normals[j] * cosf(a) + bn * sinf(a);
            ring1.push_back(addVertex(path[j] + dir * r, dir, Vec2((float)i / segs * 2, (float)j * .5f)));
        }
        if (j) for (int i = 0; i < segs; i++) addQuad(ring0[i], ring0[i + 1], ring1[i + 1], ring1[i]);
        ring0 = ring1;
    }
    if (caps) {
        int b0 = addVertex(path[0] - tangents[0] * r * .7f, -tangents[0], { 0, 0 });
        int b1 = addVertex(path.back() + tangents.back() * r * .7f, tangents.back(), { 0, 0 });
        for (int i = 0; i < segs; i++) { addTri(b0, ring0[i + 1], ring0[i]); (void)b1; }
    }
}

void MeshBuilder::addPlaneY(const Vec3& center, float w, float d, float uvScale, int subd) {
    int base = (int)v.size();
    for (int j = 0; j <= subd; j++) for (int i = 0; i <= subd; i++) {
        float x = (i / (float)subd - .5f) * w, z = (j / (float)subd - .5f) * d;
        addVertex(center + Vec3(x, 0, z), Vec3(0, 1, 0), Vec2((x + w * .5f) * uvScale, (z + d * .5f) * uvScale));
    }
    for (int j = 0; j < subd; j++) for (int i = 0; i < subd; i++) {
        uint32_t a = base + j * (subd + 1) + i;
        addQuad(a, a + 1, a + subd + 2, a + subd + 1);
    }
}

// ------------------------------------------------------------- трансформации
void MeshBuilder::transform(const Mat4& m) {
    for (GVertex& g : v) {
        g.p = m.transformPoint(g.p);
        Vec3 n = m.transformDir(g.n);
        float l = length(n); g.n = l > 1e-9f ? n / l : g.n;
    }
}
void MeshBuilder::mergeFrom(const MeshBuilder& o, const Mat4& m) {
    uint32_t base = (uint32_t)v.size();
    v.insert(v.end(), o.v.begin(), o.v.end());
    if (m != Mat4::identity()) {
        for (size_t i = base; i < v.size(); i++) {
            v[i].p = m.transformPoint(v[i].p);
            Vec3 n = m.transformDir(v[i].n); float l = length(n); if (l > 1e-9f) v[i].n = n / l;
        }
    }
    for (uint32_t i : o.idx) idx.push_back(base + i);
}

// ------------------------------------------------------------- нормали и кривизна
void MeshBuilder::computeNormals(bool smooth, float angleLimitDeg) {
    std::vector<Vec3> fn(idx.size() / 3);
    std::vector<Vec3> vn(v.size(), Vec3(0));
    for (size_t i = 0; i < idx.size(); i += 3) {
        Vec3 a = v[idx[i]].p, b = v[idx[i + 1]].p, c = v[idx[i + 2]].p;
        Vec3 n = cross(b - a, c - a); float l = length(n);
        fn[i / 3] = l > 1e-12f ? n / l : Vec3(0, 1, 0);
        float w = l * .5f;
        vn[idx[i]] += fn[i / 3] * w; vn[idx[i + 1]] += fn[i / 3] * w; vn[idx[i + 2]] += fn[i / 3] * w;
    }
    if (!smooth) {  // плоские грани: дублируем вершины
        std::vector<GVertex> nv; nv.reserve(idx.size());
        std::vector<uint32_t> ni(idx.size());
        for (size_t i = 0; i < idx.size(); i++) {
            GVertex g = v[idx[i]]; g.n = fn[i / 3]; nv.push_back(g); ni[i] = (uint32_t)nv.size() - 1;
        }
        v.swap(nv); idx.swap(ni);
        return;
    }
    float cosLimit = cosf(rad(angleLimitDeg));
    // сглаживание только между гранями с близкими нормалями (защита рёбер)
    std::vector<Vec3> vn2 = vn;
    for (size_t i = 0; i < idx.size(); i += 3) {
        for (int k = 0; k < 3; k++) {
            uint32_t vi = idx[i + k];
            Vec3 sm = vn2[vi]; float l = length(sm); if (l < 1e-9f) continue; sm /= l;
            v[vi].n = dot(sm, fn[i / 3]) > cosLimit ? sm : fn[i / 3];
        }
    }
}
void MeshBuilder::computeCurvature() {
    // оценка через среднюю нормаль окрестности вершины
    std::vector<Vec3> vn(v.size(), Vec3(0));
    for (size_t i = 0; i < idx.size(); i += 3) {
        Vec3 a = v[idx[i]].p, b = v[idx[i + 1]].p, c = v[idx[i + 2]].p;
        Vec3 n = normalize(cross(b - a, c - a));
        for (int k = 0; k < 3; k++) vn[idx[i + k]] += n;
    }
    for (size_t i = 0; i < v.size(); i++) {
        float l = length(vn[i]); if (l < 1e-9f) continue;
        float d = dot(vn[i] / l, v[i].n);
        v[i].curvature = clampf(128 + (1 - d) * 384, 0, 255);  // >128 выпуклое ребро
    }
}

// ------------------------------------------------------------- Loop subdivision
void MeshBuilder::loopSubdiv(int iterations) {
    for (int it = 0; it < iterations; it++) {
        size_t nV = v.size();
        std::unordered_map<uint64_t, uint32_t> edgePt;
        auto edgeKey = [](uint32_t a, uint32_t b) { return a < b ? (uint64_t)a << 32 | b : (uint64_t)b << 32 | a; };
        auto& verts = v; auto& tris = idx;
        std::vector<uint32_t> newIdx; newIdx.reserve(tris.size() * 4);
        auto edgePoint = [&](uint32_t a, uint32_t b) -> uint32_t {
            uint64_t k = edgeKey(a, b); auto f = edgePt.find(k); if (f != edgePt.end()) return f->second;
            // сколько треугольников на ребре (граница?)
            int cnt = 0; uint32_t opposite[2] = { UINT32_MAX, UINT32_MAX };
            for (size_t i = 0; i < tris.size(); i += 3) {
                uint32_t t[3] = { tris[i], tris[i + 1], tris[i + 2] };
                for (int e = 0; e < 3; e++) {
                    uint32_t x = t[e], y = t[(e + 1) % 3];
                    if ((x == a && y == b) || (x == b && y == a)) { if (cnt < 2) opposite[cnt] = t[(e + 2) % 3]; cnt++; }
                }
            }
            uint32_t r;
            if (cnt == 2) {  // внутреннее ребро: 3/8*a + 3/8*b + 1/8*c + 1/8*d
                r = addVertex((verts[a].p * .375f + verts[b].p * .375f + verts[opposite[0]].p * .125f + verts[opposite[1]].p * .125f),
                    normalize(verts[a].n * .375f + verts[b].n * .375f + verts[opposite[0]].n * .125f + verts[opposite[1]].n * .125f),
                    (verts[a].uv + verts[b].uv) * .5f);
            } else {  // граница
                r = addVertex((verts[a].p + verts[b].p) * .5f, normalize(verts[a].n + verts[b].n), (verts[a].uv + verts[b].uv) * .5f);
            }
            edgePt[k] = r; return r;
        };
        // обновлённые позиции старых вершин
        std::vector<int> valence(nV, 0);
        std::vector<Vec3> neighborSum(nV, Vec3(0));
        for (size_t i = 0; i < tris.size(); i += 3) for (int e = 0; e < 3; e++) {
            uint32_t a = tris[i + e], b = tris[i + (e + 1) % 3];
            valence[a]++; neighborSum[a] += verts[b].p;
        }
        std::vector<Vec3> newPos(nV); std::vector<Vec3> newN(nV); std::vector<Vec2> newUV(nV);
        for (size_t i = 0; i < nV; i++) {
            float beta = valence[i] == 3 ? 3.f / 16.f : 3.f / (8.f * valence[i]);
            newPos[i] = verts[i].p * (1 - beta) + neighborSum[i] * (beta / valence[i]);
            newN[i] = verts[i].n; newUV[i] = verts[i].uv;
        }
        for (size_t i = 0; i < tris.size(); i += 3) {
            uint32_t a = tris[i], b = tris[i + 1], c = tris[i + 2];
            uint32_t ab = edgePoint(a, b), bc = edgePoint(b, c), ca = edgePoint(c, a);
            newIdx.push_back({ a }); newIdx.push_back({ ab }); newIdx.push_back({ ca });
            newIdx.push_back({ ab }); newIdx.push_back({ b }); newIdx.push_back({ bc });
            newIdx.push_back({ ca }); newIdx.push_back({ bc }); newIdx.push_back({ c });
            newIdx.push_back({ ab }); newIdx.push_back({ bc }); newIdx.push_back({ ca });
        }
        for (size_t i = 0; i < nV; i++) { verts[i].p = newPos[i]; verts[i].n = newN[i]; verts[i].uv = newUV[i]; }
        tris.swap(newIdx);
        computeNormals();
    }
}

// ------------------------------------------------------------- склейка вершин
void MeshBuilder::weld(float eps) {
    std::unordered_map<uint64_t, uint32_t> map;
    std::vector<uint32_t> remap(v.size());
    float inv = 1.f / eps;
    for (size_t i = 0; i < v.size(); i++) {
        int64_t x = (int64_t)(v[i].p.x * inv), y = (int64_t)(v[i].p.y * inv), z = (int64_t)(v[i].p.z * inv);
        uint64_t k = (uint64_t)(x * 73856093) ^ (uint64_t)(y * 19349663) ^ (uint64_t)(z * 83492791);
        auto f = map.find(k);
        if (f == map.end()) { map[k] = (uint32_t)i; remap[i] = (uint32_t)i; }
        else remap[i] = f->second;
    }
    for (uint32_t& i : idx) i = remap[i];
}

// ------------------------------------------------------------- Tipsify (vertex cache optimization)
void MeshBuilder::optimizeVertexCache() {
    size_t n = idx.size() / 3;
    if (!n) return;
    std::vector<std::vector<uint32_t>> adj(v.size());
    for (size_t t = 0; t < n; t++) for (int k = 0; k < 3; k++) adj[idx[t * 3 + k]].push_back((uint32_t)t);
    const uint32_t cacheSize = 32;
    int lru[64]; for (int i = 0; i < 64; i++) lru[i] = -1;
    std::vector<uint8_t> added(n, 0); std::vector<uint32_t> out; out.reserve(idx.size());
    auto score = [&](int pos) { if (pos < 0) return 0.f; return pos < 3 ? 3.f : powf(1.f - (pos - 3) / (float)(cacheSize - 3), 1.5f) * 2.f; };
    auto pushTri = [&](uint32_t t) {
        out.push_back(idx[t * 3]); out.push_back(idx[t * 3 + 1]); out.push_back(idx[t * 3 + 2]); added[t] = 1;
        int slot[3];
        for (int k = 0; k < 3; k++) {
            uint32_t vv = idx[t * 3 + k]; int found = -1;
            for (int i = 0; i < cacheSize; i++) if (lru[i] == (int)vv) { found = i; break; }
            for (int i = (found >= 0 ? found : cacheSize - 1); i > 0; i--) lru[i] = lru[i - 1];
            lru[0] = (int)vv;
        }
        (void)slot;
    };
    for (size_t t = 0; t < n; t++) {
        if (added[t]) continue;
        // выбираем треугольник с максимальной суммой score по вершинам
        float bestS = -1; uint32_t bestT = t;
        for (size_t q = 0; q < n; q++) {
            if (added[q]) continue;
            float s = 0; for (int k = 0; k < 3; k++) { int pos = -1; for (int i = 0; i < cacheSize; i++) if (lru[i] == (int)idx[q * 3 + k]) { pos = i; break; } s += score(pos); }
            if (s > bestS) { bestS = s; bestT = (uint32_t)q; }
        }
        pushTri(bestT);
        for (int round = 0; round < 64; round++) {
            // кандидаты — соседи вершин в кэше
            uint32_t cand = UINT32_MAX; float bestSc = 1e-6f;
            for (int i = 0; i < cacheSize && lru[i] >= 0; i++) {
                for (uint32_t nt : adj[lru[i]]) {
                    if (added[nt]) continue;
                    float s = 0; for (int k = 0; k < 3; k++) { int pos = -1; for (int j = 0; j < cacheSize; j++) if (lru[j] == (int)idx[nt * 3 + k]) { pos = j; break; } s += score(pos); }
                    if (s > bestSc) { bestSc = s; cand = nt; }
                }
            }
            if (cand == UINT32_MAX) break;
            pushTri(cand);
        }
    }
    idx.swap(out);
}

// ------------------------------------------------------------- QEM упрощение
void MeshBuilder::simplify(float targetRatio) {
    // Кластерное упрощение: квантование позиций в сетку, схлопывание вершин,
    // удаление вырожденных треугольников. Надёжно и быстро для LOD.
    size_t triCount = idx.size() / 3;
    size_t target = std::max<size_t>((size_t)(triCount * targetRatio), 4);
    if (triCount <= target + 4) return;
    AABB b = bounds();
    Vec3 size = maxv(b.size(), Vec3(1e-4f));
    // шаг сетки подбираем, чтобы осталось ~target вершин
    float cells = powf((float)triCount / (float)std::max<size_t>(target, 8), 1.0f / 3.0f);
    // подбираем плотность сетки, чтобы не пересжать
    Vec3 step;
    size_t bestTris = 0;
    for (int attempt = 0; attempt < 6; attempt++) {
        step = size * (1.0f / std::max(cells, 1.2f));
        std::unordered_map<uint64_t, uint32_t> probe;
        size_t tris = 0;
        for (size_t i = 0; i + 2 < idx.size(); i += 3) {
            uint64_t k[3];
            bool valid = true;
            for (int c = 0; c < 3; c++) {
                int64_t gx = (int64_t)((v[idx[i + c]].p.x - b.mn.x) / std::max(step.x, 1e-5f));
                int64_t gy = (int64_t)((v[idx[i + c]].p.y - b.mn.y) / std::max(step.y, 1e-5f));
                int64_t gz = (int64_t)((v[idx[i + c]].p.z - b.mn.z) / std::max(step.z, 1e-5f));
                k[c] = (uint64_t)(gx * 73856093) ^ (uint64_t)(gy * 19349663) ^ (uint64_t)(gz * 83492791);
            }
            if (k[0] != k[1] && k[1] != k[2] && k[0] != k[2]) tris++;
            (void)probe;
        }
        bestTris = tris;
        if (tris >= target * 7 / 10) break;
        cells *= 1.8f;
    }
    (void)bestTris;
    std::unordered_map<uint64_t, uint32_t> cluster;
    std::vector<Vec3> cpos; std::vector<Vec3> cnrm; std::vector<Vec2> cuv; std::vector<uint8_t> ccur;
    std::vector<uint32_t> remap(v.size());
    for (size_t i = 0; i < v.size(); i++) {
        int64_t gx = (int64_t)((v[i].p.x - b.mn.x) / std::max(step.x, 1e-5f));
        int64_t gy = (int64_t)((v[i].p.y - b.mn.y) / std::max(step.y, 1e-5f));
        int64_t gz = (int64_t)((v[i].p.z - b.mn.z) / std::max(step.z, 1e-5f));
        uint64_t k = (uint64_t)(gx * 73856093) ^ (uint64_t)(gy * 19349663) ^ (uint64_t)(gz * 83492791);
        auto f = cluster.find(k);
        if (f == cluster.end()) {
            cluster[k] = (uint32_t)cpos.size();
            cpos.push_back(v[i].p); cnrm.push_back(v[i].n); cuv.push_back(v[i].uv); ccur.push_back((uint8_t)v[i].curvature);
            remap[i] = (uint32_t)cpos.size() - 1;
        } else {
            uint32_t c = f->second;
            cpos[c] = cpos[c];  // усреднение не обязательно — берём первую вершину кластера
            remap[i] = c;
        }
    }
    std::vector<uint32_t> newIdx;
    newIdx.reserve(idx.size());
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        uint32_t a = remap[idx[i]], b2 = remap[idx[i + 1]], c = remap[idx[i + 2]];
        if (a == b2 || b2 == c || a == c) continue;
        newIdx.push_back(a); newIdx.push_back(b2); newIdx.push_back(c);
    }
    MeshBuilder out;
    for (size_t i = 0; i < cpos.size(); i++)
        out.addVertex(cpos[i], cnrm[i], cuv[i], (float)ccur[i]);
    for (uint32_t i : newIdx) out.idx.push_back(i);
    v.swap(out.v); idx.swap(out.idx);
}

}  // namespace bv
