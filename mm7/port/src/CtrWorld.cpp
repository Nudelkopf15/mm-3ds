#include "CtrProfile.h"
#include "CtrWorld.h"
#include <span>
#include <numeric>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>
#include <glm/gtc/matrix_transform.hpp>
#include "Library/Logger/Logger.h"
#include "world_shbin.h"

glm::mat4 ctrViewMatrix(const CtrCamera &c) { // Same as in OpenGLRenderer.
    float yaw = 2.0f * M_PI * c.yaw / 2048.0f, pitch = 2.0f * M_PI * -c.pitch / 2048.0f;
    glm::vec3 pos(c.pos.x, c.pos.y, c.pos.z);
    return glm::lookAtLH(pos, pos - glm::vec3(std::cos(yaw), std::sin(yaw), std::tan(pitch)), glm::vec3(0, 0, 1));
}

C3D_Mtx toC3D(const glm::mat4 &m) {
    C3D_Mtx r;
    for (int i = 0; i < 4; i++) r.r[i] = FVec4_New(m[0][i], m[1][i], m[2][i], m[3][i]);
    return r;
}

void CtrWorld::init() {
    _shader = DVLB_ParseFile((u32 *)world_shbin, world_shbin_size);
    shaderProgramInit(&_program);
    shaderProgramSetVsh(&_program, &_shader->DVLE[0]);
    auto uniform = [&](const char *name) { return shaderInstanceGetUniformLocation(_program.vertexShader, name); };
    _uMvp = uniform("mvp"); _uPlace = uniform("place"); _uTexture = uniform("texmtx"); _uSun = uniform("sundir"); _uAmbient = uniform("sunamb");
    _uDiffuse = uniform("sundif"); _uLightPos = uniform("lpos"); _uLightColor = uniform("lcol"); _uLights = uniform("lights"); _uManyLights = uniform("manylights");
}

void CtrWorld::destroy() { // The GPU is idle by now.
    releaseTerrain();
    releaseModels();
    for (auto &[_, pointer] : _oldVertices) linearFree(pointer);
    for (auto &[_, texture] : _oldTextures) CtrTexture::destroy(texture);
    _oldVertices.clear();
    _oldTextures.clear();
    if (_shader) { shaderProgramFree(&_program); DVLB_Free(_shader); _shader = nullptr; }
}

static float smooth(float a, float b, float x) {
    if (a >= b) return 0;
    x = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}

void CtrWorld::begin(const CtrCamera &c, const CtrLighting &lighting, const CtrFog &fog, int canvasHeight, Recti target) {
    _buildTicks = 0;
    _chain = false;
    _firstPicture = _models.empty();
    _begun = svcGetSystemTick();
    triangles = batches = 0;
    _near = c.nearClip; _far = c.farClip;
    float aspect = float(c.viewport.w) / c.viewport.h;
    _tanY = std::tan(glm::radians(c.fovY) / 2);
    _tanX = _tanY * aspect;
    _view = ctrViewMatrix(c);

    C3D_BindProgram(&_program);
    C3D_AttrInfo *attributes = C3D_GetAttrInfo();
    AttrInfo_Init(attributes);
    AttrInfo_AddLoader(attributes, 0, GPU_SHORT, 4);
    AttrInfo_AddLoader(attributes, 1, GPU_SHORT, 2);
    AttrInfo_AddLoader(attributes, 2, GPU_BYTE, 4);

    C3D_SetViewport(target.x, canvasHeight - target.y - target.h, target.w, target.h);
    C3D_Mtx projection, view = toC3D(_view), mvp;
    Mtx_Persp(&projection, glm::radians(c.fovY), aspect, _near, _far, false);
    Mtx_Multiply(&mvp, &projection, &view);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, _uMvp, &mvp);

    // Depth is linear, from 1 at the near to 0 at the far plane. Fog is looked up by depth, so it needs even steps.
    C3D_DepthMap(false, -1.0f / _near, 0.0f);
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
    C3D_CullFace(GPU_CULL_BACK_CCW);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);

    C3D_FVUnifSet(GPU_VERTEX_SHADER, _uSun, lighting.sun.x, lighting.sun.y, lighting.sun.z, 0);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, _uAmbient, lighting.ambient.r, lighting.ambient.g, lighting.ambient.b, 0);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, _uDiffuse, lighting.diffuse.r, lighting.diffuse.g, lighting.diffuse.b, 0);
    _lights.clear();
    for (const CtrLight &light : lighting.lights)
        if (light.radius >= 1 && (light.color.r > 0 || light.color.g > 0 || light.color.b > 0) && isVisible(light.pos, light.radius))
            _lights.push_back(light);
    _lightsDirty = true;
    pickLights(c.pos, 0);

    float table[256];
    auto clear = [&](int i) { // Share of the unfogged color.
        float d = _far - (_far - _near) * i / 128.0f;
        return 1 - (fog.weakDensity + (fog.strongDensity - fog.weakDensity) * smooth(fog.weak, fog.strong, d) + (1 - fog.strongDensity) * smooth(fog.strong, fog.clip, d));
    };
    for (int i = 0; i < 128; i++) { table[i] = clear(i); table[i + 128] = clear(i + 1) - table[i]; }
    FogLut_FromArray(&_fogLut, table);
    C3D_FogLutBind(&_fogLut);
    Color f = fog.color.toColor();
    C3D_FogColor(f.r | f.g << 8 | f.b << 16);
    C3D_FogGasMode(GPU_FOG, GPU_PLAIN_DENSITY, false);
    for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
}

bool CtrWorld::pickLights(Vec3f center, float radius) {
    static constexpr int COUNT = 8;
    if (_lights.empty() && !_lightsDirty) return true;
    static std::vector<std::pair<float, const CtrLight *>> near;
    near.clear();
    for (const CtrLight &light : _lights) {
        float distance = (light.pos - center).length();
        if (distance < light.radius + radius) near.emplace_back(distance - light.radius, &light);
    }
    std::ranges::sort(near, {}, &std::pair<float, const CtrLight *>::first);
    if (near.size() > COUNT) near.resize(COUNT);
    if (!_lightsDirty && std::ranges::equal(near, _lightsInUse, {}, &std::pair<float, const CtrLight *>::second)) return true;
    _lightsDirty = false;
    _lightsInUse.clear();
    for (auto [_, light] : near) _lightsInUse.push_back(light);
    int used = near.size() > 4 ? COUNT : 4;
    if (!near.empty()) for (int i = 0; i < used; i++) {
        CtrLight light = i < int(near.size()) ? *near[i].second : CtrLight();
        C3D_FVUnifSet(GPU_VERTEX_SHADER, _uLightPos + i, light.pos.x, light.pos.y, light.pos.z, light.radius >= 1 ? 1 / (light.radius * light.radius) : 1);
        C3D_FVUnifSet(GPU_VERTEX_SHADER, _uLightColor + i, light.color.r, light.color.g, light.color.b, 0);
    }
    C3D_BoolUnifSet(GPU_VERTEX_SHADER, _uLights, !near.empty());
    C3D_BoolUnifSet(GPU_VERTEX_SHADER, _uManyLights, near.size() > 4);
    return false;
}

void CtrWorld::end() {
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_DepthMap(true, -1.0f, 0.0f);
    C3D_CullFace(GPU_CULL_NONE);
}

bool CtrWorld::isVisible(Vec3f center, float radius) const {
    glm::vec4 p = _view * glm::vec4(center.x, center.y, center.z, 1);
    float d = -p.z;
    if (d < _near - radius || d > _far + radius) return false;
    return std::abs(p.x) <= d * _tanX + radius * std::sqrt(1 + _tanX * _tanX) && std::abs(p.y) <= d * _tanY + radius * std::sqrt(1 + _tanY * _tanY);
}

CtrWorld::Vertex CtrWorld::vertex(Vec3f p, float u, float v, Vec3f n) {
    auto round = [](float f) { return int(f + (f < 0 ? -0.5f : 0.5f)); }; // `lround` is a slow function call.
    auto s = [&](float f) { return s16(std::clamp(round(f), -32768, 32767)); };
    auto b = [&](float f) { return s8(std::clamp(round(f * 127), -127, 127)); };
    return {s(p.x), s(p.y), s(p.z), 1, s(u), s(v), b(n.x), b(n.y), b(n.z), 0};
}

void CtrWorld::bindVertices(Vertex *vertices) {
    C3D_BufInfo *buffers = C3D_GetBufInfo();
    BufInfo_Init(buffers);
    BufInfo_Add(buffers, vertices, sizeof(Vertex), 3, 0x210);
}

void CtrWorld::setPlace(Vec3f p, float scale) { C3D_FVUnifSet(GPU_VERTEX_SHADER, _uPlace, p.x, p.y, p.z, scale); }
void CtrWorld::setTexture(float su, float sv, float du, float dv) { C3D_FVUnifSet(GPU_VERTEX_SHADER, _uTexture, su, sv, du, dv); }

bool CtrWorld::draft = false;

void CtrWorld::draw(int first, int count) {
    if (!draft) C3D_DrawArrays(GPU_TRIANGLES, first, count);
    triangles += count / 3;
    batches++;
}

CtrTexture *CtrWorld::texture(const std::shared_ptr<GraphicsImage> &image, bool repeat) {
    if (!image) return nullptr;
    const std::pair key(image.get(), repeat);
    if (const auto known = _textures.find(key); known != _textures.end()) return known->second.texture;
    // Only then an entry: making room for it throws away unused ones, and one without a picture looks like that.
    CtrTexture *texture = nullptr;
    try {
        lod::LodLevels levels;
        { CTR_PROFILE("Auspacken"); levels = image->loadLevels(); }
        if (levels.count) texture = CtrTexture::createForWorld(static_cast<const uint8_t *>(levels.pixels.data()), levels.size.w, levels.size.h, levels.count, levels.palette, repeat);
        if (!texture) texture = CtrTexture::createForWorld(image->rgba(), repeat);
    } catch (const std::bad_alloc &) {}
    image->dropPixels();
    if (!texture) MM_ERROR("No memory for world texture '{}', {} KB in use.", image->name(), CtrTexture::totalBytes / 1024);
    _textures[key] = {image, texture};
    return texture;
}

void CtrWorld::addTexture(const std::shared_ptr<GraphicsImage> &image, bool repeat, const lod::LodLevels &levels) {
    const std::pair key(image.get(), repeat);
    if (_textures.contains(key) || !levels.count) return;
    if (CtrTexture *texture = CtrTexture::createForWorld(static_cast<const uint8_t *>(levels.pixels.data()), levels.size.w, levels.size.h, levels.count, levels.palette, repeat))
        _textures[key] = {image, texture};
}

void CtrWorld::buildTerrain(const Terrain &terrain) {
    if (_terrainVertices) releaseTerrain(); // Its pictures might have been loaded in advance.
    _terrainCount = TILES * TILES * 6;
    size_t bytes = _terrainCount * sizeof(Vertex);
    _terrainVertices = static_cast<Vertex *>(CtrTexture::allocate(bytes));
    if (!_terrainVertices) {
        MM_ERROR("No memory for terrain.");
        return;
    }
    geometryBytes += bytes;

    int used = 0;
    for (int by = 0; by < BLOCKS; by++) for (int bx = 0; bx < BLOCKS; bx++) {
        Block &block = _blocks[by * BLOCKS + bx];
        int x1 = std::min((bx + 1) * BLOCK, TILES), y1 = std::min((by + 1) * BLOCK, TILES);
        // Sorted by texture, so that every texture of a block needs a single draw call.
        std::map<CtrTexture *, std::pair<std::shared_ptr<GraphicsImage>, std::vector<std::pair<int, int>>>> tiles;
        for (int y = by * BLOCK; y < y1; y++) for (int x = bx * BLOCK; x < x1; x++) {
            std::shared_ptr<GraphicsImage> image = terrain.texture(x, y);
            CtrTexture *t = texture(image, false);
            auto &entry = tiles[t]; // Null is water, and also whatever we've got no memory for.
            entry.first = image;
            entry.second.emplace_back(x, y);
        }
        Vec3f lo(1e9, 1e9, 1e9), hi(-1e9, -1e9, -1e9);
        for (auto &[t, entry] : tiles) {
            Batch batch = {t, entry.first, 0, t == nullptr, false, 0, 0, 1, 1, used, 0};
            for (auto [x, y] : entry.second) {
                Vec3f p[4] = {terrain.vertex(x, y), terrain.vertex(x + 1, y), terrain.vertex(x, y + 1), terrain.vertex(x + 1, y + 1)};
                for (const Vec3f &v : p) {
                    lo = Vec3f(std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z));
                    hi = Vec3f(std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z));
                }
                std::array<Vec3f, 2> n = terrain.normals(x, y);
                static constexpr int corner[6] = {0, 3, 1, 0, 2, 3};
                for (int i = 0; i < 6; i++) // At half size, as the map is 65536 units wide and wouldn't fit into 16 bits.
                    _terrainVertices[used++] = vertex(p[corner[i]] * 0.5f, corner[i] & 1, corner[i] >> 1, n[i / 3]);
            }
            batch.count = used - batch.first;
            block.batches.push_back(batch);
        }
        block.center = (lo + hi) * 0.5f;
        block.radius = (hi - lo).length() * 0.5f;
    }
    GSPGPU_FlushDataCache(_terrainVertices, bytes);
}

// Writes commands directly, as citro3d checks its whole state for every draw call.
static u32 *reserve(int words) {
    if (gpuCmdBufOffset + words + 16384 > gpuCmdBufSize) return nullptr; // The rest of the picture needs some as well.
    u32 *result = gpuCmdBuf + gpuCmdBufOffset;
    gpuCmdBufOffset += words;
    return result;
}

void CtrWorld::drawNext(CtrTexture *texture, int first, int count) {
    triangles += count / 3;
    batches++;
    if (draft) return;
    u32 *p = reserve(30);
    if (!p) return;
    const C3D_Tex &t = texture->tex;
    auto one = [&](u32 value, u32 reg, u32 mask = 15) { *p++ = value; *p++ = GPUCMD_HEADER(0, mask, reg); };
    *p++ = t.border; *p++ = GPUCMD_HEADER(1, 15, GPUREG_TEXUNIT0_BORDER_COLOR) | 4 << 20;
    *p++ = t.dim; *p++ = t.param; *p++ = t.lodParam; *p++ = osConvertVirtToPhys(t.data) >> 3;
    one(t.fmt, GPUREG_TEXUNIT0_TYPE);
    one(BIT(16), GPUREG_TEXUNIT_CONFIG, 4); // Clears the texture cache.
    one(1, GPUREG_RESTART_PRIMITIVE);
    one(0x80000000, GPUREG_INDEXBUFFER_CONFIG);
    one(count, GPUREG_NUMVERTICES);
    one(first, GPUREG_VERTEX_OFFSET);
    one(1, GPUREG_GEOSTAGE_CONFIG2, 1);
    one(0, GPUREG_START_DRAW_FUNC0, 1);
    one(1, GPUREG_DRAWARRAYS);
    one(1, GPUREG_START_DRAW_FUNC0, 1);
    one(0, GPUREG_GEOSTAGE_CONFIG2, 1);
    one(1, GPUREG_VTX_FUNC);
}

void CtrWorld::drawNext(CtrTexture *texture, int first, int count, float su, float sv, float du, float dv) {
    if (!draft) if (u32 *p = reserve(8)) {
        float v[4] = {dv, du, sv, su};
        *p++ = 0x80000000 | _uTexture; *p++ = GPUCMD_HEADER(0, 15, GPUREG_VSH_FLOATUNIFORM_CONFIG);
        memcpy(p, v, 4); p++; *p++ = GPUCMD_HEADER(0, 15, GPUREG_VSH_FLOATUNIFORM_DATA) | 3 << 20;
        memcpy(p, v + 1, 12); p[3] = 0;
    }
    drawNext(texture, first, count);
}

void CtrWorld::drawTerrain(CtrTexture *water) {
    _chain = false;
    if (!hasTerrain()) return;
    bindVertices(_terrainVertices);
    setPlace(Vec3f(), 2);
    setTexture(1, -1, 0, 1);

    // First all solid tiles, then the shore: its transparent parts show the water texture instead.
    for (bool shore : {false, true}) {
        C3D_TexEnv *env = C3D_GetTexEnv(0);
        C3D_TexEnvInit(env);
        if (shore) {
            if (!water) break;
            C3D_TexBind(1, &water->tex);
            C3D_TexEnvSrc(env, C3D_RGB, GPU_TEXTURE0, GPU_TEXTURE1, GPU_TEXTURE0);
            C3D_TexEnvOpRgb(env, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA);
            C3D_TexEnvFunc(env, C3D_RGB, GPU_INTERPOLATE);
            C3D_TexEnvSrc(env, C3D_Alpha, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_Alpha, GPU_REPLACE);
            env = C3D_GetTexEnv(1);
            C3D_TexEnvInit(env);
            C3D_TexEnvSrc(env, C3D_RGB, GPU_PREVIOUS, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_RGB, GPU_MODULATE);
        } else {
            C3D_TexEnvSrc(env, C3D_RGB, GPU_TEXTURE0, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_RGB, GPU_MODULATE);
            C3D_TexEnvSrc(env, C3D_Alpha, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_Alpha, GPU_REPLACE);
        }
        for (Block &block : _blocks) {
            if (block.batches.empty() || !isVisible(block.center, block.radius)) continue;
            pickLights(block.center, block.radius);
            bool started = false;
            for (Batch &batch : block.batches) {
                CtrTexture *t = batch.water ? water : batch.texture;
                if (!t || (!batch.water && t->tex.fmt != GPU_RGB565) != shore) continue;
                if (started) { drawNext(t, batch.first, batch.count); continue; }
                started = true;
                C3D_TexBind(0, &t->tex);
                draw(batch.first, batch.count);
            }
        }
    }
    C3D_TexEnvInit(C3D_GetTexEnv(1));
}

void CtrWorld::freeModel(Model &model) {
    if (model.vertices) {
        _oldVertices.emplace_back(2, model.vertices);
        geometryBytes -= model.count * sizeof(Vertex);
    }
    model = {};
}

void CtrWorld::drawModel(int id, Vec3f center, float radius, uint32_t signature, const std::function<const CtrFaces &()> &source,
                         const std::function<std::shared_ptr<GraphicsImage>(int)> &animationFrame, CtrTexture *water, float seconds, float maxEdge) {
    bool visible = isVisible(center, radius);
    if (!visible && !alsoHidden && !buildsAhead()) return;
    Model &model = _models[id];
    if (signature && model.signature != signature) {
        // Building takes a while, so distant things may show up a few frames late. Not on the first picture of a map though.
        float depth = -(_view * glm::vec4(center.x, center.y, center.z, 1)).z - radius;
        if (!model.vertices && !_firstPicture && _buildTicks > 10 * CPU_TICKS_PER_MSEC && depth > 1024) return;
        struct Timer { uint64_t &sum, start = svcGetSystemTick(); ~Timer() { sum += svcGetSystemTick() - start; } } timer{_buildTicks};
        freeModel(model);
        model.signature = signature;
        const CtrFaces &all = source();
        const std::vector<CtrFace> &faces = all.faces;
        auto key = [](const CtrFace &f) { return std::make_tuple(f.water, f.animation, f.animation || f.water ? nullptr : f.texture.get(), f.flowU, f.flowV, f.lava); };
        static std::vector<uint16_t> order; // Rather than the faces themselves.
        order.resize(faces.size());
        std::iota(order.begin(), order.end(), uint16_t(0));
        std::ranges::stable_sort(order, {}, [&](uint16_t i) { return key(faces[i]); });
        // Cuts at the middle of the longest edge. Neighbors make the same cuts along a common edge, so there are no gaps.
        struct Corner { Vec3f pos; Vec2f texel; };
        struct Cutter {
            std::vector<Corner> &out; float maxEdge;
            void split(const Corner &p, const Corner &q, const Corner &r) {
                if (maxEdge > 0) {
                    const float lengths[3] = {(q.pos - p.pos).lengthSqr(), (r.pos - q.pos).lengthSqr(), (p.pos - r.pos).lengthSqr()};
                    const int longest = lengths[0] >= lengths[1] && lengths[0] >= lengths[2] ? 0 : lengths[1] >= lengths[2] ? 1 : 2;
                    if (lengths[longest] > maxEdge * maxEdge) {
                        const Corner a = longest == 0 ? p : longest == 1 ? q : r, b = longest == 0 ? q : longest == 1 ? r : p, c = longest == 0 ? r : longest == 1 ? p : q;
                        const Corner m = {(a.pos + b.pos) * 0.5f, (a.texel + b.texel) * 0.5f};
                        split(a, m, c);
                        split(m, b, c);
                        return;
                    }
                }
                out.push_back(p); out.push_back(q); out.push_back(r);
            }
        };
        static std::vector<Corner> corners;
        static std::vector<uint32_t> ends;
        corners.clear(); ends.clear();
        Cutter cutter{corners, maxEdge};
        for (uint16_t i : order) {
            const CtrFace &face = faces[i];
            const auto corner = [&](int z) { return Corner{all.vertices[face.first + z], all.texels[face.first + z]}; };
            for (int z = 1; z + 1 < face.count; z++) cutter.split(corner(0), corner(z), corner(z + 1));
            ends.push_back(corners.size());
        }
        model.count = corners.size();
        if (!model.count) return;
        model.vertices = static_cast<Vertex *>(CtrTexture::allocate(model.count * sizeof(Vertex)));
        if (!model.vertices) {
            MM_ERROR("No memory for model {}.", id);
            model.count = 0;
            return;
        }
        geometryBytes += model.count * sizeof(Vertex);
        int used = 0;
        for (size_t i = 0; i < order.size(); i++) {
            const CtrFace &face = faces[order[i]];
            if (face.count < 3) continue;
            float w = face.texture ? face.texture->width() : 128, h = face.texture ? face.texture->height() : 128;
            if (model.batches.empty() || i == 0 || key(faces[order[i - 1]]) != key(face))
                model.batches.push_back({face.animation || face.water ? nullptr : texture(face.texture, true), face.texture, face.animation, face.water, face.lava, face.flowU, face.flowV, w, h, used, 0});
            // Coordinates repeat, so move them close to zero to keep them within 16 bits.
            float baseU = std::floor(all.texels[face.first].x / w) * w, baseV = std::floor(all.texels[face.first].y / h) * h;
            for (const Corner &c : std::span(corners).subspan(used, ends[i] - used))
                model.vertices[used++] = vertex(c.pos - center, c.texel.x - baseU, c.texel.y - baseV, face.normal);
            model.batches.back().count = used - model.batches.back().first;
        }
        GSPGPU_FlushDataCache(model.vertices, model.count * sizeof(Vertex));
    }
    if (!model.vertices || !visible) return;

    bool started = false;
    if (bool same = pickLights(center, radius); same && _chain && !draft) if (u32 *p = reserve(10)) {
        // Everything's still set up from the model before, except for where it is and where its vertices are.
        float v[4] = {1, center.z, center.y, center.x};
        *p++ = 0x80000000 | _uPlace; *p++ = GPUCMD_HEADER(0, 15, GPUREG_VSH_FLOATUNIFORM_CONFIG);
        memcpy(p, v, 4); p++; *p++ = GPUCMD_HEADER(0, 15, GPUREG_VSH_FLOATUNIFORM_DATA) | 3 << 20;
        memcpy(p, v + 1, 12); p[3] = 0; p += 4;
        *p++ = osConvertVirtToPhys(model.vertices)  - 0x18000000; *p++ = GPUCMD_HEADER(0, 15, GPUREG_ATTRIBBUFFER0_OFFSET);
        started = true;
    }
    if (!started) {
    bindVertices(model.vertices);
    setPlace(center, 1);
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    C3D_AlphaTest(true, GPU_GREATER, 127);
    }
    float flow = seconds * 1000 / 16; // Pixels.
    for (const Batch &batch : model.batches) {
        CtrTexture *t = batch.water ? water : batch.animation ? texture(animationFrame(batch.animation), true) : batch.texture;
        if (!t) continue;
        float du = batch.flowU ? batch.flowU * std::fmod(flow, batch.width) / batch.width : 0, dv = batch.flowV ? batch.flowV * std::fmod(flow, batch.height) / batch.height : 0;
        if (batch.lava) { du = 0; dv = std::sin(seconds * 2 * float(M_PI) / 8); }
        if (started) { drawNext(t, batch.first, batch.count, 1 / batch.width, -1 / batch.height, du, 1 - dv); continue; }
        started = true;
        setTexture(1 / batch.width, -1 / batch.height, du, 1 - dv);
        C3D_TexBind(0, &t->tex);
        draw(batch.first, batch.count);
        _chain = true;
    }
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
}

void CtrWorld::releaseTerrain() {
    if (_terrainVertices) {
        _oldVertices.emplace_back(2, _terrainVertices);
        geometryBytes -= _terrainCount * sizeof(Vertex);
    }
    _terrainVertices = nullptr;
    for (Block &block : _blocks) block = {};
    std::erase_if(_textures, [&](auto &item) { // Terrain is what doesn't repeat.
        if (item.first.second) return false;
        if (item.second.texture) _oldTextures.emplace_back(2, item.second.texture);
        return true;
    });
}

void CtrWorld::releaseModels() {
    for (auto &[_, model] : _models) freeModel(model);
    _models.clear();
    std::erase_if(_textures, [&](auto &item) {
        if (!item.first.second) return false;
        if (item.second.texture) _oldTextures.emplace_back(2, item.second.texture);
        return true;
    });
}

void CtrWorld::collectGarbage() {
    std::erase_if(_oldVertices, [](auto &item) { if (--item.first > 0) return false; linearFree(item.second); return true; });
    std::erase_if(_oldTextures, [](auto &item) { if (--item.first > 0) return false; CtrTexture::destroy(item.second); return true; });
}
