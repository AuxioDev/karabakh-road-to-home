#include "game/WorldArt.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>
#include <initializer_list>

namespace WorldArt {

namespace {
    bool      loaded = false;
    Shader    lit = {}, skin = {}, vm = {}, propsFx = {}, terrainFx = {}, skyFx = {};
    Texture2D boxTex[(int)Tex::COUNT] = {};
    Texture2D grass = {}, ground = {}, rock = {}, sky = {}, glow = {}, blob = {};
    Model     propModels[(int)Prop::COUNT] = {};
    Model     skyBox = {};

    Texture2D LoadTiled(const char* path) {
        if (!FileExists(path)) { TraceLog(LOG_WARNING, "ART: %s missing", path); return {}; }
        Texture2D t = LoadTexture(path);
        GenTextureMipmaps(&t);
        SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);        // anisotropy alone does not turn the mipmaps on
        SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_8X);
        SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
        return t;
    }

    void Free(Texture2D& t) { if (t.id) UnloadTexture(t); t = {}; }
    void Free(Model& m)     { if (m.meshCount > 0) UnloadModel(m); m = {}; }
    void Free(Shader& s)    { if (s.id && s.id != rlGetShaderIdDefault()) UnloadShader(s); s = {}; }
}

void Load() {
    if (loaded || !IsWindowReady()) return;
    loaded    = true;
    lit       = LoadShader("data/shaders/lit.vs",       "data/shaders/lit.fs");
    skin      = LoadShader("data/shaders/lit_skin.vs",  "data/shaders/lit.fs");
    vm        = LoadShader("data/shaders/viewmodel.vs", "data/shaders/lit.fs");
    propsFx   = LoadShader("data/shaders/props.vs",     "data/shaders/props.fs");
    terrainFx = LoadShader("data/shaders/terrain.vs",   "data/shaders/terrain.fs");
    skyFx     = LoadShader("data/shaders/sky.vs",       "data/shaders/sky.fs");
    for (Shader* s : { &skin, &vm }) s->locs[SHADER_LOC_BONE_MATRICES] = GetShaderLocation(*s, "boneMatrices");
    SetLight({ 1.f, 1.f, 1.f });

    grass  = LoadTiled("data/textures/world/sparse_grass.png");
    ground = LoadTiled("data/textures/world/brown_mud_dry.png");
    rock   = LoadTiled("data/textures/world/rock_face_03.png");
    boxTex[(int)Tex::PLASTER] = LoadTiled("data/textures/world/cracked_concrete_wall.png");
    boxTex[(int)Tex::ROCK]    = rock;

    if (FileExists("data/textures/world/sky_overcast.png")) {
        sky    = LoadTexture("data/textures/world/sky_overcast.png");
        SetTextureFilter(sky, TEXTURE_FILTER_BILINEAR);
        skyBox = LoadModelFromMesh(GenMeshCube(20.f, 20.f, 20.f));
        skyBox.materials[0].shader = skyFx;
        skyBox.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = sky;
    }

    Image im = GenImageGradientRadial(64, 64, 0.f, WHITE, BLACK);   // additive: black = nothing
    glow = LoadTextureFromImage(im);
    UnloadImage(im);
    im = GenImageColor(64, 64, BLANK);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float r = sqrtf((x - 31.5f) * (x - 31.5f) + (y - 31.5f) * (y - 31.5f)) / 31.5f;
            float k = Clamp(1.f - r, 0.f, 1.f);
            ImageDrawPixel(&im, x, y, { 0, 0, 0, (unsigned char)(150.f * k * k * (3.f - 2.f * k)) });
        }
    blob = LoadTextureFromImage(im);
    UnloadImage(im);

    static const char* kProps[(int)Prop::COUNT] = {
        "m939", "ammo_box", "old_military_crate", "Television_01", "WoodenTable_01", "sofa_03",
    };
    for (int i = 0; i < (int)Prop::COUNT; i++)
        propModels[i] = LoadLit(TextFormat("data/models/props/%s.glb", kProps[i]));
}

void Unload() {
    if (!loaded) return;
    loaded = false;
    for (Model& m : propModels) Free(m);
    Free(skyBox);
    Free(boxTex[(int)Tex::PLASTER]);
    boxTex[(int)Tex::ROCK] = {};
    Free(grass); Free(ground); Free(rock); Free(sky); Free(glow); Free(blob);
    Free(lit); Free(skin); Free(vm); Free(propsFx); Free(terrainFx); Free(skyFx);
}

Shader SkinShader()      { return skin; }
Shader ViewModelShader() { return vm; }

Model LoadLit(const char* path) {
    if (!FileExists(path)) { TraceLog(LOG_WARNING, "ART: %s missing", path); return {}; }
    Model m = LoadModel(path);
    for (int i = 0; i < m.materialCount; i++) {
        m.materials[i].shader = lit;
        Texture2D& t = m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture;
        if (t.width > 1) { GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR); }
    }
    return m;
}

void SetLight(Vector3 tint) {
    for (Shader s : { lit, skin, vm, propsFx })
        if (s.id) SetShaderValue(s, GetShaderLocation(s, "lightTint"), &tint, SHADER_UNIFORM_VEC3);
}

void DrawSky(Camera3D cam) {
    if (skyBox.meshCount == 0) return;
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    DrawModel(skyBox, cam.position, 1.f, WHITE);
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}

void SetupTerrain(Model& terrain) {
    Load();
    if (!terrainFx.id || !grass.id || !ground.id || !rock.id) return;
    // Any free map slots do: raylib binds each one to the location given here.
    terrainFx.locs[SHADER_LOC_MAP_SPECULAR]  = GetShaderLocation(terrainFx, "texGrass");
    terrainFx.locs[SHADER_LOC_MAP_NORMAL]    = GetShaderLocation(terrainFx, "texGround");
    terrainFx.locs[SHADER_LOC_MAP_ROUGHNESS] = GetShaderLocation(terrainFx, "texRock");
    Material& m = terrain.materials[0];
    m.shader = terrainFx;
    m.maps[MATERIAL_MAP_SPECULAR].texture  = grass;
    m.maps[MATERIAL_MAP_NORMAL].texture    = ground;
    m.maps[MATERIAL_MAP_ROUGHNESS].texture = rock;
}

void BeginProps() { if (propsFx.id) BeginShaderMode(propsFx); }
void EndProps()   { if (propsFx.id) EndShaderMode(); }

void DrawBox(Vector3 c, Vector3 size, Tex tex, float tile, Color tint) {
    const Texture2D& t = boxTex[(int)tex];
    if (!t.id) { DrawCubeV(c, size, tint); return; }
    Vector3 h = Vector3Scale(size, 0.5f);
    // Each face: its outward axis and the two edges, counter-clockwise from outside.
    struct Face { Vector3 n, u, v; };
    static const Face kFaces[6] = {
        { { 0, 0, 1 }, { 1, 0, 0 },  { 0, 1, 0 } },  { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } },
        { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } },  { { -1, 0, 0 }, { 0, 0, 1 },  { 0, 1, 0 } },
        { { 0, 1, 0 }, { 1, 0, 0 },  { 0, 0, -1 } }, { { 0, -1, 0 }, { 1, 0, 0 },  { 0, 0, 1 } },
    };
    rlSetTexture(t.id);
    rlBegin(RL_QUADS);
    rlColor4ub(tint.r, tint.g, tint.b, tint.a);
    for (const Face& f : kFaces) {
        float lu = fabsf(Vector3DotProduct(f.u, size)) / tile, lv = fabsf(Vector3DotProduct(f.v, size)) / tile;
        const float k[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
        rlNormal3f(f.n.x, f.n.y, f.n.z);
        for (const auto& q : k) {
            Vector3 d = Vector3Add(f.n, Vector3Add(Vector3Scale(f.u, q[0]), Vector3Scale(f.v, q[1])));
            rlTexCoord2f((q[0] * 0.5f + 0.5f) * lu, (0.5f - q[1] * 0.5f) * lv);
            rlVertex3f(c.x + d.x * h.x, c.y + d.y * h.y, c.z + d.z * h.z);
        }
    }
    rlEnd();
    rlSetTexture(0);
}

bool HasProp(Prop p) { return propModels[(int)p].meshCount > 0; }

void DrawProp(Prop p, Vector3 pos, float yawDeg, float scale, float rollDeg) {
    const Model& m = propModels[(int)p];
    if (m.meshCount == 0) return;
    Matrix x = MatrixMultiply(MatrixScale(scale, scale, scale), MatrixRotateY(yawDeg * DEG2RAD));
    x = MatrixMultiply(MatrixMultiply(x, MatrixRotateX(rollDeg * DEG2RAD)), MatrixTranslate(pos.x, pos.y, pos.z));
    for (int i = 0; i < m.meshCount; i++) DrawMesh(m.meshes[i], m.materials[m.meshMaterial[i]], x);
}

void DrawShadow(Vector3 pos, float rx, float rz, const std::function<float(float, float)>& groundAt) {
    if (!blob.id) return;
    const int nx = 2 + (int)(rx * 2.f), nz = 2 + (int)(rz * 2.f);   // enough cells to follow the slope
    auto vertex = [&](int i, int j) {
        float u = (float)i / nx, v = (float)j / nz;
        float x = pos.x + (u * 2.f - 1.f) * rx, z = pos.z + (v * 2.f - 1.f) * rz;
        rlTexCoord2f(u, v);
        rlVertex3f(x, (groundAt ? groundAt(x, z) : pos.y) + 0.04f, z);
    };
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlSetTexture(blob.id);
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    for (int j = 0; j < nz; j++)
        for (int i = 0; i < nx; i++) {
            vertex(i, j); vertex(i, j + 1); vertex(i + 1, j + 1); vertex(i + 1, j);
        }
    rlEnd();
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

void DrawGlow(Camera3D cam, Vector3 pos, float size, Color color) {
    if (!glow.id) { DrawSphereEx(pos, size * 0.3f, 6, 8, color); return; }
    BeginBlendMode(BLEND_ADDITIVE);
    rlDisableDepthMask();
    DrawBillboard(cam, glow, pos, size, color);
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    EndBlendMode();
}

} // namespace WorldArt
