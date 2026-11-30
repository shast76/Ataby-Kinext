// Kinext - iskeletli 3D karakter modelleri (glTF/GLB)
//
// Karakter modeli (KayKit Adventurers, CC0) yuklenir; kemikleri kameradan gelen vucuda baglanir.
// Deri hesabi (skinning) ve isiklandirma islemcide yapilir: her ekran kartinda ayni gorunur,
// sahnedeki diger seylerle ayni isik ve stil kullanilir. Oyuncu gorunmezken modelin kendi
// animasyonlari (bekleme, el sallama, sevinc) oynatilir.
#pragma once
#include "avatar3d.hpp"
#include "r3d.hpp"
#include <cctype>
#include <cstring>
#include <functional>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace gltfmeta {
// Kucuk JSON okuyucu: sadece GLB icindeki dugum/mesh adlarini okumak icin
struct J {
    enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
    double n = 0; std::string s; std::vector<J> a; std::vector<std::pair<std::string, J>> o;
    const J* get(const char* k) const { for (auto& [kk, v] : o) if (kk == k) return &v; return nullptr; }
};
struct Parser {
    const char* p; const char* e;
    void ws() { while (p < e && std::isspace(static_cast<unsigned char>(*p))) ++p; }
    std::string str() {
        std::string r; ++p;
        while (p < e && *p != '"') { if (*p == '\\' && p + 1 < e) { ++p; r += (*p == 'n' ? '\n' : *p); } else r += *p; ++p; }
        ++p; return r;
    }
    J val() {
        ws(); J v;
        if (p >= e) return v;
        if (*p == '{') {
            v.t = J::Obj; ++p; ws();
            while (p < e && *p != '}') { ws(); std::string k = str(); ws(); ++p; v.o.push_back({ k, val() }); ws(); if (*p == ',') ++p; ws(); }
            ++p;
        } else if (*p == '[') {
            v.t = J::Arr; ++p; ws();
            while (p < e && *p != ']') { v.a.push_back(val()); ws(); if (*p == ',') ++p; ws(); }
            ++p;
        } else if (*p == '"') { v.t = J::Str; v.s = str(); }
        else if (*p == 't') { v.t = J::Bool; v.n = 1; p += 4; }
        else if (*p == 'f') { v.t = J::Bool; p += 5; }
        else if (*p == 'n') { p += 4; }
        else { v.t = J::Num; char* end = nullptr; v.n = std::strtod(p, &end); p = (end && end > p) ? end : p + 1; }
        return v;
    }
};
inline J readJson(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    char head[20];
    if (!f.read(head, 20)) return {};
    unsigned len = 0; std::memcpy(&len, head + 12, 4);
    if (len == 0 || len > (64u << 20)) return {};
    std::string json(len, '\0');
    if (!f.read(json.data(), len)) return {};
    Parser ps{ json.data(), json.data() + json.size() };
    return ps.val();
}
// Iskeletin kemik adlari (raylib'in kemik sirasi = skin'deki eklem sirasi)
inline std::vector<std::string> jointNames(const std::string& path) {
    std::vector<std::string> out;
    J root = readJson(path);
    const J* nodes = root.get("nodes");
    const J* skins = root.get("skins");
    if (!nodes || !skins || skins->a.empty()) return out;
    const J* joints = skins->a[0].get("joints");
    if (!joints) return out;
    for (const J& j : joints->a) {
        int ni = static_cast<int>(j.n);
        const J* nm = (ni >= 0 && ni < static_cast<int>(nodes->a.size())) ? nodes->a[ni].get("name") : nullptr;
        out.push_back(nm ? nm->s : std::string());
    }
    return out;
}
// raylib'in mesh sirasi: dugumler sirayla, her dugumdeki mesh'in her parcasi (primitive) bir mesh
inline std::vector<std::string> meshNames(const std::string& path) {
    std::vector<std::string> out;
    J root = readJson(path);
    const J* nodes = root.get("nodes");
    const J* meshes = root.get("meshes");
    if (!nodes || !meshes) return out;
    for (const J& n : nodes->a) {
        const J* m = n.get("mesh");
        if (!m) continue;
        int mi = static_cast<int>(m->n);
        if (mi < 0 || mi >= static_cast<int>(meshes->a.size())) continue;
        const J& mesh = meshes->a[mi];
        const J* prims = mesh.get("primitives");
        const J* nm = n.get("name");
        std::string name = nm ? nm->s : (mesh.get("name") ? mesh.get("name")->s : std::string());
        for (size_t k = 0; k < (prims ? prims->a.size() : 1); ++k) out.push_back(name);
    }
    return out;
}
} // namespace gltfmeta

// Bir karakter modeli
struct CharModel {
    std::string id, file;
    Model model{};
    std::vector<std::string> part;          // mesh basina parca adi (Knight_Helmet ...)
    std::vector<int> parent;
    std::map<std::string, int> boneIndex;
    std::vector<Matrix> bindInv;            // bind pozunun tersi (kemik basina)
    bool ok = false;
    int bone(const char* n) const { auto it = boneIndex.find(n); return it == boneIndex.end() ? -1 : it->second; }
};

struct CharAnim { ModelAnimation anim{}; std::vector<int> toModel; };   // animasyon kemigi -> model kemigi

class CharacterModels {
public:
    static CharacterModels& get() { static CharacterModels c; return c; }
    static constexpr const char* DIR = "assets/characters3d/";
    // Karakter listesi: dosya adi ve gorunen ad
    struct Info { const char* file; const char* tr; const char* en; };
    static const std::vector<Info>& list() {
        static const std::vector<Info> L = {
            { "Knight", "Şövalye", "Knight" }, { "Barbarian", "Barbar", "Barbarian" }, { "Mage", "Büyücü", "Mage" },
            { "Ranger", "Avcı", "Ranger" }, { "Rogue", "Haydut", "Rogue" }, { "Rogue_Hooded", "Kapüşonlu", "Hooded" } };
        return L;
    }
    bool available() { load(); return !models_.empty(); }
    // Program acilirken (cizimden once) cagrilir; menude ilk kez gerekince yuklemek ekran kartini zorlar
    void preload() { load(); }
    CharModel* model(int i) { load(); if (models_.empty()) return nullptr; return &models_[std::clamp(i, 0, static_cast<int>(models_.size()) - 1)]; }
    // Animasyonu ada gore bul (yoksa nullptr)
    const ModelAnimation* anim(const std::string& name) {
        load();
        for (auto& a : anims_) if (name == a.name) return &a;
        return nullptr;
    }
    const std::vector<ModelAnimation>& anims() { load(); return anims_; }

private:
    void load() {
        if (tried_) return;
        tried_ = true;
        TraceLog(LOG_INFO, "KINEXT: karakter modelleri yukleniyor...");
        for (const Info& in : list()) {
            std::string path = std::string(DIR) + in.file + ".glb";
            if (!FileExists(path.c_str())) continue;
            CharModel c; c.id = in.file; c.file = path;
            c.model = LoadModel(path.c_str());
            if (c.model.meshCount == 0 || c.model.skeleton.boneCount == 0) { UnloadModel(c.model); continue; }
            c.part = gltfmeta::meshNames(path);
            c.part.resize(c.model.meshCount);
            const unsigned n = c.model.skeleton.boneCount;
            c.parent.resize(n); c.bindInv.resize(n);
            for (unsigned b = 0; b < n; ++b) {
                c.parent[b] = c.model.skeleton.bones[b].parent;
                c.boneIndex[c.model.skeleton.bones[b].name] = static_cast<int>(b);
                c.bindInv[b] = MatrixInvert(trsMatrix(c.model.skeleton.bindPose[b]));
            }
            for (int m = 0; m < c.model.materialCount; ++m) {   // yumusak doku filtresi
                Texture2D& t = c.model.materials[m].maps[MATERIAL_MAP_DIFFUSE].texture;
                if (t.id > 0) SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
            }
            c.ok = true;
            TraceLog(LOG_INFO, "KINEXT: %s yuklendi (%d parca, %u kemik)", in.file, c.model.meshCount, c.model.skeleton.boneCount);
            models_.push_back(std::move(c));
        }
        // Animasyonlar: ayni iskelet (Rig_Medium), kemik sirasi farkli olabilir; isimle eslesir
        for (const char* f : { "Rig_Medium_General.glb", "Rig_Medium_Simulation.glb", "Rig_Medium_MovementBasic.glb" }) {
            std::string path = std::string(DIR) + f;
            if (!FileExists(path.c_str())) continue;
            int count = 0;
            ModelAnimation* a = LoadModelAnimations(path.c_str(), &count);
            for (int i = 0; i < count; ++i) anims_.push_back(a[i]);
            // dizi bellegi (isim ve pozlar) animasyonlarla birlikte yasar: serbest birakilmaz
            animBlocks_.push_back(a);
            animBones_.push_back(animBoneNames(path));
            for (int i = 0; i < count; ++i) animFile_.push_back(static_cast<int>(animBones_.size()) - 1);
        }
    }
    static std::vector<std::string> animBoneNames(const std::string& path) { return gltfmeta::jointNames(path); }
public:
    static Matrix trsMatrix(const Transform& t) {
        return MatrixMultiply(MatrixMultiply(MatrixScale(t.scale.x, t.scale.y, t.scale.z), QuaternionToMatrix(t.rotation)),
                              MatrixTranslate(t.translation.x, t.translation.y, t.translation.z));
    }
    // animasyon kemigi i -> model kemigi
    int mapBone(const CharModel& c, const ModelAnimation* a, int i) {
        size_t k = static_cast<size_t>(a - anims_.data());
        if (k >= animFile_.size()) return -1;
        const auto& names = animBones_[animFile_[k]];
        if (i >= static_cast<int>(names.size())) return -1;
        return c.bone(names[i].c_str());
    }
private:
    bool tried_ = false;
    std::vector<CharModel> models_;
    std::vector<ModelAnimation> anims_;
    std::vector<ModelAnimation*> animBlocks_;
    std::vector<std::vector<std::string>> animBones_;
    std::vector<int> animFile_;
};

// Karakter secenekleri
struct CharLook {
    int character = 0;      // CharacterModels::list() sirasi
    bool headgear = true;   // kask / sapka / kapuson
    bool cape = true;       // pelerin / sadak
    int height = 1;         // 0 orijinal (tiknaz), 1 orta, 2 uzun
};

namespace char3d {

inline bool isHeadgear(const std::string& p) {
    for (const char* k : { "Helmet", "Hat", "Mask", "Hood" }) if (p.find(k) != std::string::npos) return true;
    return false;
}
inline bool isCape(const std::string& p) { return p.find("Cape") != std::string::npos || p.find("Quiver") != std::string::npos; }

// Animasyon karesinden poz (model kemik sirasinda, global donusumler)
inline void poseFromAnim(CharModel& c, const ModelAnimation& a, float t, std::vector<Transform>& pose) {
    const unsigned n = c.model.skeleton.boneCount;
    pose.assign(c.model.skeleton.bindPose, c.model.skeleton.bindPose + n);
    if (a.keyframeCount <= 0) return;
    float fr = std::fmod(t * 60.f, static_cast<float>(a.keyframeCount));
    int f0 = static_cast<int>(fr), f1 = (f0 + 1) % a.keyframeCount;
    float k = fr - f0;
    for (unsigned i = 0; i < a.boneCount; ++i) {
        int mb = CharacterModels::get().mapBone(c, &a, static_cast<int>(i));
        if (mb < 0) continue;
        const Transform& A = a.keyframePoses[f0][i];
        const Transform& B = a.keyframePoses[f1][i];
        pose[mb] = { Vector3Lerp(A.translation, B.translation, k), QuaternionSlerp(A.rotation, B.rotation, k), Vector3Lerp(A.scale, B.scale, k) };
    }
}

// Boy ayari: bacak, govde ve kollari uzatir (animasyon pozlarinda da)
inline void stretch(CharModel& c, std::vector<Transform>& pose, int height) {
    if (height <= 0) return;
    const float legS = height == 1 ? 1.3f : 1.6f, bodyS = height == 1 ? 1.15f : 1.3f, armS = height == 1 ? 1.15f : 1.3f;
    const unsigned n = c.model.skeleton.boneCount;
    std::vector<float> s(n, 1.f);
    for (const char* b : { "lowerleg.l", "lowerleg.r", "foot.l", "foot.r" }) if (c.bone(b) >= 0) s[c.bone(b)] = legS;
    for (const char* b : { "chest", "head", "upperarm.l", "upperarm.r" }) if (c.bone(b) >= 0) s[c.bone(b)] = bodyS;
    for (const char* b : { "lowerarm.l", "lowerarm.r", "wrist.l", "wrist.r" }) if (c.bone(b) >= 0) s[c.bone(b)] = armS;
    // kemik ofsetlerini ebeveyne gore olcekle, cocuklar kaydirmayi miras alir
    std::vector<Vector3> shift(n, Vector3{ 0, 0, 0 });
    std::vector<int> order; std::vector<bool> done(n, false);
    std::function<void(int)> visit = [&](int b) { if (done[b]) return; if (c.parent[b] >= 0) visit(c.parent[b]); done[b] = true; order.push_back(b); };
    for (unsigned b = 0; b < n; ++b) visit(static_cast<int>(b));
    std::vector<Vector3> orig(n);
    for (unsigned b = 0; b < n; ++b) orig[b] = pose[b].translation;
    for (int b : order) {
        int p = c.parent[b];
        if (p < 0) continue;
        Vector3 off = Vector3Subtract(orig[b], orig[p]);
        shift[b] = Vector3Add(shift[p], Vector3Scale(off, s[b] - 1.f));
        pose[b].translation = Vector3Add(orig[b], shift[b]);
    }
}

inline const char* strdupName(const char* base, const char* sfx) {
    static std::map<std::string, std::string> cache;
    std::string k = std::string(base) + sfx;
    return cache.emplace(k, k).first->second.c_str();
}

// Canli poz: oyuncunun iskeletinden kemik yonleri (model uzayinda)
inline void poseFromBody(CharModel& c, const Body3& body, float yaw, std::vector<Transform>& pose) {
    const unsigned n = c.model.skeleton.boneCount;
    const Transform* bind = c.model.skeleton.bindPose;
    pose.assign(bind, bind + n);
    Quaternion inv = QuaternionFromAxisAngle({ 0, 1, 0 }, -yaw);
    auto M = [&](Vector3 w) { return Vector3RotateByQuaternion(w, inv); };   // dunya yonu -> model yonu
    // oyuncunun sol eli modelin hangi koluna denk geliyor (ayna / arkadan gorunus)
    Vector3 modelLeftWorld = Vector3RotateByQuaternion({ 1, 0, 0 }, QuaternionFromAxisAngle({ 0, 1, 0 }, yaw));
    bool same = Vector3DotProduct(Vector3Subtract(body[ShoulderLeft], body[ShoulderRight]), modelLeftWorld) > 0;
    auto J = [&](Joint left, Joint right, bool modelLeft) { return (modelLeft == same) ? body[left] : body[right]; };
    (void)J;
    struct Drive { const char* bone; const char* child; Vector3 target; };
    std::vector<Drive> drives;
    Vector3 spineDir = M(Vector3Subtract(body[ShoulderCenter], body[HipCenter]));
    Vector3 headDir = M(Vector3Subtract(body[Head], body[ShoulderCenter]));
    drives.push_back({ "spine", "chest", spineDir });
    drives.push_back({ "chest", "head", spineDir });
    drives.push_back({ "head", nullptr, Vector3Normalize(Vector3Add(Vector3Normalize(headDir), Vector3Normalize(spineDir))) });
    for (int side = 0; side < 2; ++side) {
        bool ml = side == 0;   // modelin sol kolu
        Joint sh = (ml == same) ? ShoulderLeft : ShoulderRight, el = (ml == same) ? ElbowLeft : ElbowRight, wr = (ml == same) ? WristLeft : WristRight;
        Joint hi = (ml == same) ? HipLeft : HipRight, kn = (ml == same) ? KneeLeft : KneeRight, an = (ml == same) ? AnkleLeft : AnkleRight;
        const char* sfx = ml ? ".l" : ".r";
        drives.push_back({ strdupName("upperarm", sfx), strdupName("lowerarm", sfx), M(Vector3Subtract(body[el], body[sh])) });
        drives.push_back({ strdupName("lowerarm", sfx), strdupName("wrist", sfx), M(Vector3Subtract(body[wr], body[el])) });
        drives.push_back({ strdupName("upperleg", sfx), strdupName("lowerleg", sfx), M(Vector3Subtract(body[kn], body[hi])) });
        drives.push_back({ strdupName("lowerleg", sfx), strdupName("foot", sfx), M(Vector3Subtract(body[an], body[kn])) });
    }
    std::vector<Quaternion> D(n, QuaternionIdentity());
    std::vector<int> driven(n, -1);
    for (size_t i = 0; i < drives.size(); ++i) { int b = c.bone(drives[i].bone); if (b >= 0) driven[b] = static_cast<int>(i); }
    // ayaklar duz kalsin: kalcanin donusunu alir
    std::vector<bool> flat(n, false);
    for (const char* b : { "foot.l", "foot.r", "toes.l", "toes.r" }) if (c.bone(b) >= 0) flat[c.bone(b)] = true;
    std::vector<bool> done(n, false);
    std::function<void(int)> solve = [&](int b) {
        if (done[b]) return;
        int p = c.parent[b];
        if (p >= 0) solve(p);
        Quaternion Dp = p >= 0 ? D[p] : QuaternionIdentity();
        if (driven[b] >= 0) {
            const Drive& d = drives[driven[b]];
            Vector3 bindDir;
            int ch = d.child ? c.bone(d.child) : -1;
            bindDir = ch >= 0 ? Vector3Subtract(bind[ch].translation, bind[b].translation) : Vector3{ 0, 1, 0 };
            if (Vector3Length(bindDir) > 1e-6f && Vector3Length(d.target) > 1e-6f)
                D[b] = QuaternionFromVector3ToVector3(Vector3Normalize(bindDir), Vector3Normalize(d.target));
            else D[b] = Dp;
        } else if (flat[b]) {
            int hips = c.bone("hips");
            D[b] = hips >= 0 ? D[hips] : QuaternionIdentity();
        } else D[b] = Dp;
        pose[b].rotation = QuaternionNormalize(QuaternionMultiply(D[b], bind[b].rotation));
        if (p >= 0) pose[b].translation = Vector3Add(pose[p].translation, Vector3RotateByQuaternion(Vector3Subtract(bind[b].translation, bind[p].translation), Dp));
        done[b] = true;
    };
    for (unsigned b = 0; b < n; ++b) solve(static_cast<int>(b));
}

// Deri hesabi + isikli dokulu cizim. W: model -> dunya
inline void drawSkinned(CharModel& c, const std::vector<Transform>& pose, const Matrix& W, const CharLook& look, float alphaMul = 1.f) {
    const unsigned n = c.model.skeleton.boneCount;
    static std::vector<Matrix> B; B.resize(n);
    for (unsigned b = 0; b < n; ++b) B[b] = MatrixMultiply(c.bindInv[b], CharacterModels::trsMatrix(pose[b]));
    Matrix NW = MatrixTranspose(MatrixInvert(W));
    static std::vector<Vector3> P, N;
    for (int m = 0; m < c.model.meshCount; ++m) {
        const std::string& part = c.part[m];
        if (!look.headgear && isHeadgear(part)) continue;
        if (!look.cape && isCape(part)) continue;
        Mesh& mesh = c.model.meshes[m];
        const int vc = mesh.vertexCount;
        P.resize(vc); N.resize(vc);
        for (int v = 0; v < vc; ++v) {
            Vector3 p0 = { mesh.vertices[v * 3], mesh.vertices[v * 3 + 1], mesh.vertices[v * 3 + 2] };
            Vector3 n0 = mesh.normals ? Vector3{ mesh.normals[v * 3], mesh.normals[v * 3 + 1], mesh.normals[v * 3 + 2] } : Vector3{ 0, 1, 0 };
            Vector3 ps = { 0, 0, 0 }, ns = { 0, 0, 0 };
            float wsum = 0;
            if (mesh.boneWeights && mesh.boneIndices) {
                for (int k = 0; k < 4; ++k) {
                    float w = mesh.boneWeights[v * 4 + k];
                    if (w <= 0) continue;
                    unsigned bi = mesh.boneIndices[v * 4 + k];
                    if (bi >= n) continue;
                    const Matrix& M = B[bi];
                    ps = Vector3Add(ps, Vector3Scale(Vector3Transform(p0, M), w));
                    Vector3 nn = { n0.x * M.m0 + n0.y * M.m4 + n0.z * M.m8, n0.x * M.m1 + n0.y * M.m5 + n0.z * M.m9, n0.x * M.m2 + n0.y * M.m6 + n0.z * M.m10 };
                    ns = Vector3Add(ns, Vector3Scale(nn, w));
                    wsum += w;
                }
            }
            if (wsum <= 0) { ps = p0; ns = n0; }
            P[v] = Vector3Transform(ps, W);
            Vector3 q = { ns.x * NW.m0 + ns.y * NW.m4 + ns.z * NW.m8, ns.x * NW.m1 + ns.y * NW.m5 + ns.z * NW.m9, ns.x * NW.m2 + ns.y * NW.m6 + ns.z * NW.m10 };
            N[v] = Vector3Normalize(q);
        }
        Texture2D tex = c.model.materials[c.model.meshMaterial[m]].maps[MATERIAL_MAP_DIFFUSE].texture;
        Color tint = c.model.materials[c.model.meshMaterial[m]].maps[MATERIAL_MAP_DIFFUSE].color;
        const int tri = mesh.triangleCount;
        rlSetTexture(tex.id);
        rlBegin(RL_TRIANGLES);
        for (int t = 0; t < tri; ++t) {
            rlCheckRenderBatchLimit(3);
            for (int k = 0; k < 3; ++k) {
                int v = mesh.indices ? mesh.indices[t * 3 + k] : t * 3 + k;
                Color L = r3d::shadeColor(tint, P[v], N[v], 0.25f);
                rlColor4ub(L.r, L.g, L.b, static_cast<unsigned char>(L.a * alphaMul));
                if (mesh.texcoords) rlTexCoord2f(mesh.texcoords[v * 2], mesh.texcoords[v * 2 + 1]);
                rlNormal3f(N[v].x, N[v].y, N[v].z);
                rlVertex3f(P[v].x, P[v].y, P[v].z);
            }
        }
        rlEnd();
        rlSetTexture(0);
    }
}

// Modeli oyuncunun yerine yerlestir: kalca ayni x/z'de, ayaklar yerde, toplam boy = targetHeight
inline Matrix placement(CharModel& c, const std::vector<Transform>& pose, Vector3 hipWorld, float yaw, float targetHeight, float& scaleOut) {
    static std::map<const CharModel*, std::pair<float, float>> cache;   // (bind ayak yuksekligi, bind tepe yuksekligi)
    auto it = cache.find(&c);
    if (it == cache.end()) {
        float footB = 1e9f;
        for (const char* b : { "toes.l", "toes.r", "foot.l", "foot.r" }) { int i = c.bone(b); if (i >= 0) footB = (std::min)(footB, c.model.skeleton.bindPose[i].translation.y); }
        BoundingBox bb = GetModelBoundingBox(c.model);
        it = cache.emplace(&c, std::make_pair(footB > 1e8f ? 0.f : footB, bb.max.y)).first;
    }
    const float bindFoot = it->second.first, bindTop = it->second.second;
    float minY = 1e9f;
    for (const char* b : { "toes.l", "toes.r", "foot.l", "foot.r" }) { int i = c.bone(b); if (i >= 0) minY = (std::min)(minY, pose[i].translation.y); }
    if (minY > 1e8f) minY = bindFoot;
    int head = c.bone("head");
    float headGrow = head >= 0 ? pose[head].translation.y - c.model.skeleton.bindPose[head].translation.y : 0.f;
    // modelin bu pozdaki boyu: tepe + (bacak uzamasi) + (govde uzamasi)
    float ground = minY - bindFoot;   // ayak tabaninin model uzayindaki yuksekligi
    float height = (bindTop + (headGrow > 0 ? headGrow : 0.f)) - ground;
    float s = targetHeight / (std::max)(0.2f, height);
    scaleOut = s;
    int hips = c.bone("hips");
    Vector3 hx = hips >= 0 ? pose[hips].translation : Vector3{ 0, 0, 0 };
    Matrix Ry = MatrixRotateY(yaw);
    Vector3 off = Vector3Transform({ hx.x * s, 0, hx.z * s }, Ry);
    return MatrixMultiply(MatrixMultiply(MatrixScale(s, s, s), Ry), MatrixTranslate(hipWorld.x - off.x, -ground * s, hipWorld.z - off.z));
}

} // namespace char3d

// Oyuncunun 3D karakterini ciz. Model yoksa false (eski insan avatarina donulur).
// animName bos degilse ve oyuncu gorunmuyorsa (body gecersiz) o animasyon oynatilir.
inline bool drawCharacter3D(const Body3& body, const CharLook& look, float time, const char* idleAnim = "Idle_A",
                            Vector3 rootIfIdle = { 0, 0, 0 }, float yawIfIdle = PI) {
    CharModel* c = CharacterModels::get().model(look.character);
    if (!c || !c->ok) return false;
    static std::vector<Transform> pose;
    float yaw;
    Vector3 hip;
    float targetHip;
    if (body.valid) {
        yaw = std::atan2(body.fwd.x, body.fwd.z);
        char3d::poseFromBody(*c, body, yaw, pose);
        hip = body[HipCenter];
        targetHip = (std::max)(0.8f, body[Head].y + body.torso * 0.35f);   // oyuncunun toplam boyu
    } else {
        const ModelAnimation* a = CharacterModels::get().anim(idleAnim ? idleAnim : "Idle_A");
        if (!a) a = CharacterModels::get().anim("Idle_A");
        if (a) char3d::poseFromAnim(*c, *a, time, pose);
        else pose.assign(c->model.skeleton.bindPose, c->model.skeleton.bindPose + c->model.skeleton.boneCount);
        yaw = yawIfIdle; hip = rootIfIdle; targetHip = 1.45f;
    }
    char3d::stretch(*c, pose, look.height);
    float s = 1;
    Matrix W = char3d::placement(*c, pose, hip, yaw, targetHip, s);
    char3d::drawSkinned(*c, pose, W, look);
    return true;
}

// Karakter modelinin bir elinin dunyadaki yeri ve on kol yonu (drawCharacter3D ile ayni poz).
// Model kollari oyuncunun iskeletinden kisa/uzun olabilir: raket ve top bu noktaya baglanir ki
// cizilen elin icinde dursun. handJ: oyuncunun eli (HandLeft / HandRight).
inline bool characterHand(const Body3& body, const CharLook& look, Joint handJ, Vector3& pos, Vector3& fore) {
    if (!body.valid) return false;
    CharModel* c = CharacterModels::get().model(look.character);
    if (!c || !c->ok) return false;
    static std::vector<Transform> pose;
    const float yaw = std::atan2(body.fwd.x, body.fwd.z);
    char3d::poseFromBody(*c, body, yaw, pose);
    char3d::stretch(*c, pose, look.height);
    float s = 1;
    Matrix W = char3d::placement(*c, pose, body[HipCenter], yaw, (std::max)(0.8f, body[Head].y + body.torso * 0.35f), s);
    // oyuncunun bu eli modelin hangi koluna denk geliyor (poseFromBody ile ayni kural)
    Vector3 modelLeftWorld = Vector3RotateByQuaternion({ 1, 0, 0 }, QuaternionFromAxisAngle({ 0, 1, 0 }, yaw));
    bool same = Vector3DotProduct(Vector3Subtract(body[ShoulderLeft], body[ShoulderRight]), modelLeftWorld) > 0;
    bool modelLeft = (handJ == HandLeft) == same;
    const char* sfx = modelLeft ? ".l" : ".r";
    int slot = c->bone(char3d::strdupName("handslot", sfx)), hand = c->bone(char3d::strdupName("hand", sfx));
    int wr = c->bone(char3d::strdupName("wrist", sfx)), la = c->bone(char3d::strdupName("lowerarm", sfx));
    if (wr < 0 || la < 0) return false;
    auto world = [&](int b) { return Vector3Transform(pose[b].translation, W); };
    Vector3 w = world(wr), f = Vector3Subtract(w, world(la));
    if (Vector3Length(f) < 1e-5f) return false;
    fore = Vector3Normalize(f);
    pos = slot >= 0 ? world(slot) : hand >= 0 ? world(hand) : w;
    return true;
}

