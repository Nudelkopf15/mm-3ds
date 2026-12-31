#include "CtrSide.h"
#include "CtrRenderer.h"
#include "CtrAudio.h"
#include "CtrSectors.h"
#include "CtrProfile.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <numeric>
#include <cstring>
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Library/Platform/Interface/PlatformOpenGLContext.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Resources/ResourceManager.h"
#include "Utility/GameVariant.h"
#include "GUI/GUIWindow.h"
#include "Library/Logger/Logger.h"
#include "Application/GameConfig.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/BspRenderer.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/DecalBuilder.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Weather.h"
#include "Media/MediaPlayer.h"
#include "Utility/String/Ascii.h"
#include "Engine/Party.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Tables/TextureFrameTable.h"
#include "Engine/Data/TileData.h"
#include "Engine/Timer.h"
extern "C" const uint8_t default_font_bin[];
#include "GUI/UI/UIStatusBar.h"
#include "Engine/Tables/IconFrameTable.h"
#include <fmt/format.h>
#include "CtrPanel.h"
#include "CtrGames.h"
#include "CtrMarble.h"
#include "CtrGuide.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Vis.h"
#include "Io/Mouse.h"
#include "Engine/EngineIocContainer.h"
#include "CtrPlatform.h"
#include "Io/KeyboardActionMapping.h"
#include "Arcomage/Arcomage.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/GUIProgressBar.h"
#include "sprite_shbin.h"
#include "twod_shbin.h"

static constexpr int MAX_VERTICES = 6 * 3500; // Per frame, in two buffers. About 1 MB altogether.
static constexpr int CANVAS_W = 1024, CANVAS_H = 512;
static constexpr u32 TRANSFER = GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |
    GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);

void (*CtrRenderer::onFrame)() = nullptr;
char CtrRenderer::overlay[256] = "";
int CtrRenderer::probe = 0, CtrRenderer::probeStart = 0;
bool CtrRenderer::overlayVisible = false;

CtrRenderer::~CtrRenderer() {
    if (!_canvas) return;
    releaseSolidFillTexture();
    if (_inFrame) C3D_FrameEnd(0);
    C3D_FrameSync();
    C3D_Fini(); // Waits for the GPU and frees the targets.
    CtrTexture::makeRoom = nullptr;
    CtrTexture::makeAllRoom = nullptr;
    for (auto &[_, texture] : _palettized) CtrTexture::destroy(texture);
    _shortcutsValid = false; _palettized.clear();
    for (auto &trash : _trash) for (CtrTexture *texture : trash) CtrTexture::destroy(texture);
    CtrTexture::destroy(_white);
    world.destroy();
    shaderProgramFree(&_figureProgram);
    DVLB_Free(_figureShader);
    C3D_TexDelete(&_canvasTexture);
    shaderProgramFree(&_program);
    DVLB_Free(_shader);
    for (Vertex *vertices : _vertices) linearFree(vertices);
}

void CtrRenderer::Initialize() {
    NullRenderer::Initialize();
    initGpu(outputRender);
    if (isMm6()) ctrPlaceMm6(); else ctrPlaceHall();
}

void CtrRenderer::initGpu(Sizei renderSize) {
    CtrTexture::makeRoom = [] { CtrRenderer *renderer = dynamic_cast<CtrRenderer *>(render); return renderer && renderer->makeRoom(); };
    CtrTexture::makeAllRoom = [] { if (CtrRenderer *renderer = dynamic_cast<CtrRenderer *>(render)) renderer->makeAllRoom(); };
    assert(renderSize.w <= CANVAS_W && renderSize.h <= CANVAS_H);
    outputRender = outputPresent = renderSize;

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);
    extern void ctrWatchGpu();
    ctrWatchGpu();
    _shader = DVLB_ParseFile((u32 *)twod_shbin, twod_shbin_size);
    shaderProgramInit(&_program);
    shaderProgramSetVsh(&_program, &_shader->DVLE[0]);
    _uMvp = shaderInstanceGetUniformLocation(_program.vertexShader, "mvp");

    _figureShader = DVLB_ParseFile((u32 *)sprite_shbin, sprite_shbin_size);
    shaderProgramInit(&_figureProgram);
    shaderProgramSetVsh(&_figureProgram, &_figureShader->DVLE[0]);
    _uFigureMvp = shaderInstanceGetUniformLocation(_figureProgram.vertexShader, "mvp");
    _uFigureDepth = shaderInstanceGetUniformLocation(_figureProgram.vertexShader, "depth");
    world.init();

    C3D_TexInitVRAM(&_canvasTexture, CANVAS_W, CANVAS_H, GPU_RGB565);
    C3D_TexSetFilter(&_canvasTexture, GPU_LINEAR, GPU_LINEAR);
    _canvas = C3D_RenderTargetCreateFromTex(&_canvasTexture, GPU_TEXFACE_2D, 0, GPU_RB_DEPTH16); // Depth is linear, so that's a quarter of a unit in the largest map.
    _top = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, -1);
    _bottom = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, -1);
    C3D_RenderTargetSetOutput(_top, GFX_TOP, GFX_LEFT, TRANSFER);
    C3D_RenderTargetSetOutput(_bottom, GFX_BOTTOM, GFX_LEFT, TRANSFER);
    Mtx_Ortho(&_canvasMtx, 0, CANVAS_W, CANVAS_H, 0, -1, 1, true);

    for (Vertex *&vertices : _vertices)
        vertices = static_cast<Vertex *>(linearAlloc(MAX_VERTICES * sizeof(Vertex)));

    RgbaImage white = RgbaImage::solid(Color(255, 255, 255), 8, 8);
    _white = CtrTexture::create(white);
    _clip = Recti(Pointi(0, 0), outputRender);
}

void CtrRenderer::beginFrame() {
    if (_inFrame) return;
    _shrunk = _shrunk && CtrPanel::layout() == LAYOUT_GAME; // Windows without the world behind them have their full size.
    _inFrame = true;
    CtrPanel::frame = _frame++;
    ctrSideTexts.clear(); // What no page has asked for.
    {
        CTR_PROFILE("Warten");
        C3D_FrameBegin(0);
    }

    _bufferIndex ^= 1;
    _used = _batchStart = 0;
    drawnQuads = _quads; droppedQuads = _dropped; batches = _batches;
    _quads = _dropped = _batches = 0;
    for (CtrTexture *texture : _trash[_bufferIndex]) CtrTexture::destroy(texture);
    _trash[_bufferIndex].clear();

    world.collectGarbage();
    // Always keep some memory free. Once it's all gone, there are only small gaps left, and nearly everything has to go to make a large one.
    if (_frame % 8 == 0 && linearSpaceFree() < 4 * 1024 * 1024) tidyUp(240, 768 * 1024);

    const CtrPanelLayout layout = engine ? CtrPanel::layout() : LAYOUT_NONE;
    _unseen = topArea.isEmpty() && !_wholeView && (layout == LAYOUT_SAVES || layout == LAYOUT_STATS || layout == LAYOUT_SKILLS || layout == LAYOUT_TITLE || layout == LAYOUT_PARTY || layout == LAYOUT_OPTIONS);
    C3D_FrameDrawOn(_canvas);
    bind2D();
}

// The registers have no sign, so whatever is outside has to be cut off here.
static bool scissor(int left, int top, int right, int bottom, int width, int height) {
    left = std::max(left, 0); top = std::max(top, 0); right = std::min(right, width); bottom = std::min(bottom, height);
    if (left >= right || top >= bottom) return false;
    C3D_SetScissor(GPU_SCISSOR_NORMAL, left, top, right, bottom);
    return true;
}

void CtrRenderer::bind2D() {
    C3D_SetViewport(0, 0, CANVAS_W, CANVAS_H);
    C3D_BindProgram(&_program);
    C3D_AttrInfo *attributes = C3D_GetAttrInfo();
    AttrInfo_Init(attributes);
    AttrInfo_AddLoader(attributes, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attributes, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(attributes, 2, GPU_UNSIGNED_BYTE, 4);
    C3D_BufInfo *buffers = C3D_GetBufInfo();
    BufInfo_Init(buffers);
    BufInfo_Add(buffers, _vertices[_bufferIndex], sizeof(Vertex), 3, 0x210);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, _uMvp, &_canvasMtx);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
}

// For tests in an emulator, which is slow at drawing: does everything but that.
static void drawArrays(GPU_Primitive_t type, int first, int count) { if (!CtrWorld::draft) C3D_DrawArrays(type, first, count); }

// While playing, the world is drawn in the size of the top screen: less to draw, and nothing gets blurred. Everything still
// counts in the coordinates of the game's view, and is moved right before it's drawn.
static constexpr Recti VIEW = {8, 8, 461, 345} /* pViewport */, SHRUNK = {8, 12, 400, 299};
static float shrinkX(float x) { return SHRUNK.x + (x - VIEW.x) * SHRUNK.w / VIEW.w; }
static float shrinkY(float y) { return SHRUNK.y + (y - VIEW.y) * SHRUNK.h / VIEW.h; }
static Recti shrink(const Recti &r) {
    const int x0 = std::floor(shrinkX(r.x)), y0 = std::floor(shrinkY(r.y)), x1 = std::ceil(shrinkX(r.x + r.w)), y1 = std::ceil(shrinkY(r.y + r.h));
    return {x0, y0, x1 - x0, y1 - y0};
}
static bool inView(const Recti &r) { return r.x >= VIEW.x && r.y >= VIEW.y && r.x + r.w <= VIEW.x + VIEW.w && r.y + r.h <= VIEW.y + VIEW.h; }

void CtrRenderer::flush() {
    if (_unseen && !_onScreen) { _used = _batchStart; return; } // Nobody will see the game's own window.
    if (_in3D) return; // Vertices are kept, state belongs to the world.
    int count = _used - _batchStart;
    if (!count) return;
    _batches++;

    for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    if (!_batch.text) {
        C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    } else {
        // Every channel of a font texture is the weight of one color, and the result is the sum of the four.
        static constexpr GPU_TEVOP_RGB rgb[4] = {GPU_TEVOP_RGB_SRC_R, GPU_TEVOP_RGB_SRC_G, GPU_TEVOP_RGB_SRC_B, GPU_TEVOP_RGB_SRC_ALPHA};
        static constexpr GPU_TEVOP_A alpha[4] = {GPU_TEVOP_A_SRC_R, GPU_TEVOP_A_SRC_G, GPU_TEVOP_A_SRC_B, GPU_TEVOP_A_SRC_ALPHA};
        const Color colors[4] = {Color(), _batch.text1, _batch.text2, _batch.text3};
        for (int i = 0; i < 4; i++) {
            env = C3D_GetTexEnv(i);
            C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, i ? GPU_CONSTANT : GPU_PRIMARY_COLOR, GPU_PREVIOUS);
            C3D_TexEnvOpRgb(env, rgb[i]);
            C3D_TexEnvOpAlpha(env, alpha[i]);
            C3D_TexEnvFunc(env, C3D_Both, i ? GPU_MULTIPLY_ADD : GPU_MODULATE);
            C3D_TexEnvColor(env, colors[i].r | colors[i].g << 8 | colors[i].b << 16 | u32(colors[i].a) << 24);
        }
    }
    // Scissoring works in texture memory, where rows go bottom to top.
    if (_clip.isEmpty()) { _batchStart = _used; return; }
    if (_onScreen && _clip.w >= 320) C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    else if (_onScreen) { if (!scissor(240 - _clip.y - _clip.h, _clip.x, 240 - _clip.y, _clip.x + _clip.w, 240, 400)) { _batchStart = _used; return; } } // The screens are turned by 90 degrees.
    else {
        const Recti c = _shrunk && !unscaled && inView(_clip) ? shrink(_clip) : _clip;
        if (!scissor(c.x, CANVAS_H - c.y - c.h, c.x + c.w, CANVAS_H - c.y, CANVAS_W, CANVAS_H)) { _batchStart = _used; return; }
    }
    C3D_TexBind(0, &_batch.texture->tex);
    drawArrays(GPU_TRIANGLES, _batchStart, count);
    _batchStart = _used;
}

void CtrRenderer::use(const Batch &batch) {
    beginFrame();
    if (batch == _batch) return;
    flush();
    _batch = batch;
}

CtrRenderer::Vertex *CtrRenderer::allocate(int count) {
    if (_used + count > MAX_VERTICES) { _dropped++; return nullptr; }
    Vertex *result = _vertices[_bufferIndex] + _used;
    _used += count;
    _quads++;
    return result;
}

bool CtrRenderer::unscaled = false;

void CtrRenderer::quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Color color) {
    if (!_onScreen && (x0 < _clip.x || y0 < _clip.y || x1 > _clip.x + _clip.w || y1 > _clip.y + _clip.h) && x0 < x1 && y0 < y1) {
        // Cut it here. The GPU loses triangles that are mostly outside, like half of the map.
        const float left = std::max<float>(x0, _clip.x), right = std::min<float>(x1, _clip.x + _clip.w), top = std::max<float>(y0, _clip.y), bottom = std::min<float>(y1, _clip.y + _clip.h);
        if (left >= right || top >= bottom) return;
        const float du = (u1 - u0) / (x1 - x0), dv = (v1 - v0) / (y1 - y0);
        u1 = u0 + (right - x0) * du; u0 += (left - x0) * du; v1 = v0 + (bottom - y0) * dv; v0 += (top - y0) * dv;
        x0 = left; x1 = right; y0 = top; y1 = bottom;
    }
    Vertex *v = allocate(6);
    if (!v) return;
    if (_shrunk && !_onScreen && !unscaled && x0 >= VIEW.x && x1 <= VIEW.x + VIEW.w && y0 >= VIEW.y && y1 <= VIEW.y + VIEW.h) { x0 = shrinkX(x0); x1 = shrinkX(x1); y0 = shrinkY(y0); y1 = shrinkY(y1); }
    v[0] = {x0, y0, 0, u0, v0, color};
    v[1] = {x1, y0, 0, u1, v0, color};
    v[2] = {x1, y1, 0, u1, v1, color};
    v[3] = v[0];
    v[4] = v[2];
    v[5] = {x0, y1, 0, u0, v1, color};
}

void CtrRenderer::ClearTarget(Color) {
    _pictureKept = false;
    beginFrame();
    flush();
    C3D_RenderTargetClear(_canvas, C3D_CLEAR_COLOR, 0, 0);
}

void CtrRenderer::BeginScene2D() { beginFrame(); end3D(); }
void CtrRenderer::DrawTwodVerts() { if (_inFrame) flush(); }

void CtrRenderer::SetUIClipRect(const Recti &rect) {
    Recti clip = rect & Recti(0, 0, CANVAS_W, CANVAS_H);
    if (clip == _clip) return;
    if (_inFrame) flush();
    _clip = clip;
}

void CtrRenderer::ResetUIClipRect() { SetUIClipRect(Recti(Pointi(0, 0), outputRender)); }

void CtrRenderer::RasterLine2D(Pointi a, Pointi b, Color acolor, Color bcolor) {
    // The GPU has no lines, so draw a one pixel wide quad through the pixel centers.
    use({_white});
    if (std::max(a.x, b.x) < _clip.x || std::max(a.y, b.y) < _clip.y || std::min(a.x, b.x) >= _clip.x + _clip.w || std::min(a.y, b.y) >= _clip.y + _clip.h) return;
    float ax = a.x + 0.5f, ay = a.y + 0.5f, bx = b.x + 0.5f, by = b.y + 0.5f;
    if (_shrunk && !_onScreen && !unscaled && inView(Recti(a, Sizei(1, 1))) && inView(Recti(b, Sizei(1, 1)))) { ax = shrinkX(ax); bx = shrinkX(bx); ay = shrinkY(ay); by = shrinkY(by); }
    float dx = bx - ax, dy = by - ay, length = std::sqrt(dx * dx + dy * dy);
    if (length == 0) { dx = 1; dy = 0; } else { dx /= length; dy /= length; }
    ax -= dx * 0.5f; ay -= dy * 0.5f; bx += dx * 0.5f; by += dy * 0.5f; // Include both end pixels.
    float nx = -dy * 0.5f, ny = dx * 0.5f;
    Vertex *v = allocate(6);
    if (!v) return;
    v[0] = {ax + nx, ay + ny, 0, 0.5f, 0.5f, acolor};
    v[1] = {bx + nx, by + ny, 0, 0.5f, 0.5f, bcolor};
    v[2] = {bx - nx, by - ny, 0, 0.5f, 0.5f, bcolor};
    v[3] = v[0];
    v[4] = v[2];
    v[5] = {ax - nx, ay - ny, 0, 0.5f, 0.5f, acolor};
}

TextureRenderId ctrCreateInParts(ImageLoader &loader) {
    CtrTexture *top = nullptr, *last = nullptr;
    bool complete = true;
    if (!loader.loadInParts([&](RgbaImageView lines) {
        CtrTexture *texture = complete ? CtrTexture::create(lines) : nullptr;
        if (!texture) { complete = false; return; }
        if (last) last->below = texture; else top = texture;
        last = texture;
    })) return TextureRenderId();
    if (complete && top) return TextureRenderId(reinterpret_cast<intptr_t>(top));
    if (top) CtrTexture::destroy(top);
    return TextureRenderId(0);
}

TextureRenderId CtrRenderer::CreateTexture(RgbaImageView image) {
    CtrTexture *texture = CtrTexture::create(image);
    if (!texture) {
        MM_ERROR("Can't create a {}x{} texture, {} KB used by {} textures.", image.width(), image.height(), CtrTexture::totalBytes / 1024, CtrTexture::totalCount);
        return TextureRenderId(0); // Drawn as nothing.
    }
    return TextureRenderId(reinterpret_cast<intptr_t>(texture));
}

void CtrRenderer::discard(CtrTexture *texture) {
    if (!texture) return;
    if (_inFrame && _batch.texture == texture) flush();
    if (texture->below && _batch.texture == texture->below) { if (_inFrame) flush(); _batch = {}; }
    if (_batch.texture == texture) _batch = {};
    if (_font == texture) _font = nullptr;
    _reloadable.erase(texture);
    if (texture->lastUse && texture->lastUse + 2 < _frame) CtrTexture::destroy(texture); // The GPU is long done with it.
    else _trash[_bufferIndex].push_back(texture);
}

void CtrRenderer::DeleteTexture(TextureRenderId id) {
    if (id && id.value()) discard(reinterpret_cast<CtrTexture *>(id.value()));
}

CtrTexture *CtrRenderer::textureOf(GraphicsImage *image) {
    TextureRenderId id = image->renderId();
    CtrTexture *texture = id ? reinterpret_cast<CtrTexture *>(id.value()) : nullptr;
    if (!texture) return nullptr;
    texture->lastUse = _frame;
    if (!texture->owner && image->isReloadable()) {
        texture->owner = image;
        _reloadable.insert(texture);
    }
    return texture;
}

void CtrRenderer::forget(GraphicsImage *image) {
    if (_aheadImages.contains(image)) { _ahead.clear(); _aheadImages.clear(); _aheadNext = _aheadNeeded = 0; }
    std::erase_if(_late, [&](const auto &key) { return key.first == image; });
    for (auto pos = _wanted.lower_bound({image, 0}); pos != _wanted.end() && pos->first.first == image;) {
        ctrSprites::cancel(pos->second.id);
        _orders.erase(pos->second.id);
        pos = _wanted.erase(pos);
    }
    for (auto pos = _palettized.lower_bound({image, 0}); pos != _palettized.end() && pos->first.first == image;) {
        discard(pos->second);
        _shortcutsValid = false; pos = _palettized.erase(pos);
    }
}

bool CtrRenderer::makeRoom() { return tidyUp(0, 512 * 1024); } // Some more than needed, so that this doesn't happen all the time.

extern "C" void C3Di_RenderQueueWaitDone(void);

// After many maps, what was drawn in the last two pictures was enough to leave no gap for a large map. Once the GPU is done, that can go, too.
void CtrRenderer::makeAllRoom() {
    C3Di_RenderQueueWaitDone();
    auto needed = [&](CtrTexture *texture) { return _inFrame && texture->lastUse >= _frame; };
    std::vector<CtrTexture *> images;
    for (CtrTexture *texture : _reloadable) if (!needed(texture)) images.push_back(texture);
    for (CtrTexture *texture : images) texture->owner->releaseRenderId(); // Ends up in `discard`.
    for (auto pos = _palettized.begin(); pos != _palettized.end();) {
        if (!pos->second || needed(pos->second)) { ++pos; continue; }
        discard(pos->second);
        _shortcutsValid = false; pos = _palettized.erase(pos);
    }
    for (auto &trash : _trash) std::erase_if(trash, [&](CtrTexture *texture) { if (needed(texture)) return false; CtrTexture::destroy(texture); return true; });
    if (!_inFrame) for (int i = 0; i < 3; i++) world.collectGarbage(); // Of the last map.
}

bool CtrRenderer::tidyUp(int age, size_t bytes) {
    // Whatever wasn't drawn for the longest time has to go. Things that the GPU might be using right now stay.
    std::vector<CtrTexture *> old;
    for (CtrTexture *texture : _reloadable) if (texture->lastUse + 2 + age < _frame) old.push_back(texture);
    std::map<CtrTexture *, std::pair<GraphicsImage *, int>> keys;
    for (auto &[key, texture] : _palettized) if (texture && texture->lastUse + 2 + age < _frame) { old.push_back(texture); keys[texture] = key; }
    if (old.empty()) return false;
    std::ranges::sort(old, {}, &CtrTexture::lastUse);
    size_t freed = 0;
    for (CtrTexture *texture : old) {
        if (freed >= bytes) break;
        freed += texture->bytes;
        evicted++;
        if (auto key = keys.find(texture); key != keys.end()) {
            _shortcutsValid = false; _palettized.erase(key->second);
            discard(texture);
        } else {
            texture->owner->releaseRenderId(); // Ends up in `discard`.
        }
    }
    return true;
}

void ctrForgetImage(GraphicsImage *image) {
    if (CtrRenderer *renderer = dynamic_cast<CtrRenderer *>(render)) renderer->forget(image);
}

void CtrRenderer::DrawQuad2D(Ptr<GraphicsImage> texture, const Recti &srcRect, const Recti &dstRect, Color color) {
    assert(texture);
    if (!texture) return; // Rather a missing picture than the end of the game.
    if (engine && engine->callObserver)
        engine->callObserver->notify(CALL_DRAW_2D_TEXTURE, texture->name());
    if ((dstRect & _clip).isEmpty() || (_unseen && !_onScreen)) return; // The latter: not even worth loading.
    CtrTexture *t = textureOf(&*texture);
    if (!t) return;
    if (t->below && srcRect.y + srcRect.h > 1024) {
        int above = std::clamp(1024 - srcRect.y, 0, srcRect.h), dy = srcRect.h ? above * dstRect.h / srcRect.h : 0;
        auto part = [&](CtrTexture *p, int y, int h, int to, int toH) {
            use({p});
            quad(dstRect.x, to, dstRect.x + dstRect.w, to + toH, p->u(srcRect.x), p->v(y), p->u(srcRect.x + srcRect.w), p->v(y + h), color);
        };
        if (above) part(t, srcRect.y, above, dstRect.y, dy);
        part(t->below, srcRect.y + above - 1024, srcRect.h - above, dstRect.y + dy, dstRect.h - dy);
        return;
    }
    use({t});
    quad(dstRect.x, dstRect.y, dstRect.x + dstRect.w, dstRect.y + dstRect.h, t->u(srcRect.x), t->v(srcRect.y), t->u(srcRect.x + srcRect.w), t->v(srcRect.y + srcRect.h), color);
}

void CtrRenderer::DrawImage(Ptr<GraphicsImage> image, const Recti &rect, int paletteid, Color color) {
    if (!image || (rect & _clip).isEmpty()) return;
    CtrTexture *t = colored(&*image, paletteid);
    if (!t) return;
    use({t});
    quad(rect.x, rect.y, rect.x + rect.w, rect.y + rect.h, 0, 1, t->u(t->size.w), t->v(t->size.h), color);
}

void CtrRenderer::drawTexture(CtrTexture *texture, const Recti &rect, Color color) {
    if (!texture) return;
    use({texture});
    quad(rect.x, rect.y, rect.x + rect.w, rect.y + rect.h, texture->u(0), texture->v(0), texture->u(texture->size.w), texture->v(texture->size.h), color);
}

void CtrRenderer::ScreenFade(Color color, float t) {
    color.a = static_cast<uint8_t>(std::clamp(t, 0.0f, 1.0f) * 255.0f);
    use({_white});
    quad(pViewport.x, pViewport.y, pViewport.x + pViewport.w - 1, pViewport.y + pViewport.h - 1, 0.5f, 0.5f, 0.5f, 0.5f, color);
}

void CtrRenderer::BlendTextures(int x, int y, Ptr<GraphicsImage> item, Ptr<GraphicsImage> mask, int time, int, int) {
    // Enchantment glow. Upstream recalculates the picture on every frame, here a pulsing overlay has to do.
    if (!item || !mask) return;
    DrawQuad2D(item, {x, y}, colorTable.White);
    const RgbaImage &pixels = mask->rgba();
    Color c = pixels.pixels()[pixels.pixels().size() / 2];
    int phase = time % 256;
    c.a = static_cast<uint8_t>(phase < 128 ? phase : 255 - phase);
    DrawQuad2D(item, {x, y}, c);
}

void CtrRenderer::BeginTextNew(Ptr<GraphicsImage> texture) { _font = textureOf(&*texture); }

void CtrRenderer::DrawTextNew(const Recti &srcRect, const Recti &dstRect, const TextColors &colors) {
    if (!_font || (dstRect & _clip).isEmpty()) return;
    use({_font, true, _plainText ? Color(0, 0, 0, 0) : colors[1], colors[2], colors[3]});
    quad(dstRect.x, dstRect.y, dstRect.x + dstRect.w, dstRect.y + dstRect.h, _font->u(srcRect.x), _font->v(srcRect.y),
         _font->u(srcRect.x + srcRect.w), _font->v(srcRect.y + srcRect.h), colors[0]);
}

void CtrRenderer::copyToScreen(C3D_RenderTarget *target, Recti area, Rectf dst, float screenWidth) {
    if (CtrWorld::draft) return;
    C3D_RenderTargetClear(target, C3D_CLEAR_COLOR, 0x000000FF, 0);
    C3D_FrameDrawOn(target);
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    C3D_Mtx mtx;
    Mtx_OrthoTilt(&mtx, 0, screenWidth, 240, 0, -1, 1, true);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, _uMvp, &mtx);
    int first = _used;
    quad(dst.x, dst.y, dst.x + dst.w, dst.y + dst.h, float(area.x) / CANVAS_W, 1 - float(area.y) / CANVAS_H,
         float(area.x + area.w) / CANVAS_W, 1 - float(area.y + area.h) / CANVAS_H, Color(255, 255, 255));
    for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
    C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Both, GPU_TEXTURE0);
    C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_Both, GPU_REPLACE);
    // The game's gamma level is a brightness here, in the same steps. The usual one leaves everything as it is.
    if (const int level = engine && config ? config->graphics.Gamma.value() : 4; level != 4 && target == _top && area.w > 1) {
        const float brightness = 0.6f + 0.1f * level;
        const int part = std::clamp(int((brightness > 1 ? brightness - 1 : brightness) * 255), 0, 255);
        C3D_TexEnvColor(C3D_GetTexEnv(0), 0xFF000000 | part << 16 | part << 8 | part);
        C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_RGB, GPU_TEXTURE0, GPU_CONSTANT, GPU_TEXTURE0);
        C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_RGB, brightness > 1 ? GPU_MULTIPLY_ADD : GPU_MODULATE);
    }
    C3D_TexBind(0, &_canvasTexture);
    drawArrays(GPU_TRIANGLES, first, _used - first);
    C3D_TexEnvInit(C3D_GetTexEnv(0));
    C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Both, GPU_TEXTURE0);
    C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_Both, GPU_REPLACE);
    _batchStart = _used;
}

// The canvas is wider than the game's picture. The buttons are drawn next to it with the usual functions, in the size of the bottom screen.
static constexpr int PANEL_X = 672;

static constexpr int BORDER_X = 672; // Below them, stone for the left and right edge of the top screen.

// What there is to know while the game is played on the bottom screen. Drawn right on the top screen, as the canvas has no space for it.
void CtrRenderer::drawInfo() {
    copyToScreen(_top, Recti(0, 0, 1, 1), Rectf(0, 0, 0, 0), 400);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
    Recti clip = std::exchange(_clip, Recti(0, 0, 400, 240));
    _onScreen = true;
    _batch = {};
    GraphicsImage * stone = assets->getIcon("leather");
    DrawQuad2D(stone, Recti(30, 50, 400, 240), Recti(0, 0, 400, 240), Color(200, 200, 200));
    use({_white});
    auto frame = [&](const Recti &r) {
        for (auto [d, c] : {std::pair(2, Color(95, 80, 55)), std::pair(1, Color(200, 175, 120))}) quad(r.x - d, r.y - d, r.x + r.w + d, r.y + r.h + d, 0.5f, 0.5f, 0.5f, 0.5f, c);
        quad(r.x, r.y, r.x + r.w, r.y + r.h, 0.5f, 0.5f, 0.5f, 0.5f, Color(20, 18, 15));
    };
    static constexpr CtrPanelPart mm7Parts[] = {{ctrInfoMap, {8, 8, 148, 138}}, {{484, 150, 70, 82}, {164, 8, 58, 67}}, {{554, 150, 70, 82}, {164, 79, 58, 67}}, {{476, 236, 160, 80}, {231, 8, 160, 80}}, {{476, 318, 160, 28}, {231, 92, 160, 28}}};
    const std::span<const CtrPanelPart> parts = isMm6() || isMm8() ? ctrGameInfoParts() : std::span<const CtrPanelPart>(mm7Parts);
    for (const CtrPanelPart &part : parts) frame(part.screen);
    quad(8, 152, 392, 153, 0.5f, 0.5f, 0.5f, 0.5f, Color(200, 175, 120));

    GUIFont *font = &*assets->pFontSmallnum;
    static constexpr struct { InputAction action; const char *what; } keys[] = {
        {INPUT_ACTION_ATTACK, "Attack"}, {INPUT_ACTION_QUICK_CAST, "Quick spell"}, {INPUT_ACTION_INTERACT, "Use"}, {INPUT_ACTION_JUMP, "Jump"},
        {INPUT_ACTION_TOGGLE_TURN_BASED, "Turns"}, {INPUT_ACTION_REST, "Rest"}, {INPUT_ACTION_ESCAPE, "Menu"}, {INPUT_ACTION_NEXT_CHAR, "Hero"},
        {INPUT_ACTION_OPEN_MAP, "Map"}, {INPUT_ACTION_OPEN_SPELLBOOK, "Spells"}, {INPUT_ACTION_OPEN_INVENTORY, "Inventory"}, {INPUT_ACTION_OPEN_QUESTS, "Quests"},
        {INPUT_ACTION_OPEN_AUTONOTES, "Notes"}, {INPUT_ACTION_FLY_UP, "Fly up"}, {INPUT_ACTION_FLY_DOWN, "Fly down"}, {INPUT_ACTION_FLY_LAND, "Land"}};
    for (int i = 0; i < 16; i++) {
        int x = 10 + i % 4 * 97, y = 156 + i / 4 * 16;
        PlatformKey key = keyboardActionMapping->gamepadKeyFor(keys[i].action);
        const char *name = keys[i].action == INPUT_ACTION_OPEN_INVENTORY ? "L+A" : ctrKeyName(key != PlatformKey::KEY_NONE ? key : keyboardActionMapping->keyFor(keys[i].action));
        font->DrawTextLine(name, Color(255, 210, 110), Color(255, 210, 110), {x, y});
        font->DrawTextLine(keys[i].what, Color(235, 230, 220), Color(235, 230, 220), {x + font->GetLineWidth(name) + 5, y});
    }
    std::string line = fmt::format("Day {}  {}:{:02}", pParty->uCurrentDayOfMonth + 1, pParty->uCurrentHour, pParty->uCurrentMinute);
    font->DrawTextLine(line, Color(235, 230, 220), Color(235, 230, 220), {234, 127});
    extern int game_ui_torchLight, game_ui_wizardEye;
    if (pParty->TorchlightActive()) DrawQuad2D(pIconsFrameTable->animationFrame(game_ui_torchLight, animTimer->time()), {330, 122});
    if (pParty->wizardEyeActive()) DrawQuad2D(pIconsFrameTable->animationFrame(game_ui_wizardEye, animTimer->time()), {360, 122});
    if (overlayVisible) {
        line = overlay;
        std::ranges::replace(line, '\n', ' ');
        font->DrawTextLine(line, Color(150, 200, 150), Color(150, 200, 150), {10, 224});
    }
    flush();
    _onScreen = false;
    _clip = clip;
    _batch = {};

    // The rest is copied from the canvas.
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
    C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Both, GPU_TEXTURE0);
    C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_Both, GPU_REPLACE);
    C3D_TexBind(0, &_canvasTexture);
    int first = _used;
    for (const CtrPanelPart &part : parts) {
        const Recti &from = part.canvas, &to = part.screen;
        quad(to.x, to.y, to.x + to.w, to.y + to.h, float(from.x) / CANVAS_W, 1 - float(from.y) / CANVAS_H, float(from.x + from.w) / CANVAS_W, 1 - float(from.y + from.h) / CANVAS_H, Color(255, 255, 255));
    }
    if (_used > first) drawArrays(GPU_TRIANGLES, first, _used - first);
    _batchStart = _used;
}

void CtrRenderer::drawBorder() {
    CTR_PROFILE("P-Rand");
    _borderDrawn = false;
    if (!assets || !engine || uCurrentlyLoadedLevelType == LEVEL_NULL) return;
    CtrTexture *t = textureOf(&*assets->getIcon("leather"));
    if (!t) return;
    flush();
    Recti clip = std::exchange(_clip, Recti(BORDER_X, 240, 80, 240));
    use({t});
    quad(BORDER_X, 240, BORDER_X + 80, 480, t->u(0), t->v(0), t->u(80), t->v(240), Color(150, 150, 150));
    use({_white});
    auto line = [&](int x, Color c) { quad(BORDER_X + x, 240, BORDER_X + x + 1, 480, 0.5f, 0.5f, 0.5f, 0.5f, c); };
    line(37, Color(120, 105, 75)); line(38, Color(190, 170, 125)); line(39, Color(30, 25, 18));
    line(40, Color(30, 25, 18)); line(41, Color(190, 170, 125)); line(42, Color(120, 105, 75));
    flush();
    _clip = clip;
    _borderDrawn = true;
}

// What's written on a button, after the player's choice of keys. See `CtrPanelButton::key`.
static std::string keyLabel(const CtrPanelButton &button) {
    static constexpr std::pair<CtrPanelAction, InputAction> actions[] = {{PANEL_ATTACK, INPUT_ACTION_ATTACK}, {PANEL_SPELL, INPUT_ACTION_QUICK_CAST}, {PANEL_USE, INPUT_ACTION_INTERACT}, {PANEL_BOOK, INPUT_ACTION_OPEN_SPELLBOOK},
        {PANEL_MAP, INPUT_ACTION_OPEN_MAP}, {PANEL_QUESTS, INPUT_ACTION_OPEN_QUESTS}, {PANEL_REST, INPUT_ACTION_REST}};
    static constexpr std::pair<std::string_view, const char *> shorter[] = {{"SELECT", "SEL"}, {"START", "STA"}, {"Up", "#ar_up_up"}, {"Down", "#ar_dn_up"}, {"Left", "#con_arrl"}, {"Right", "#con_arrr"},
        {"L+Up", "L#ar_up_up"}, {"L+Down", "L#ar_dn_up"}, {"L+Left", "L#con_arrl"}, {"L+Right", "L#con_arrr"}};
    for (auto [panel, action] : actions) if (panel == button.action) {
        PlatformKey key = keyboardActionMapping->gamepadKeyFor(action);
        std::string name = ctrKeyName(key != PlatformKey::KEY_NONE ? key : keyboardActionMapping->keyFor(action));
        for (auto [from, to] : shorter) if (name == from) return to;
        return name;
    }
    return button.key;
}

// The game's small buttons lack two that are needed here. They get a stone slab from an existing one, and a picture in the same colors.
// Buttons come in stone, marble, and black marble, just like the rest of the frame.

static std::string alignedIcon(std::string_view name) {
    std::string result(name);
    if (pParty && result.ends_with("-a")) result.back() = pParty->alignment == PartyAlignment_Good ? 'b' : pParty->alignment == PartyAlignment_Evil ? 'c' : 'a';
    return result;
}

CtrTexture *CtrRenderer::ownIcon(int which) {
    CtrTexture *&icon = _ownIcons[pParty ? std::clamp(int(pParty->alignment), 0, 2) : 1][which];
    if (icon) return icon;
    static constexpr const char *FIGURE[] = {"......####......", ".....#oo++#.....", "....#ooo++-#....", "....#oo+++-#....", "....#oo++--#....", "....#oo++--#....", ".....#o+--#.....", "......#+-#......", "....##o+-+##....", "..##ooo++++-##..", ".#ooooo+#+++--#.", ".#ooo+o+#++-+-#.", "#ooo+#oo#+-#+--#", "#oo++#o+#+-#+--#", "#oo+-#o++--#+--#", "################"};
    static constexpr const char *SWAP[] = {"....##......####", "...#oo#.....#oo#", "..#ooo+#....#o+#", ".#oooo++#...#o+#", "#ooooo+++#..#o+#", "####oo####..#o+#", "...#oo#.....#o+#", "...#oo#.....#o+#", "...#o+#..####o+####", "...#o+#..#oooo+++-#", "...#o+#...#ooo++-#.", "...#o+#....#oo+-#..", "...#+-#.....#+-#...", "...####......##...."};
    GraphicsImage * tent = assets->getIcon(alignedIcon("ib-m2d-a"));
    const int shift = int(tent->width()) - 34; // The black one has another column on the left.
    RgbaImage image = RgbaImage::uninitialized(tent->width(), tent->height());
    const RgbaImage &from = tent->rgba();
    for (int y = 0; y < image.height(); y++) for (int x = 0; x < image.width(); x++) {
        int k = std::max(0, x - 4 - shift) % 10;
        image[y][x] = y >= 4 && y < 23 && x >= 4 + shift && x < 30 + shift ? from[y][5 + shift + (k < 5 ? k : 9 - k)] : from[y][x];
    }
    std::span<const char *const> rows = which == 2 ? std::span<const char *const>() : which ? std::span<const char *const>(SWAP) : std::span<const char *const>(FIGURE);
    int width = 0;
    for (const char *row : rows) width = std::max(width, int(strlen(row)));
    for (int y = 0; y < int(rows.size()); y++) for (int x = 0; rows[y][x]; x++) {
        char c = rows[y][x];
        if (c != '.') image[13 - int(rows.size()) / 2 + y][17 + shift - width / 2 + x] = c == '#' ? Color(24, 16, 8) : c == 'o' ? Color(224, 206, 180) : c == '+' ? Color(192, 164, 134) : Color(118, 86, 54);
    }
    return icon = CtrTexture::create(image);
}

// Two arrows, to swap the screens.
CtrTexture *CtrRenderer::swapIcon() {
    static CtrTexture *icon = nullptr;
    if (icon) return icon;
    RgbaImage image = RgbaImage::solid(Color(0, 0, 0, 0), 28, 18);
    for (int pass = 0; pass < 2; pass++) { // The shadow first.
        auto dot = [&](int x, int y) { image[y + 1 - pass][x + 1 - pass] = pass ? Color(255, 255, 255) : Color(0, 0, 0); };
        for (int x = 2; x < 24; x++) for (int k = 0; k < 2; k++) { dot(x, 4 + k); dot(x, 12 + k); }
        for (int k = 0; k < 5; k++) for (int d = -k; d <= k; d++) { if (4 + d >= 0) dot(26 - k, 4 + d); dot(k, 12 + d); }
    }
    return icon = CtrTexture::create(image);
}

// The game's picture, half again as large and without the stone around it.
CtrTexture *CtrRenderer::largeIcon(const std::string &name) {
    static std::map<std::string, CtrTexture *> icons;
    CtrTexture *&icon = icons[name];
    if (icon) return icon;
    GraphicsImage * source = assets->getIcon(name);
    const RgbaImage &from = source->rgba();
    const int left = 5 + (name.back() == 'c'), top = 4, w = from.width() - 5 - left, h = from.height() - 8;
    if (w < 8 || h < 8) return nullptr;
    std::array<std::vector<uint8_t>, 3> edge;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (!x || !y || x == w - 1 || y == h - 1) { Color c = from[top + y][left + x]; edge[0].push_back(c.r); edge[1].push_back(c.g); edge[2].push_back(c.b); }
    for (auto &channel : edge) std::ranges::nth_element(channel, channel.begin() + channel.size() / 2);
    const Color stone(edge[0][edge[0].size() / 2], edge[1][edge[1].size() / 2], edge[2][edge[2].size() / 2]);
    auto visible = [&](Color c) {
        if (c.b + 6 >= c.r && c.g > 130) return 0; // Bluish stone. The pictures are brown.
        return std::clamp((std::max({std::abs(c.r - stone.r), std::abs(c.g - stone.g), std::abs(c.b - stone.b)}) - 16) * 255 / 30, 0, 255);
    };
    RgbaImage image = RgbaImage::uninitialized(w * 3 / 2, h * 3 / 2);
    for (int y = 0; y < int(image.height()); y++) for (int x = 0; x < int(image.width()); x++) {
        int sum[3] = {}, alpha = 0;
        for (int k = 0; k < 4; k++) {
            const Color c = from[top + std::min((y * 2 + k / 2) / 3, h - 1)][left + std::min((x * 2 + k % 2) / 3, w - 1)];
            const int a = visible(c);
            sum[0] += c.r * a; sum[1] += c.g * a; sum[2] += c.b * a; alpha += a;
        }
        image[y][x] = alpha ? Color(sum[0] / alpha, sum[1] / alpha, sum[2] / alpha, alpha / 4) : Color(0, 0, 0, 0);
    }
    source->dropPixels();
    icon = CtrTexture::create(image);
    if (icon) C3D_TexSetFilter(&icon->tex, GPU_NEAREST, GPU_NEAREST);
    return icon;
}

void CtrRenderer::drawButtons() {
    CTR_PROFILE("P-Knoepfe");
    std::span<const CtrPanelButton> buttons = CtrPanel::buttons();
    if (buttons.empty() && !CtrPanel::holding() || !assets || !assets->pFontSmallnum || CtrPanel::isPage()) return;
    flush();
    Recti clip = std::exchange(_clip, Recti(PANEL_X, 0, 320, 240));
    use({_white});
    quad(PANEL_X, 0, PANEL_X + 320, 240, 0.5f, 0.5f, 0.5f, 0.5f, Color(24, 20, 16));
    auto smooth = [&](GraphicsImage *image) { CtrTexture *t = textureOf(image); if (t) C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR); return t; };
    // Pictures only: the game's small button, with more stone around the picture.
    for (size_t i = 0; i < buttons.size(); i++) if (!buttons[i].label[0] && buttons[i].icon[0]) {
        std::string_view name = buttons[i].icon;
        const bool own = name.starts_with("own-");
        const bool mm7 = !isMm6() && !isMm8();
        CtrTexture *t = own ? mm7 ? ownIcon(name == "own-swap") : swapIcon() : mm7 ? largeIcon(alignedIcon(name)) : smooth(assets->getIcon(name)), *stone = nullptr;
        if (mm7 && pParty && pParty->alignment == PartyAlignment_Evil) stone = ownIcon(2); // Black.
        else stone = marbleStrip();
        if (!t || !stone) continue;
        t->lastUse = stone->lastUse = _frame;
        const Recti &r = buttons[i].screen;
        const Color color = CtrPanel::pressed == int(i) ? Color(150, 135, 100) : Color(255, 255, 255);
        use({stone});
        const int w = stone->size.w, h = stone->size.h, xs[] = {0, 5, r.w - 5, r.w}, ys[] = {0, 5, r.h - 5, r.h}, us[] = {0, 5, w - 5, w}, vs[] = {0, 5, h - 5, h};
        const int fit = h < r.h ? 0 : h - r.h; // Rows left out of the middle.
        for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) for (int dx = xs[x]; dx < xs[x + 1]; dx += us[x + 1] - us[x]) {
            const int pw = std::min(us[x + 1] - us[x], xs[x + 1] - dx);
            quad(PANEL_X + r.x + dx, r.y + ys[y], PANEL_X + r.x + dx + pw, r.y + ys[y + 1], stone->u(us[x]), stone->v(vs[y]), stone->u(us[x] + pw), stone->v(vs[y + 1] - (y == 1 ? fit : 0)), color);
        }
        use({t});
        if (!mm7) {
            const float scale = own ? 1 : r.h > 50 ? 1.7f : 1.25f;
            const int iw = t->size.w * scale, ih = t->size.h * scale, x = PANEL_X + r.x + (r.w - iw) / 2, y = r.y + (r.h - ih) / 2;
            quad(x, y, x + iw, y + ih, t->u(0), t->v(0), t->u(t->size.w), t->v(t->size.h), color);
            continue;
        }
        if (!own) {
            const int x = PANEL_X + r.x + (r.w - t->size.w) / 2, y = r.y + (r.h - t->size.h) / 2;
            quad(x, y, x + t->size.w, y + t->size.h, t->u(0), t->v(0), t->u(t->size.w), t->v(t->size.h), color);
            continue;
        }
        const int iw = t->size.w - 10, ih = t->size.h - 8, x = PANEL_X + r.x + (r.w - iw) / 2, y = r.y + (r.h - ih) / 2;
        quad(x, y, x + iw, y + ih, t->u(5), t->v(4), t->u(5 + iw), t->v(4 + ih), color);
    }
    for (size_t i = 0; i < buttons.size(); i++) if (buttons[i].label[0]) { // A stone slab whose border keeps its size.
        const bool mm7 = !isMm6() && !isMm8();
        if (!mm7) marbleStrip();
        GraphicsImage * slab = mm7 ? assets->getIcon("restb1") : nullptr;
        const bool marble = mm7 && pParty && pParty->alignment != PartyAlignment_Neutral;
        if (!mm7) { const Recti &r = buttons[i].screen; this->marble({PANEL_X + r.x, r.y, r.w, r.h}, CtrPanel::pressed == int(i) ? Color(150, 135, 100) : Color(210, 210, 210)); continue; }
        CtrTexture *t = marble ? ownIcon(2) : textureOf(&*slab);
        if (!t) continue;
        t->lastUse = _frame;
        use({t});
        const Recti &r = buttons[i].screen;
        Color color = CtrPanel::pressed == int(i) ? Color(150, 135, 100) : Color(195, 195, 195);
        int w = t->size.w, h = t->size.h, xs[] = {0, 5, r.w - 5, r.w}, ys[] = {0, 5, r.h - 5, r.h}, us[] = {0, 5, std::min(r.w, w - 5), w}, vs[] = {0, 5, h - 5, h};
        for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) {
            int u1 = x == 2 ? w : us[x + 1], u0 = x == 2 ? w - 5 : us[x];
            quad(PANEL_X + r.x + xs[x], r.y + ys[y], PANEL_X + r.x + xs[x + 1], r.y + ys[y + 1], t->u(u0), t->v(vs[y]), t->u(u1), t->v(vs[y + 1]), color);
        }
    }
    for (const CtrPanelButton &button : buttons) if (button.icon[0] && button.label[0]) {
        GraphicsImage * icon = assets->getIcon(button.icon);
        CtrTexture *t = smooth(&*icon);
        if (!t) continue;
        use({t});
        const Recti &r = button.screen;
        int h = r.h - (!button.label[0] ? 8 : button.key[0] && button.key[1] == '#' ? 21 : 17), w = icon->width() * h / std::max<int>(1, icon->height()), most = r.w - 5;
        if (!button.label[0] && w > most) { h = h * most / w; w = most; }
        int x = PANEL_X + r.x + (button.key[0] ? r.w > 70 ? 14 : 5 : (r.w - w) / 2);
        quad(x, r.y + (button.label[0] ? 3 : (r.h - h) / 2), x + w, r.y + (button.label[0] ? 3 : (r.h - h) / 2) + h, t->u(0), t->v(0), t->u(icon->width()), t->v(icon->height()), Color(255, 255, 255));
    }
    static constexpr Color WHITE_INK(255, 255, 255);
    GUIFont *font = &*assets->pFontSmallnum;
    const bool black = pParty && pParty->alignment == PartyAlignment_Evil; // Marble.
    const Color ink = black ? Color(235, 215, 190) : Color(20, 14, 8), keyInk = black ? Color(255, 110, 85) : Color(120, 20, 10);
    for (const CtrPanelButton &button : buttons) {
        const Recti &r = button.screen;
        if (!button.label[0]) continue;
        auto write = [&](const char *s, int x, int y, Color c) { if (*s) font->DrawTextLine(s, c, c, {PANEL_X + r.x + x, r.y + y}); };
        int middle = (r.w - font->GetLineWidth(button.label)) / 2, fh = font->GetHeight();
        if (button.icon[0]) {
            write(button.label, middle, r.h - fh - 2, ink);
            std::string key = keyLabel(button); // Letters, and the name of a picture after a #.
            size_t picture = key.find('#');
            int right = r.w - 6;
            if (picture != key.npos) {
                GraphicsImage * arrow = assets->getIcon(key.substr(picture + 1));
                right -= int(arrow->width());
                DrawQuad2D(arrow, {PANEL_X + r.x + right, r.y + 5}, colorTable.White);
                key.resize(picture);
                right -= 1;
            }
            if (!key.empty()) write(key.c_str(), right - font->GetLineWidth(key), 5, keyInk);
        } else {
            GUIFont *large = &*assets->pFontArrus; // Like the answers.
            large->DrawTextLine(button.label, WHITE_INK, WHITE_INK, {PANEL_X + r.x + (r.w - int(large->GetLineWidth(button.label))) / 2, r.y + (r.h - int(large->GetHeight())) / 2 + 1});
            if (button.key[0]) write(button.key, r.w - 8 - font->GetLineWidth(button.key), (r.h - fh) / 2, keyInk);
        }
    }
    if (isMm6() && CtrPanel::holding()) drawHand();
    flush();
    _clip = clip;
}

// What's in the hand, instead of the map.
void CtrRenderer::drawHand() {
    const Recti &r = ctrPad;
    GraphicsImage *stone = assets->getIcon("leather"), *icon = assets->getIcon(pParty->pPickedItem.GetIconName());
    DrawQuad2D(stone, Recti(20, 20, r.w, r.h), Recti(PANEL_X + r.x, r.y, r.w, r.h), Color(255, 255, 255));
    if (CtrPanel::carried.x < 0) {
        float scale = std::min({1.0f, 72.0f / icon->height(), 90.0f / icon->width()});
        int w = icon->width() * scale, h = icon->height() * scale;
        DrawQuad2D(icon, Recti(0, 0, icon->width(), icon->height()), Recti(PANEL_X + r.x + r.w / 2 - w / 2, r.y + (isMm6() ? 49 : 40) - h / 2, w, h), Color(255, 255, 255));
    }
    GUIFont *font = &*assets->pFontSmallnum;
    std::string name = pParty->pPickedItem.GetDisplayName();
    int length = 0; font->GetTextLenLimitedByWidth(name, r.w - 12, length);
    font->DrawTextLine(name, Color(255, 240, 210), Color(255, 240, 210), {PANEL_X + r.x + (isMm6() ? (r.w - font->GetLineWidth(name)) / 2 : 6), r.y + (isMm6() ? 5 : 2)});
    if (isMm6()) { // Sunk into its marble, and the button is the same as everywhere.
        const Recti in(PANEL_X + r.x, r.y, r.w, r.h), d(PANEL_X + ctrDrop.x, ctrDrop.y, ctrDrop.w, ctrDrop.h);
        box({in.x, in.y, in.w, 1}, Color(44, 40, 38)); box({in.x, in.y, 1, in.h}, Color(44, 40, 38));
        box({in.x, in.y + in.h - 1, in.w, 1}, Color(232, 226, 220)); box({in.x + in.w - 1, in.y, 1, in.h}, Color(232, 226, 220));
        marble(d, Color(210, 210, 210));
        GUIFont *large = &*assets->pFontCreate;
        write(large, "Drop", d.x + d.w / 2, d.y + (d.h - 14) / 2 - 1, Color(255, 255, 255), 1);
        return;
    }
    use({_white});
    const Recti &d = ctrDrop;
    quad(PANEL_X + d.x, d.y, PANEL_X + d.x + d.w - 2, d.y + d.h, 0.5f, 0.5f, 0.5f, 0.5f, Color(150, 130, 95));
    quad(PANEL_X + d.x + 1, d.y + 1, PANEL_X + d.x + d.w - 3, d.y + d.h - 1, 0.5f, 0.5f, 0.5f, 0.5f, Color(70, 30, 20));
    font->DrawTextLine("Drop", Color(255, 240, 210), Color(255, 240, 210), {PANEL_X + d.x + (d.w - font->GetLineWidth("Drop")) / 2, d.y + 6});
}

void CtrRenderer::drawPanel() {
    CTR_PROFILE("P-Leiste");
    std::span<const CtrPanelPart> parts = CtrPanel::parts();
    std::span<const CtrPanelButton> buttons = CtrPanel::buttons();
    if (isMm8() && CtrPanel::layout() == LAYOUT_INN) return drawHallInn(false);
    if (isMm8() && CtrPanel::layout() == LAYOUT_TALK && current_screen_type != SCREEN_BRANCHLESS_NPC_DIALOG) return drawHallTalk();
    if ((isMm6() || isMm8()) && parts[0].canvas.x == 673) { // Their stone has a pattern that shouldn't be stretched.
        const int extras = ctrTouchOnly(parts);
        if (isMm6()) {
            onScreen(_bottom, true, [&] { drawTexture(mm6Marble(0), Recti(0, 0, 320, 240)); });
            const bool map = parts.size() > 1 && parts[1].screen == mm6panel::map; // Under its arch.
            if (map) {
                fromCanvas(parts.subspan(1, 1), Color(255, 255, 255));
                onScreen(_bottom, false, [&] { drawMm6Arch(extras); });
            }
            C3D_TexSetFilter(&_canvasTexture, GPU_LINEAR, GPU_LINEAR);
            fromCanvas(parts.subspan(1 + map, parts.size() - 1 - map - extras), Color(255, 255, 255));
        } else drawHallPlay(CtrPanel::layout() == LAYOUT_TALK);
        if (isMm6() && CtrPanel::layout() == LAYOUT_TALK) onScreen(_bottom, false, [&] {
            for (const CtrPanelPart &part : parts) if (const Recti &r = part.screen; part.canvas.x == 485 && part.canvas.y < 200) {
                outline({r.x - 1, r.y - 1, r.w + 2, r.h + 2}, Color(16, 16, 16));
                outline({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, Color(150, 146, 136));
            }
        });
        if (extras) onScreen(_bottom, false, [&] { drawMm6Extras(); });
        std::vector<CtrPanelPart> rest;
        const bool talking = isMm6() && current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG && !buttons.empty();
        if (talking) onScreen(_bottom, false, [&] { drawSixTalk(); });
        if (!talking && !isMm8()) for (const CtrPanelButton &button : buttons) if (button.label[0] || button.icon[0]) rest.push_back({Recti(PANEL_X + button.screen.x, button.screen.y, button.screen.w, button.screen.h), button.screen});
        if (CtrPanel::holding() && isMm6()) rest.push_back({Recti(PANEL_X + ctrPad.x, ctrPad.y, ctrPad.w, ctrPad.h), ctrPad});
        if (!rest.empty()) fromCanvas(rest, Color(255, 255, 255));
    } else {
    // Everything comes from the canvas, so it's a single batch.
    copyToScreen(_bottom, parts[0].canvas, Rectf(parts[0].screen.x, parts[0].screen.y, parts[0].screen.w, parts[0].screen.h), 320);
    int first = _used;
    auto copy = [&](const Recti &from, const Recti &to) {
        quad(to.x, to.y, to.x + to.w, to.y + to.h, float(from.x) / CANVAS_W, 1 - float(from.y) / CANVAS_H, float(from.x + from.w) / CANVAS_W, 1 - float(from.y + from.h) / CANVAS_H, Color(255, 255, 255));
    };
    for (size_t i = 1; i < parts.size(); i++) copy(parts[i].canvas, parts[i].screen);
    for (const CtrPanelButton &button : buttons) copy(Recti(PANEL_X + button.screen.x, button.screen.y, button.screen.w, button.screen.h), button.screen);
    if (CtrPanel::holding()) copy(Recti(PANEL_X + ctrPad.x, ctrPad.y, ctrPad.w, ctrPad.h), ctrPad);
    if (_used > first) drawArrays(GPU_TRIANGLES, first, _used - first);
    _batchStart = _used;
    }
    if (!CtrPanel::holding() || CtrPanel::carried.x < 0) return;
    // Under the stylus.
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
    Recti clip = std::exchange(_clip, Recti(0, 0, 320, 240));
    _onScreen = true;
    _batch = {};
    GraphicsImage * icon = assets->getIcon(pParty->pPickedItem.GetIconName());
    float scale = std::min({1.0f, 90.0f / icon->height(), 90.0f / icon->width()});
    int w = icon->width() * scale, h = icon->height() * scale;
    DrawQuad2D(icon, Recti(0, 0, icon->width(), icon->height()), Recti(CtrPanel::carried.x - w / 2, CtrPanel::carried.y - h / 2, w, h), Color(255, 255, 255));
    flush();
    _onScreen = false;
    _clip = clip;
    _batch = {};
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
}

void CtrRenderer::makeOverlayFont() {
    if (_overlayFont) return;
    RgbaImage image = RgbaImage::solid(Color(0, 0, 0, 0), 128, 64);
    for (int c = 0; c < 128; c++) for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
        if (default_font_bin[c * 8 + y] >> (7 - x) & 1) image[c / 16 * 8 + y][c % 16 * 8 + x] = Color(255, 255, 255);
    _overlayFont = CtrTexture::create(image);
}

/** Draws something made of ordinary quads right onto a screen. */
void CtrRenderer::onScreen(C3D_RenderTarget *target, bool clear, const std::function<void()> &draw) {
    float width = target == _top ? 400 : 320;
    if (clear) copyToScreen(target, Recti(0, 0, 1, 1), Rectf(0, 0, 0, 0), width);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
    Recti clip = std::exchange(_clip, Recti(0, 0, int(width), 240));
    _onScreen = true;
    _batch = {};
    draw();
    flush();
    _onScreen = false;
    _clip = clip;
    _batch = {};
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
}

// The picture of the main menu, for a screen that has nothing to show: the bottom one during movies and loading, the top one over a menu.
void CtrRenderer::drawTitle(bool top) {
    if (!top) { // All of the painting, exactly half as large.
        static CtrTexture *whole = nullptr;
        if (!whole) whole = reduced("mm6title.pcx", {0, 0, 640, 480}, 320, 240);
        if (whole) {
            whole->lastUse = _frame;
            onScreen(_bottom, true, [&] { drawTexture(whole, Recti(0, 0, 320, 240)); });
            return;
        }
    }
    if (!_menuTop) _menuTop = reduced("mm6title.pcx", isMm6() ? Recti(9, 0, 400, 240) : Recti(0, 0, 640, 384), 400, 240); // Without the sword.
    if (!_menuTop) return;
    _menuTop->lastUse = _frame;
    onScreen(top ? _top : _bottom, true, [&] { drawTexture(_menuTop, Recti(0, 0, 400, 240)); });
}

extern bool isHoldingMouseRightButton();
void CtrRenderer::flushAndScale() {
    CTR_PROFILE("Bildschirme");
    beginFrame();
    end3D();
    bool resting = (std::exchange(CtrPanel::resting, false) || probe == 4) && _pictureKept; // Then both the bottom screen and its part of the canvas stay as they are.
    if (!resting) { drawBorder(); drawButtons(); }
    _pictureKept = true;
    flush();
    unscaled = true; // From here on it's about the screens, not the canvas.
    struct Restore { ~Restore() { unscaled = false; } } restore;
    if (ctrGuide::isOpen()) {
        _used = std::min(_used, MAX_VERTICES - 9000);
        _batchStart = _used;
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
        drawGuide();
        _bottomIsTitle = false;
        return;
    }
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);

    _used = std::min(_used, MAX_VERTICES - 5000 - 6 * int(strlen(overlay))); // Always leave room for the two screens.
    Recti screen(Pointi(0, 0), outputRender);
    const GUIProgressBar::Type progress = pGameLoadingUI_ProgressBar ? pGameLoadingUI_ProgressBar->type() : GUIProgressBar::TYPE_None;
    bool page = progress == GUIProgressBar::TYPE_None && topArea.isEmpty() && drawPage(), loading = assets && progress == GUIProgressBar::TYPE_Fullscreen && topArea.isEmpty();
    bool title = assets && (!topArea.isEmpty() || loading);
    if (_unseen && !page) page = true; // The window was closed in the middle of this picture, so both screens keep theirs.
    static int houseSeen = 0; // The same between a room in a tavern and the night in it.
    if (page || current_screen_type != SCREEN_HOUSE || window_SpeakInHouse || CtrPanel::layout() != LAYOUT_NONE) houseSeen = CtrPanel::frame;
    else if (engine && !title && progress == GUIProgressBar::TYPE_None && CtrPanel::frame - houseSeen < 10) page = true;
    static int titleSeen = -1000; // Between the title and what comes next, both screens just keep it.
    if (page && uCurrentlyLoadedLevelType == LEVEL_NULL) titleSeen = CtrPanel::frame;
    else if (!page && !title && progress == GUIProgressBar::TYPE_None && CtrPanel::layout() == LAYOUT_NONE && uCurrentlyLoadedLevelType == LEVEL_NULL && current_screen_type != SCREEN_PARTY_CREATION && CtrPanel::frame - titleSeen < 30) page = true;
    static bool menuSeen = false; static int movieSeen = 0; // Between the movies, the bottom screen keeps its picture, too.
    if (page) menuSeen = true;
    if (!topArea.isEmpty()) movieSeen = CtrPanel::frame;
    const bool keepTitle = !page && !title && progress == GUIProgressBar::TYPE_None && assets && uCurrentlyLoadedLevelType == LEVEL_NULL && current_screen_type != SCREEN_PARTY_CREATION && (!menuSeen || _bottomIsTitle && CtrPanel::frame - movieSeen < 90);
    if (page || progress == GUIProgressBar::TYPE_Box) {} // For the short bar the panel just stays.
    else if (loading) { if (!_bottomIsTitle) drawLoading(false); }
    else if (title || keepTitle) { if (!_bottomIsTitle) drawTitle(false); } // Once is enough, a screen keeps its picture.
    else if (resting) {}
    else if (CtrPanel::active()) { drawPanel(); if (CtrPanel::aiming()) onScreen(_bottom, false, [&] { drawAimedHeroes(); }); if (isMm6() && CtrPanel::layout() == LAYOUT_BOOK) onScreen(_bottom, false, [&] { drawSpellNames(); }); }
    else copyToScreen(_bottom, screen, Rectf(0, 0, 320, 240), 320);
    if (!loading) _bottomIsTitle = title || keepTitle; // While loading, nothing else has been drawn.

    Recti area = topArea;
    if (area.isEmpty() && engine && current_screen_type == SCREEN_GAME && GetCurrentMenuID() != MENU_MAIN)
        area = ctrWideView;
    if (area.isEmpty() && engine && (uCurrentlyLoadedLevelType == LEVEL_NULL || GetCurrentMenuID() == MENU_MAIN || pGameLoadingUI_ProgressBar && pGameLoadingUI_ProgressBar->IsActive()) && current_screen_type != SCREEN_PARTY_CREATION && current_screen_type != SCREEN_LOADGAME)
        area = screen; // Menus and loading screens.
    if (current_screen_type == SCREEN_GAMEOVER_WINDOW) area = screen;
    if (CtrPanel::layout() == LAYOUT_CARDS) area = ctrCardsTop.canvas;
    if (CtrPanel::layout() == LAYOUT_TALK && !(window_SpeakInHouse && window_SpeakInHouse->currentDialogue() == DIALOGUE_SHOP_DISPLAY_EQUIPMENT)) { // Somebody's things are shown as a whole.
        area = ctrTalkTop;
        if (isMm6() && pMovie_Track) for (const char *room : {"elem", "self", "train", "thf"}) if (ascii::noCaseStartsWith(pMediaPlayer->houseMovie(), room)) area.y = 352 - area.h; // People sit or stand further down there.
    }
    bool info = topArea.isEmpty() && CtrPanel::infoOnTop();
    if (info) area = ctrWideView;
    if (area.isEmpty() && !touching && (CtrPanel::layout() == LAYOUT_PAGE || CtrPanel::layout() == LAYOUT_TALK || current_screen_type == SCREEN_CHARACTERS || current_screen_type == SCREEN_CHEST || current_screen_type == SCREEN_HOUSE || current_screen_type == SCREEN_SPELL_BOOK))
        area = ctrMainArea; // All of the window. As long as something is touched, it's shown bigger instead.
    if (page) {}
    else if (CtrPanel::layout() == LAYOUT_BOOK && !title) onScreen(_top, true, [&] { drawSpell(); });
    else if (loading) drawLoading(true);
    else if (CtrPanel::layout() == LAYOUT_INN) {
        drawHallInn(true);
    } else if (area.isEmpty()) {
        // The bottom screen is too small for text, so the part that matters goes here.
        static int lastScreen = -1;
        if (int(current_screen_type) != lastScreen) {
            lastScreen = int(current_screen_type);
            if (!touching) focus = Pointi(234, 176);
        }
        bool wide = focus.x < 470; // The whole width of the main part of a window.
        int w = wide ? 460 : 400, h = wide ? 276 : 240, x = wide ? 8 : std::max(0, outputRender.w - w);
        int y = std::clamp(focus.y - h / 2, 0, std::max(0, outputRender.h - h));
        if (wide && focus.y < 352) y = std::clamp(y, 8, 352 - h);
        copyToScreen(_top, Recti(x, y, w, h), Rectf(0, 0, 400, 240), 400);
    } else if (area == ctrMainArea && (current_screen_type == SCREEN_MENU || current_screen_type == SCREEN_OPTIONS)) {
        drawTitle(true); // The buttons are on the bottom screen.
    } else if (info) {
        drawInfo();
    } else {
        float scale = std::min(400.0f / area.w, 240.0f / area.h), w = area.w * scale, h = area.h * scale;
        copyToScreen(_top, _shrunk && area == ctrWideView ? Recti(SHRUNK.x, 42, 400, 240) : area, Rectf((400 - w) / 2, (240 - h) / 2, w, h), 400);
        auto copy = [&](const CtrPanelPart &part) {
            const Recti &from = part.canvas, &to = part.screen;
            quad(to.x, to.y, to.x + to.w, to.y + to.h, float(from.x) / CANVAS_W, 1 - float(from.y) / CANVAS_H, float(from.x + from.w) / CANVAS_W, 1 - float(from.y + from.h) / CANVAS_H, Color(255, 255, 255));
        };
        if (CtrPanel::layout() == LAYOUT_CARDS) {
            int first = _used;
            for (int y : {0, 222}) copy({{BORDER_X + 1, 240, 36, 200}, {0, y, 400, 18}});
            drawArrays(GPU_TRIANGLES, first, _used - first);
            _batchStart = _used;
        } else if (int border = int((400 - w) / 2); border > 0 && _borderDrawn) {
            int first = _used;
            for (float x : {0.0f, 400.0f - border}) quad(x, 0, x + border, 240, float(x == 0 ? BORDER_X : BORDER_X + 80 - border) / CANVAS_W, 1 - 240.0f / CANVAS_H, float(x == 0 ? BORDER_X + border : BORDER_X + 80) / CANVAS_W, 1 - 480.0f / CANVAS_H, Color(255, 255, 255));
            drawArrays(GPU_TRIANGLES, first, _used - first);
            _batchStart = _used;
        }
    }
    if (!page && !title && engine && assets && uCurrentlyLoadedLevelType != LEVEL_NULL && current_screen_type == SCREEN_GAME && topArea.isEmpty() && CtrPanel::layout() == LAYOUT_GAME) drawHud();
    if (!page && !title && !loading && !info && (CtrPanel::layout() == LAYOUT_TALK || current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG)) drawTalk();
    if (!title && !loading && !info && engine && assets && uCurrentlyLoadedLevelType != LEVEL_NULL && engine->_statusBar) drawStatus();
    if (overlay[0] && overlayVisible && !isHoldingMouseRightButton() && !info && !page && CtrPanel::layout() != LAYOUT_BOOK) {
        makeOverlayFont();
        int first = _used;
        float x = 0, y = 4;
        for (const char *p = overlay; *p && _overlayFont && _used < MAX_VERTICES - 6; p++) {
            if (*p == '\n') { x = 0; y += 9; continue; }
            int c = *p & 127, u = c % 16 * 8, v = c / 16 * 8;
            quad(x, y, x + 8, y + 8, _overlayFont->u(u), _overlayFont->v(v), _overlayFont->u(u + 8), _overlayFont->v(v + 8), Color(255, 255, 255));
            x += 8;
        }
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
        for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
        C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Both, GPU_TEXTURE0);
        C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_Both, GPU_REPLACE);
        if (_overlayFont) C3D_TexBind(0, &_overlayFont->tex);
        if (_used > first) drawArrays(GPU_TRIANGLES, first, _used - first);
        _batchStart = _used;
    }
}


extern "C" { extern volatile u64 C3Di_vblankTick, C3Di_swapTick; void C3D_FrameWaitPrevious(void); } // Added to citro3d.

// The picture before this one shows up at the first refresh of the screen after the GPU was done with it. Until then the memory
// that this one goes to is still on the screen, so it mustn't be finished any sooner. Always waiting for a refresh though would
// turn 45 pictures per second into 30, so wait no longer than that.
void CtrRenderer::waitForTurn() {
    constexpr s64 REFRESH = 4481136;
    const u64 shown = C3Di_swapTick, refresh = C3Di_vblankTick;
    if (refresh > shown || !shown) return;
    CTR_PROFILE("Warten");
    const s64 drawing = std::max(0.0f, std::min(C3D_GetDrawingTime() * 0.9f, 14.0f) - 2) * CPU_TICKS_PER_MSEC;
    s64 left = s64(refresh) + REFRESH - drawing - s64(svcGetSystemTick());
    if (left > 0 && left < REFRESH) svcSleepThread(left * 1000 / 268);
}

void CtrRenderer::swapBuffers() {
    if (_inFrame) {
        { CTR_PROFILE("Leeren"); GSPGPU_FlushDataCache(_vertices[_bufferIndex], _used * sizeof(Vertex)); }
        { CTR_PROFILE("Warten"); C3D_FrameWaitPrevious(); } // The GPU still draws the last picture while this one is prepared.
        waitForTurn();
        { CTR_PROFILE("Abschicken"); C3D_FrameEnd(GX_CMDLIST_FLUSH); }
        _inFrame = false;
        _batch = {};
        if (onFrame) onFrame();
    }
    if (openGLContext) openGLContext->swapBuffers();
}

void CtrRenderer::Present() {
    flushAndScale();
    swapBuffers();
    ctrAudioFrame();
}

// ---------------------------------------------- 3D ----------------------------------------------

void CtrRenderer::begin3D(const CtrCamera &camera, const CtrLighting &lighting, const CtrFog &fog) {
    beginFrame();
    flush();
    _camera = camera; _lighting = lighting; _fog = fog;
    if (probe == 1) CtrWorld::draft = true;
    _flatView = ctrViewMatrix(camera);
    _flatScale = camera.viewport.h / 2.0f / std::tan(glm::radians(camera.fovY) / 2);
    _shrunk = !_wholeView && topArea.isEmpty() && CtrPanel::layout() == LAYOUT_GAME && camera.viewport == VIEW;
    { // Only the rows of the view.
        const int first = _shrunk ? 40 : 0, last = _shrunk ? 288 : 360;
        uint8_t *depth = static_cast<uint8_t *>(_canvas->frameBuf.depthBuf);
        C3D_SyncMemoryFill(reinterpret_cast<u32 *>(depth + first * CANVAS_W * 2), 0, reinterpret_cast<u32 *>(depth + last * CANVAS_W * 2), BIT(0) | 2 << 8 /* Words. */, nullptr, 0, nullptr, 0);
        C3D_FrameDrawOn(_canvas);
    }
    // Fill the view with fog color, as nothing is guaranteed to cover all of it.
    Recti clip = std::exchange(_clip, camera.viewport);
    Color color = fog.color.toColor();
    color.a = 255;
    _batch = {_white};
    quad(camera.viewport.x, camera.viewport.y, camera.viewport.x + camera.viewport.w, camera.viewport.y + camera.viewport.h, 0.5f, 0.5f, 0.5f, 0.5f, color);
    flush();
    _clip = clip;
}

void CtrRenderer::bindWorld() {
    if (_in3D) return;
    flush();
    _in3D = true;
    const Recti &v = _camera.viewport;
    // No need to draw what no screen shows.
    CtrPanelLayout layout = CtrPanel::layout();
    Recti seen = !_wholeView && (layout == LAYOUT_GAME) ? v & ctrWideView : v;
    if (seen.isEmpty()) seen = v;
    if (probe == 2) seen = Recti(seen.x + seen.w * 3 / 8, seen.y + seen.h * 3 / 8, seen.w / 4, seen.h / 4);
if (_shrunk) seen = shrink(seen);
    scissor(seen.x, CANVAS_H - seen.y - seen.h, seen.x + seen.w, CANVAS_H - seen.y, CANVAS_W, CANVAS_H);
    world.begin(_camera, _lighting, _fog, CANVAS_H, _shrunk ? SHRUNK : v);
}

void CtrRenderer::end3D() {
    if (!_in3D) return;
    world.end();
    if (probe == 1) CtrWorld::draft = false;
    _in3D = false;
    bind2D();
}

void CtrRenderer::drawSky(CtrTexture *texture, Color tint, float seconds, bool fog) {
    if (!texture) return;
    const Recti &view = _camera.viewport;
    Recti clip = std::exchange(_clip, view);

    // Clouds are a plane above the camera. The mapping is linear within a row of pixels, so thin rows look right without
    // any perspective tricks.
    glm::mat4 toWorld = glm::inverse(ctrViewMatrix(_camera));
    float scale = 2 * std::tan(glm::radians(_camera.fovY) / 2) / view.h;
    auto ray = [&](float x, float y) {
        glm::vec4 r = toWorld * glm::vec4((x - view.x - view.w / 2.0f) * scale, (view.y + view.h / 2.0f - y) * scale, -1, 0);
        return Vec3f(r.x, r.y, r.z);
    };
    float left = view.x, right = view.x + view.w;
    for (float y = view.y; y < view.y + view.h;) {
        float slope = ray(left, y).z;
        if (slope < 0.004f) break; // Reached the horizon.
        float bottom = std::min<float>(y + (slope > 0.3f ? 12 : slope > 0.1f ? 6 : 3), view.y + view.h);
        auto texel = [&](float x, float y) {
            Vec3f r = ray(x, y);
            float t = 64 / (std::max(r.z, 0.0f) + 0.03f);
            return Vec2f((seconds + r.x * t) / texture->size.w, (seconds - r.y * t) / texture->size.h);
        };
        use({texture});
        if (Vertex *v = allocate(6)) {
            const float y0 = _shrunk ? shrinkY(y) : y, y1 = _shrunk ? shrinkY(bottom) : bottom, left = _shrunk ? shrinkX(view.x) : view.x, right = _shrunk ? shrinkX(view.x + view.w) : view.x + view.w;
            Vec2f a = texel(view.x, y), b = texel(view.x + view.w, y), c = texel(view.x + view.w, bottom), d = texel(view.x, bottom);
            v[0] = {left, y0, 0, a.x, a.y, tint}; v[1] = {right, y0, 0, b.x, b.y, tint}; v[2] = {right, y1, 0, c.x, c.y, tint};
            v[3] = v[0]; v[4] = v[2]; v[5] = {left, y1, 0, d.x, d.y, tint};
        }
        y = bottom;
    }
    if (fog) { // Fade into fog towards the horizon.
        Vec3f center = ray(view.x + view.w / 2.0f, view.y + view.h / 2.0f);
        float horizon = view.y + view.h / 2.0f + center.z / std::sqrt(center.x * center.x + center.y * center.y) / scale;
        float band = view.h * 0.22f;
        Color solid = _fog.color.toColor(), clear = solid;
        solid.a = 255; clear.a = 0;
        use({_white});
        if (Vertex *v = allocate(6)) {
            v[0] = {left, horizon - band, 0, 0.5f, 0.5f, clear}; v[1] = {right, horizon - band, 0, 0.5f, 0.5f, clear}; v[2] = {right, horizon, 0, 0.5f, 0.5f, solid};
            v[3] = v[0]; v[4] = v[2]; v[5] = {left, horizon, 0, 0.5f, 0.5f, solid};
            if (_shrunk) for (int i = 0; i < 6; i++) { v[i].x = shrinkX(v[i].x); v[i].y = shrinkY(v[i].y); }
        }
        quad(left, horizon, right, view.y + view.h, 0.5f, 0.5f, 0.5f, 0.5f, solid);
    }
    flush();
    _clip = clip;
}

void CtrRenderer::drawFigures(const std::vector<Figure> &all, bool anyOrder) {
    if (probe == 3) return;
    bindWorld();
    C3D_BindProgram(&_figureProgram);
    C3D_AttrInfo *attributes = C3D_GetAttrInfo();
    AttrInfo_Init(attributes);
    AttrInfo_AddLoader(attributes, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attributes, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(attributes, 2, GPU_UNSIGNED_BYTE, 4);
    C3D_BufInfo *buffers = C3D_GetBufInfo();
    BufInfo_Init(buffers);
    BufInfo_Add(buffers, _vertices[_bufferIndex], sizeof(Vertex), 3, 0x210);
    const Recti &view = _camera.viewport;
    const Recti &target = _shrunk ? SHRUNK : view;
    C3D_SetViewport(target.x, CANVAS_H - target.y - target.h, target.w, target.h);
    C3D_Mtx mtx;
    Mtx_Ortho(&mtx, view.x, view.x + view.w, view.y + view.h, view.y, -1, 1, true);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, _uFigureMvp, &mtx);
    float n = _camera.nearClip, f = _camera.farClip;
    C3D_FVUnifSet(GPU_VERTEX_SHADER, _uFigureDepth, n / (f - n), -n * f / (f - n), 0, 0);
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_COLOR);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_AlphaTest(true, GPU_GREATER, 0);
    C3D_TexEnvInit(C3D_GetTexEnv(1));
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);

    // Those without any half transparent pixels may come in any order if they write their depth: from front to back, so that
    // less gets painted over, and all with the same picture at once. The others follow from back to front.
    auto isSolid = [](const Figure &f) { return !f.glow && f.color.a == 255 && f.texture && f.texture->hasBands; }; // Every pixel is either there or not.
    static std::vector<const Figure *> figures, others;
    figures.clear();
    others.clear();
    if (anyOrder && probe != 5) {
        static std::vector<const Figure *> groups;
        groups.clear();
        static int time = 0;
        time++;
        for (size_t i = all.size(); i-- > 0;) {
            const Figure &f = all[i];
            f.next = nullptr;
            if (!isSolid(f) || f.depth[0]) { others.push_back(&f); continue; }
            if (std::exchange(f.texture->groupedAt, time) != time) { f.texture->group = int(groups.size()); groups.push_back(&f); f.last = &f; continue; }
            const Figure *first = groups[f.texture->group];
            first->last->next = &f;
            first->last = &f;
        }
        for (const Figure *group : groups) for (const Figure *f = group; f; f = f->next) figures.push_back(f);
    } else {
        for (size_t i = all.size(); i-- > 0;) others.push_back(&all[i]);
    }
    const size_t solids = figures.size();
    figures.insert(figures.end(), others.rbegin(), others.rend());

    int lastGlow = -1;
    for (size_t i = 0; i < figures.size();) {
        const Figure &first = *figures[i];
        const bool front = i < solids;
        int start = _used;
        const bool solid = isSolid(first);
        for (; i < figures.size() && figures[i]->texture == first.texture && figures[i]->glow == first.glow && (!solid || figures[i]->color.a == 255) && (i < solids) == front; i++) {
            const Figure &q = *figures[i];
            if (!q.texture || q.distance <= n) continue;
            // Somebody right next to the camera can be a hundred screens away from what's seen. The GPU shouldn't have to deal with that.
            const auto [left, right] = std::minmax({q.x[0], q.x[1], q.x[2], q.x[3]});
            const auto [upper, lower] = std::minmax({q.y[0], q.y[1], q.y[2], q.y[3]});
            if (!(right >= view.x && left <= view.x + view.w && lower >= view.y && upper <= view.y + view.h) || right - left > 16000 || lower - upper > 16000) continue;
            // Large ones are cut into rows that are only as wide as what's in them. About half of a sprite is empty.
            if (const CtrTexture *t = q.texture; t->hasBands && !q.depth[0]) {
                const bool down = std::abs(q.v[1] - q.v[0]) > std::abs(q.u[1] - q.u[0]); // From the first corner to the second one.
                const int right = down ? 3 : 1, below = down ? 1 : 3;
                const float du = q.u[right] - q.u[0], dv = q.v[below] - q.v[0];
                const float iu = du ? 1 / du : 0, iv = dv ? 1 / dv : 0, ax = (q.x[right] - q.x[0]) , ay = (q.y[right] - q.y[0]), bx = q.x[below] - q.x[0], by = q.y[below] - q.y[0], area = std::abs(ax * by - ay * bx);
                const bool parallel = std::abs(q.x[0] + ax + bx - q.x[2]) < 0.6f && std::abs(q.y[0] + ay + by - q.y[2]) < 0.6f && std::abs(q.v[right] - q.v[0]) < 1e-4f && std::abs(q.u[below] - q.u[0]) < 1e-4f && du && dv;
                if (const int step = area > 12000 ? 1 : area > 4500 ? 2 : area > 1500 ? 4 : 8; parallel) { // In a crowd, the corners take more time than the pixels.
                    const bool upright = ay == 0 && bx == 0;
                    bool full = false;
                    for (int b = 0; b < 8; b += step) {
                        int from = 16, to = 0;
                        for (int k = b; k < b + step; k++) { from = std::min<int>(from, t->bands[k][0]); to = std::max<int>(to, t->bands[k][1]); }
                        if (from >= to) continue;
                        // The part of the texture, limited to what the sprite shows of it.
                        const float u0 = from / 16.0f, u1 = to / 16.0f, v0 = 1 - b / 8.0f, v1 = 1 - (b + step) / 8.0f;
                        float s0 = std::clamp((u0 - q.u[0]) * iu, 0.0f, 1.0f), s1 = std::clamp((u1 - q.u[0]) * iu, 0.0f, 1.0f), t0 = std::clamp((v0 - q.v[0]) * iv, 0.0f, 1.0f), t1 = std::clamp((v1 - q.v[0]) * iv, 0.0f, 1.0f);
                        if (s0 == s1 || t0 == t1) continue;
                        Vertex *v = allocate(6);
                        if (!v) { full = true; break; }
                        if (upright) { // Nearly always.
                            const float x0 = q.x[0] + ax * s0, x1 = q.x[0] + ax * s1, y0 = q.y[0] + by * t0, y1 = q.y[0] + by * t1, u2 = q.u[0] + du * s0, u3 = q.u[0] + du * s1, v2 = q.v[0] + dv * t0, v3 = q.v[0] + dv * t1, z = q.distance;
                            const Color c = q.color;
                            v[0] = {x0, y0, z, u2, v2, c}; v[1] = {x1, y0, z, u3, v2, c}; v[2] = {x1, y1, z, u3, v3, c};
                            v[3] = {x0, y0, z, u2, v2, c}; v[4] = {x1, y1, z, u3, v3, c}; v[5] = {x0, y1, z, u2, v3, c};
                            continue;
                        }
                        auto at = [&](float s, float r) { return Vertex{q.x[0] + ax * s + bx * r, q.y[0] + ay * s + by * r, q.distance, q.u[0] + du * s, q.v[0] + dv * r, q.color}; };
                        v[0] = at(s0, t0); v[1] = at(s1, t0); v[2] = at(s1, t1); v[3] = v[0]; v[4] = v[2]; v[5] = at(s0, t1);
                    }
                    if (full) break;
                    continue;
                }
            }
            Vertex *v = allocate(6);
            if (!v) break;
            static constexpr int corner[6] = {0, 1, 2, 0, 2, 3};
            for (int k = 0; k < 6; k++) { int c = corner[k]; v[k] = {q.x[c], q.y[c], q.depth[c] ? q.depth[c] : q.distance, q.u[c], q.v[c], q.color}; }
        }
        if (_used == start) { if (i < figures.size() && figures[i] == &first) break; continue; }
        const int kind = front ? 3 : solid ? 2 : first.glow;
        if (lastGlow == kind) { world.drawNext(first.texture, start, _used - start); continue; }
        lastGlow = kind;
        C3D_DepthTest(true, GPU_GEQUAL, front ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
        if (solid) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO); // Nothing has to be read back.
        else if (first.glow) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ONE);
        else C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
        C3D_FogGasMode(first.glow ? GPU_NO_FOG : GPU_FOG, GPU_PLAIN_DENSITY, false);
        C3D_TexBind(0, &first.texture->tex);
        if (!CtrWorld::draft) drawArrays(GPU_TRIANGLES, start, _used - start);
    }
    _batchStart = _used;
}

void CtrRenderer::addFlat(std::vector<Figure> *to, CtrTexture *texture, const Corner (&corners)[3], Color color) {
    if (!texture) return;
    const glm::mat4 &view = _flatView;
    const float scale = _flatScale;
    Figure f{texture, 0, false};
    for (int k = 0; k < 4; k++) {
        const Corner &corner = corners[std::min(k, 2)];
        glm::vec4 p = view * glm::vec4(corner.pos.x, corner.pos.y, corner.pos.z, 1);
        float distance = -p.z;
        if (distance <= _camera.nearClip * 2) return;
        f.x[k] = _camera.viewport.x + _camera.viewport.w / 2.0f + p.x / distance * scale;
        f.y[k] = _camera.viewport.y + _camera.viewport.h / 2.0f - p.y / distance * scale;
        if (std::abs(f.x[k]) > 1500 || std::abs(f.y[k]) > 1500) return; // Too close to the camera, coordinates of the GPU overflow.
        f.u[k] = texture->u(corner.u * texture->size.w);
        f.v[k] = texture->v(corner.v * texture->size.h);
        f.depth[k] = std::max(_camera.nearClip * 1.01f, distance * 0.99f - 3); // In front of the surface.
        f.distance = std::max(f.distance, distance);
    }
    f.color = color;
    to->push_back(f);
}

/** Has the GPU finish everything so far, so that the canvas can be read. The next frame only begins after that. */
void CtrRenderer::finishCanvas() {
    beginFrame();
    end3D();
    flush();
    GSPGPU_FlushDataCache(_vertices[_bufferIndex], _used * sizeof(Vertex));
    C3D_FrameEnd(GX_CMDLIST_FLUSH); // Everything else has been flushed where it was written. Without this, all of the memory would be.
    _inFrame = false;
    _batch = {};
    beginFrame();
    GSPGPU_InvalidateDataCache(_canvasTexture.data, _canvasTexture.size);
}

Color CtrRenderer::canvasPixel(int x, int y) const {
    const int inTile = (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3;
    const uint16_t c = static_cast<const uint16_t *>(_canvasTexture.data)[(y / 8 * (CANVAS_W / 8) + x / 8) * 64 + inTile];
    return Color((c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31);
}

RgbaImage CtrRenderer::ReadScreenPixels() {
    RgbaImage result;
    try { result = RgbaImage::uninitialized(outputRender.w, outputRender.h); } catch (const std::bad_alloc &) { return {}; }
    finishCanvas();
    for (int y = 0; y < outputRender.h; y++) for (int x = 0; x < outputRender.w; x++) result[y][x] = canvasPixel(x, y);
    return result;
}

// ------------------------------- Collecting the data from the engine -------------------------------

static GraphicsImage *waterFrame(int frame) { return assets->getBitmap(isMm6() ? "wtrtyl" : fmt::format("HDWTR{:03}", frame)); } // MM6 has a single one.

static CtrTexture *waterTexture(CtrWorld &world) {
    return world.texture(waterFrame(static_cast<int>(std::fmod(animTimer->time().realtimeMillisecondsFloat(), 1.0f) * 7)), true);
}

void CtrRenderer::BeginScene3D() {
    NullRenderer::BeginScene3D();
    _decals.clear();

    CtrCamera camera;
    camera.pos = Vec3f(pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y, pCamera3D->vCameraPos.z);
    camera.yaw = pCamera3D->_viewYaw;
    camera.pitch = pCamera3D->_viewPitch;
    camera.fovY = pCamera3D->fov_y_deg;
    camera.nearClip = pCamera3D->GetNearClip();
    camera.farClip = pCamera3D->GetFarClip();
    camera.viewport = pViewport;
    float far = camera.farClip;

    CtrFog fog;
    fog.weak = fog.strong = fog.clip = far;
    CtrLighting lighting;
    lighting.ambient = Colorf(1.0f, 1.0f, 1.0f);
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        if (config->graphics.Fog.value()) {
            if (Color color = GetLevelFogColor(); color != Color()) {
                fog = {color.toColorf(), 0.25f, 0.85f, float(pOutdoor->weather.fogWeakDistance), float(pOutdoor->weather.fogStrongDistance), far};
            } else {
                float ratio = config->graphics.FogDepthRatio.value();
                fog = {GetActorTintColor(31, 0, far, 1, 0).toColorf(), 0, 0, far * ratio, far * (1 + ratio) / 2, far};
            }
        }
        float ambient = pParty->uCurrentMinute + pParty->uCurrentHour * 60.0f;
        ambient = 0.15f + (std::sin((ambient - 360.0f) * 2 * float(M_PI) / 1440) + 1) * 0.27f;
        float diffuse = pWeather->bNight ? 0 : ambient + 0.3f;
        lighting.sun = pOutdoor->vSunlight;
        lighting.ambient = Colorf(ambient, ambient, ambient);
        lighting.diffuse = Colorf(diffuse, diffuse, diffuse);
        if (pParty->armageddon_timer) {
            lighting.ambient = lighting.diffuse = Colorf(1.0f, 0.0f, 0.0f);
        } else if (engine->IsUnderwater()) {
            Colorf sea = colorTable.Eucalyptus.toColorf();
            lighting.ambient = Colorf(sea.r * ambient, sea.g * ambient, sea.b * ambient);
            lighting.diffuse = Colorf(sea.r * (ambient + 0.3f), sea.g * (ambient + 0.3f), sea.b * (ambient + 0.3f));
        }
    }
    begin3D(camera, lighting, fog);
}

void CtrRenderer::collectLights() {
    _lighting.lights.clear();
    for (int i = 0; i < pMobileLightsStack->uNumLightsActive; i++)
        _lighting.lights.push_back({pMobileLightsStack->pLights[i].vPosition, float(pMobileLightsStack->pLights[i].uRadius), pMobileLightsStack->pLights[i].uLightColor.toColorf()});
    for (int i = 0; i < pStationaryLightsStack->uNumLightsActive; i++)
        _lighting.lights.push_back({pStationaryLightsStack->pLights[i].vPosition, float(pStationaryLightsStack->pLights[i].uRadius), pStationaryLightsStack->pLights[i].uLightColor.toColorf()});
}

void CtrRenderer::DrawOutdoorSky() {
    CTR_PROFILE("Himmel");
    if (!pOutdoor->sky_texture)
        pOutdoor->sky_texture = assets->getBitmap("plansky3");
    drawSky(world.texture(pOutdoor->sky_texture, true), GetActorTintColor(31, 0, _camera.farClip, 1, 0), animTimer->time().realtimeMillisecondsFloat(), config->graphics.Fog.value());
}

static bool isWater(const BLVFace &face) { return !face.Invisible() && face.texture && face.texture->name() == "wtrtyl"; }

// Looking them up by name takes a while for 16000 tiles, and there are only some dozen kinds.
struct TilePictures {
    std::map<const TileData *, GraphicsImage *> known;
    GraphicsImage * at(int x, int y) {
        const TileData &tile = pOutdoor->pTerrain.tileDataByGrid({x, y});
        const auto [pos, fresh] = known.try_emplace(&tile);
        if (fresh && tile.textureName != "wtrtyl") pos->second = assets->getBitmap(tile.textureName, tile.flags & TILE_GENERATED_TRANSITION);
        return pos->second;
    }
};

void CtrRenderer::DrawOutdoorTerrain() {
    CTR_PROFILE("Gelaende");
    if (!world.hasTerrain()) {
        const OutdoorTerrain &terrain = pOutdoor->pTerrain;
        TilePictures tiles;
        world.buildTerrain({
            [&](int x, int y) { return terrain.vertexByGridUnsafe({x, y}).toFloat(); },
            [&](int x, int y) { return terrain.normalsByGridUnsafe({x, y}); },
            [&](int x, int y) -> GraphicsImage * { return tiles.at(x, y); }});
    }
    collectLights();
    bindWorld();
    world.drawTerrain(waterTexture(world));
}

static bool isSkyHole(const BLVFace &face) {
    return face.Indoor_sky() && face.polygonType != POLYGON_InBetweenFloorAndWall && face.polygonType != POLYGON_Floor && uCurrentlyLoadedLevelType == LEVEL_INDOOR;
}

static GraphicsImage * currentFrame(int animation) { return pTextureFrameTable->animationFrame(animation, animTimer->time()); }

/** Changes whenever something changes that scripts, or doors if `vertices` are passed, can do to these faces. */
static uint32_t signatureOf(const std::vector<BLVFace> &faces, const std::vector<int> &ids, const std::vector<Vec3f> *vertices) {
    uint32_t result = 2166136261u;
    auto add = [&](uint32_t value) { result = (result ^ value) * 16777619u; };
    for (int id : ids) {
        const BLVFace &face = faces[id];
        FaceAttributes relevant = face.attributes & (FACE_IsInvisible | FACE_ANIMATED | FACE_IsLava | FACE_IsFluid | FACE_FlowDown | FACE_FlowUp | FACE_FlowLeft | FACE_FlowRight | FACE_INDOOR_SKY);
        add(static_cast<uint32_t>(static_cast<FaceAttributes::underlying_type>(relevant)));
        add(face.IsAnimated() ? face.animationId : reinterpret_cast<uintptr_t>(face.texture));
        add(uint16_t(face.textureDeltaU) | uint32_t(uint16_t(face.textureDeltaV)) << 16);
        if (vertices) for (int v : face.vertexIds) { const Vec3f &p = (*vertices)[v]; add(int(p.x)); add(int(p.y)); add(int(p.z)); }
    }
    return result | 1;
}

static const CtrFaces &convertFaces(const std::vector<BLVFace> &faces, const std::vector<Vec3f> &vertices, const std::vector<int> &ids) {
    static CtrFaces result; // Until the next call.
    result.faces.clear(); result.vertices.clear(); result.texels.clear();
    for (int id : ids) {
        const BLVFace &face = faces[id];
        if (face.Invisible() || face.vertexIds.size() < 3 || !face.GetTexture() || isSkyHole(face)) continue;
        CtrFace &f = result.faces.emplace_back();
        f.first = result.vertices.size(); f.count = face.vertexIds.size();
        f.texture = face.GetTexture();
        f.animation = face.IsAnimated() ? face.animationId : 0;
        f.normal = face.facePlane.normal;
        int down = std::abs(f.normal.z) >= 0.9f ? 1 : -1;
        if (face.attributes & (FACE_FlowDown | FACE_INDOOR_SKY)) f.flowV = down;
        else if (face.attributes & FACE_FlowUp) f.flowV = -down;
        if (face.attributes & FACE_FlowRight) f.flowU = 1;
        else if (face.attributes & FACE_FlowLeft) f.flowU = -1;
        f.lava = bool(face.attributes & FACE_IsLava);
        f.water = f.texture->name() == "wtrtyl" && !f.flowU && !f.flowV;
        for (size_t i = 0; i < face.vertexIds.size(); i++) {
            result.vertices.push_back(vertices[face.vertexIds[i]]);
            result.texels.push_back(Vec2f(face.textureUs[i] + face.textureDeltaU, face.textureVs[i] + face.textureDeltaV));
        }
    }
    return result;
}

// What the first picture of a map had no time for is made ready bit by bit. A whole building at once would be a hitch.
bool CtrRenderer::texturesReady(const std::vector<BLVFace> &faces, const std::vector<int> &ids, double milliseconds) {
    if (world.isFirstPicture()) return true;
    for (int id : ids) {
        const BLVFace &face = faces[id];
        if (face.Invisible() || face.vertexIds.size() < 3 || face.IsAnimated() || !face.texture || isSkyHole(face) || world.hasTexture(face.texture)) continue;
        if (_preparing > milliseconds * CPU_TICKS_PER_MSEC) return false;
        const uint64_t start = svcGetSystemTick();
        world.texture(face.texture, true);
        _preparing += svcGetSystemTick() - start;
    }
    return _preparing <= milliseconds * CPU_TICKS_PER_MSEC;
}

static const std::vector<int> &everything(size_t size) {
    static std::vector<int> result;
    result.resize(size);
    std::iota(result.begin(), result.end(), 0);
    return result;
}

void CtrRenderer::DrawOutdoorBuildings() {
    CTR_PROFILE("Gebaeude");
    bindWorld();
    CtrTexture *water = waterTexture(world);
    float seconds = animTimer->time().realtimeMillisecondsFloat();
    _preparing = 0;
    // One that's out of sight per picture.
    size_t ahead = pOutdoor->pBModels.size();
    if (_frame % 5 == 0 && !world.isFirstPicture() && _aheadAt < pOutdoor->pBModels.size()) {
        while (_aheadAt < pOutdoor->pBModels.size() && world.isBuilt(pOutdoor->pBModels[_aheadAt].index)) _aheadAt++;
        ahead = _aheadAt;
    }
    if (world.isFirstPicture()) _aheadAt = 0;
    for (size_t i = 0; i < pOutdoor->pBModels.size(); i++) {
        BSPModel &model = pOutdoor->pBModels[i];
        const bool seen = world.isVisible(model.boundingCenter, model.boundingRadius);
        if (!seen && !world.buildsAhead() && i != ahead) continue;
        if (!world.isBuilt(model.index) && !texturesReady(model.faces, everything(model.faces.size()), seen ? 9 : 2)) continue;

        world.alsoHidden = i == ahead;
        world.drawModel(model.index, model.boundingCenter, model.boundingRadius, world.keepsSignature(model.index, _frame) ? 0 : signatureOf(model.faces, everything(model.faces.size()), nullptr),
                        [&]() -> const CtrFaces & { return convertFaces(model.faces, model.vertices, everything(model.faces.size())); }, currentFrame, water, seconds);
        world.alsoHidden = false;
    }
}

void CtrRenderer::prepareRooms() {
    // Everything that touches a vertex of a door moves along with it. It's kept apart, so that opening a door doesn't
    // rebuild whole rooms.
    std::vector<int> doorOfVertex(pIndoor->vertices.size(), -1);
    for (size_t i = 0; i < pIndoor->doors.size(); i++) {
        const BLVDoor &door = pIndoor->doors[i];
        for (int k = 0; k < door.numVertices; k++)
            if (door.pVertexIDs[k] >= 0 && door.pVertexIDs[k] < int(doorOfVertex.size())) doorOfVertex[door.pVertexIDs[k]] = i;
    }
    size_t sectors = pIndoor->sectors.size();
    _rooms.assign(sectors + pIndoor->doors.size(), {});
    for (size_t i = 0; i < pIndoor->faces.size(); i++) {
        const BLVFace &face = pIndoor->faces[i];
        if (face.isPortal() || face.vertexIds.size() < 3 || face.sectorId < 0 || face.sectorId >= int(sectors)) continue;
        int door = -1;
        for (int id : face.vertexIds) door = std::max(door, doorOfVertex[id]);
        Room &room = _rooms[door >= 0 ? sectors + door : face.sectorId];
        room.door = door >= 0;
        room.faces.push_back(i);
        if (std::ranges::find(room.sectors, face.sectorId) == room.sectors.end()) room.sectors.push_back(face.sectorId);
    }
}

void CtrRenderer::DrawIndoorFaces() {
    CTR_PROFILE("Raeume");
    if (_rooms.empty()) prepareRooms();

    // Sky is just drawn behind everything, and the faces that should show it are left out.
    for (unsigned i = 0; i < pBspRenderer->num_faces; i++) {
        const BLVFace &face = pIndoor->faces[pBspRenderer->faces[i].uFaceID];
        if (!isSkyHole(face) || !face.GetTexture()) continue;
        drawSky(world.texture(face.GetTexture(), true), GetActorTintColor(0, 0, 0, 1, 0), animTimer->time().realtimeMillisecondsFloat(), false);
        break;
    }

    int dim = 0;
    for (const BLVSector &sector : pIndoor->sectors) dim = std::max<int>(dim, sector.minAmbientLightLevel);
    float ambient = std::max(0.0f, (248.0f - dim * 8) / 255.0f);
    _lighting.ambient = Colorf(ambient, ambient, ambient);
    _lighting.diffuse = Colorf();
    collectLights();
    bindWorld();

    CtrTexture *water = waterTexture(world);
    float seconds = animTimer->time().realtimeMillisecondsFloat();
    std::vector<bool> visible(pIndoor->sectors.size());
    for (unsigned i = 0; i < pBspRenderer->uNumVisibleNotEmptySectors; i++) visible[pBspRenderer->pVisibleSectorIDs_toDrawDecorsActorsEtcFrom[i]] = true;
    _preparing = 0;
    size_t ahead = _rooms.size();
    if (world.isFirstPicture()) _aheadAt = 0;
    else if (_frame % 5 == 0) {
        while (_aheadAt < _rooms.size() && world.isBuilt(100000 + _aheadAt)) _aheadAt++;
        ahead = _aheadAt;
    }
    for (size_t i = 0; i < _rooms.size(); i++) {
        Room &room = _rooms[i];
        const bool seen = std::ranges::any_of(room.sectors, [&](int sector) { return visible[sector]; });
        if (!world.buildsAhead() && !seen && i != ahead) continue;
        if (!world.isBuilt(100000 + i) && !texturesReady(pIndoor->faces, room.faces, seen ? 9 : 2)) continue;
        world.alsoHidden = i == ahead;
        // Doors only have to be looked at as long as they move, and those are fine with being rebuilt for every second picture.
        bool look = !world.keepsSignature(100000 + i, _frame);
        if (room.door) {
            const DoorState state = pIndoor->doors[i - pIndoor->sectors.size()].state;
            const bool moving = state == DOOR_OPENING || state == DOOR_CLOSING;
            if (moving) room.unsettled = 4;
            if (room.unsettled && ((_frame + i) % 2 == 0 || !room.measured)) { look = true; room.unsettled--; }
            else if (moving && room.measured) look = false;
        }
        if (!room.measured || room.door && look) {
            room.measured = true;
            room.lo = Vec3f(1e9f, 1e9f, 1e9f);
            room.hi = Vec3f(-1e9f, -1e9f, -1e9f);
            for (int id : room.faces) for (int v : pIndoor->faces[id].vertexIds) {
                const Vec3f &p = pIndoor->vertices[v];
                room.lo = Vec3f(std::min(room.lo.x, p.x), std::min(room.lo.y, p.y), std::min(room.lo.z, p.z));
                room.hi = Vec3f(std::max(room.hi.x, p.x), std::max(room.hi.y, p.y), std::max(room.hi.z, p.z));
            }
        }
        const Vec3f lo = room.lo, hi = room.hi;
        world.drawModel(100000 + i, (lo + hi) * 0.5f, (hi - lo).length() * 0.5f, !look ? 0 : signatureOf(pIndoor->faces, room.faces, room.door ? &pIndoor->vertices : nullptr),
                        [&]() -> const CtrFaces & { return convertFaces(pIndoor->faces, pIndoor->vertices, room.faces); }, currentFrame, water, seconds, 512);
        world.alsoHidden = false;
    }
}

// Upstream calculates blood on every frame. It doesn't move, so here every stain is cut into shape once, when it first shows up.
void CtrRenderer::collectBlood() {
    const BloodsplatContainer &all = *decal_builder->bloodsplat_container;
    if (_stains.size() > all.uNumBloodsplats) _stains.resize(all.uNumBloodsplats);
    int built = 0;
    for (unsigned i = 0; i < all.uNumBloodsplats; i++) {
        const Bloodsplat &splat = all.pBloodsplats_to_apply[i];
        if (i < _stains.size() && _stains[i].pos == splat.pos && _stains[i].radius == splat.radius && _stains[i].level == int(engine->_currentLoadedMapId)) continue;
        if (built++ >= 1) break;
        if (i >= _stains.size()) _stains.emplace_back();
        Stain &stain = _stains[i];
        stain = {splat.pos, splat.radius, int(engine->_currentLoadedMapId), {}};
        auto add = [&](std::vector<Vec3f> polygon, Vec3f normal) {
            float distance = dot(normal, splat.pos - polygon[0]);
            if (distance < -4 || distance >= splat.radius) return; // Behind it or out of reach.
            float size = std::sqrt(splat.radius * splat.radius - distance * distance);
            Vec3f center = splat.pos - normal * distance, u = cross(normal, std::abs(normal.z) > 0.7f ? Vec3f(1, 0, 0) : Vec3f(0, 0, 1));
            u = u / u.length();
            Vec3f v = cross(normal, u);
            for (Vec3f side : {u, -u, v, -v}) {
                std::vector<Vec3f> rest;
                for (size_t k = 0; k < polygon.size(); k++) {
                    Vec3f a = polygon[k], b = polygon[(k + 1) % polygon.size()];
                    float da = size - dot(side, a - center), db = size - dot(side, b - center);
                    if (da >= 0) rest.push_back(a);
                    if ((da >= 0) != (db >= 0)) rest.push_back(a + (b - a) * (da / (da - db)));
                }
                polygon = std::move(rest);
                if (polygon.size() < 3) return;
            }
            auto corner = [&](Vec3f p) { return Corner{p + normal * 2.0f, 0.5f + dot(u, p - center) / (2 * size), 0.5f + dot(v, p - center) / (2 * size)}; };
            for (size_t k = 1; k + 1 < polygon.size() && stain.corners.size() < 90; k++)
                for (Vec3f p : {polygon[0], polygon[k], polygon[k + 1]}) stain.corners.push_back(corner(p));
        };
        bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
        std::vector<int> near;
        auto stainOn = [&](const std::vector<BLVFace> &faces, const std::vector<Vec3f> &vertices) {
        for (int faceId : near) {
            const BLVFace &face = faces[faceId];
            if (face.vertexIds.size() < 3 || face.isPortal() || face.Invisible() || face.isFluid() || face.Indoor_sky() || !face.boundingBox.intersectsCube(splat.pos, splat.radius)) continue;
            std::vector<Vec3f> polygon;
            for (int id : face.vertexIds) polygon.push_back(vertices[id]);
            add(polygon, face.facePlane.normal);
        }
        };
        if (indoor) {
            const CtrSectors::Box question = CtrSectors::question(BBoxf::cubic(splat.pos, splat.radius));
            for (size_t s = 0; s < pIndoor->sectors.size(); s++) if (CtrSectors::all()[s].touches(question))
                for (const CtrSectors::Box &box : CtrSectors::of(s).solid) if (box.touches(question) && std::ranges::find(near, int(box.id)) == near.end()) near.push_back(box.id);
            stainOn(pIndoor->faces, pIndoor->vertices);
        } else for (const BSPModel &model : pOutdoor->pBModels) if (model.boundingBox.intersectsCube(splat.pos, splat.radius)) {
            near.resize(model.faces.size());
            std::iota(near.begin(), near.end(), 0);
            stainOn(model.faces, model.vertices);
        }
        if (!indoor) {
            Pointi from = worldToGrid(splat.pos - Vec3f(splat.radius, -splat.radius, 0)), to = worldToGrid(splat.pos + Vec3f(splat.radius, -splat.radius, 0));
            for (int y = std::max(0, std::min(from.y, to.y)); y <= std::min(126, std::max(from.y, to.y)); y++) for (int x = std::max(0, std::min(from.x, to.x)); x <= std::min(126, std::max(from.x, to.x)); x++) {
                if (pOutdoor->pTerrain.isWaterByGrid({x, y})) continue;
                auto at = [&](int dx, int dy) { Vec3i p = pOutdoor->pTerrain.vertexByGridUnsafe({x + dx, y + dy}); return Vec3f(p.x, p.y, p.z); };
                for (std::vector<Vec3f> triangle : {std::vector<Vec3f>{at(0, 0), at(1, 1), at(1, 0)}, std::vector<Vec3f>{at(0, 0), at(0, 1), at(1, 1)}}) {
                    Vec3f normal = cross(triangle[1] - triangle[0], triangle[2] - triangle[0]);
                    normal = normal / normal.length();
                    add(triangle, normal.z < 0 ? -normal : normal);
                }
            }
        }
    }
    if (_stains.empty()) return;
    if (!_blood) { // The picture is red on black, but the black must not be drawn.
        GraphicsImage * source = assets->getBitmap("hwsplat04");
        RgbaImage image = RgbaImage::uninitialized(source->width(), source->height());
        const RgbaImage &from = source->rgba();
        for (int y = 0; y < image.height(); y++) for (int x = 0; x < image.width(); x++) { Color c = from[y][x]; image[y][x] = Color(255, 255, 255, std::max({c.r, c.g, c.b}) < 24 ? 0 : std::max({c.r, c.g, c.b})); }
        _blood = CtrTexture::create(image);
        if (!_blood) return;
    }
    CtrTexture *texture = _blood;
    float light = std::clamp((_lighting.ambient.r + _lighting.ambient.g + _lighting.ambient.b) / 3 + (_lighting.diffuse.r + _lighting.diffuse.g + _lighting.diffuse.b) / 6, 0.35f, 1.0f);
    for (size_t i = 0; i < _stains.size(); i++) {
        const Stain &stain = _stains[i];
        if (stain.corners.empty() || !world.isVisible(stain.pos, stain.radius)) continue;
        Colorf c = all.pBloodsplats_to_apply[i].color.toColorf();
        Color color = Colorf(c.r * light * 0.75f, c.g * light, c.b * light).toColor();
        for (size_t k = 0; k + 2 < stain.corners.size(); k += 3) addFlat(&_decals, texture, {stain.corners[k], stain.corners[k + 1], stain.corners[k + 2]}, color);
    }
}

extern bool ctrTightMemory;
static size_t lateCount = 0; // Pictures that weren't there when they were needed.

CtrTexture *CtrRenderer::colored(GraphicsImage *image, int paletteid) {
    if (paletteid <= 0) return textureOf(image);
    // The same few hundred in every picture, so there's a shortcut.
    if (!_shortcutsValid) { _shortcuts.fill({}); _shortcutsValid = true; }
    Shortcut &shortcut = _shortcuts[((reinterpret_cast<uintptr_t>(image) >> 4) ^ (reinterpret_cast<uintptr_t>(image) >> 11) ^ paletteid * 37) % _shortcuts.size()];
    if (shortcut.image == image && shortcut.palette == paletteid) { shortcut.texture->lastUse = _frame; return shortcut.texture; }
    // The GPU has no palettes, so make a colored copy on first use.
    std::pair<GraphicsImage *, int> key(image, paletteid);
    auto pos = _palettized.find(key);
    if (pos == _palettized.end()) {
        auto wanted = _wanted.find(key);
        const LodReader::LodRegion *region = ctrSprites::isOpen() && !paletteSource ? engine->resources()->spriteRegion(image->name()) : nullptr;
        if (region) {
            if (wanted == _wanted.end()) wanted = order(key, *region, true);
            else if (!wanted->second.urgent && ctrSprites::cancel(wanted->second.id)) { _orders.erase(wanted->second.id); _wanted.erase(wanted); wanted = order(key, *region, true); } // Was only a guess, but now it's needed.
            // Until it's there, something similar has to do: another frame of the same animation, or else of the same monster.
            for (uint32_t similar : similarNames(image)) if (auto other = _standIns.find({similar, paletteid}); other != _standIns.end())
                if (auto found = _palettized.find({other->second, paletteid}); found != _palettized.end()) { found->second->lastUse = _frame; return found->second; }
            // Whoever is new shows up a moment later. But not much later.
            if (_frame - wanted->second.frame < 5 || _loadFrame == _frame) { if (_late.insert(key).second) lateCount++; return nullptr; }
            _loadFrame = _frame;
            CTR_PROFILE("Laden");
            ctrSprites::cancel(wanted->second.id);
            _orders.erase(wanted->second.id);
            _wanted.erase(wanted);
            if (CtrTexture *texture = CtrTexture::createSprite(ctrSprites::decode({uint32_t(region->offset), uint32_t(region->size)}, *spriteColors(paletteid)))) return keep(key, texture);
        }
        CTR_PROFILE("Laden");
        Palette palette = paletteSource ? paletteSource(paletteid) : engine->resources()->palette(paletteid);
        GrayscaleImage indices = image->loadIndices();
        CtrTexture *texture = indices ? CtrTexture::createSprite(indices, palette) : CtrTexture::create(image->rgba(), &palette);
        if (!indices) image->dropPixels();
        return texture ? keep(key, texture) : nullptr;
    }
    pos->second->lastUse = _frame;
    shortcut = {image, paletteid, pos->second};
    return pos->second;
}

CtrTexture *CtrRenderer::keep(std::pair<GraphicsImage *, int> key, CtrTexture *texture) {
    texture->lastUse = _frame;
    if (_late.erase(key)) texture->bornAt = _frame; // Was missing in the last pictures, so it doesn't just pop up.
    _shortcutsValid = false; _palettized[key] = texture;
    for (uint32_t similar : similarNames(key.first)) _standIns[{similar, key.second}] = key.first;
    return texture;
}

// Names of sprites start with the monster, and end in a frame and a direction.
std::array<uint32_t, 2> CtrRenderer::similarNames(GraphicsImage *image) {
    std::string_view name = image->name();
    std::hash<std::string_view> hash;
    return {uint32_t(hash(name.substr(0, name.size() < 3 ? 0 : name.size() - 2))), uint32_t(hash(name.substr(0, std::min<size_t>(name.size(), 4)))) ^ 0x5A5A5A5A};
}

std::shared_ptr<const CtrSpriteColors> CtrRenderer::spriteColors(int paletteid) {
    std::shared_ptr<const CtrSpriteColors> &result = _spriteColors[paletteid];
    if (!result) {
        Palette palette = engine->resources()->palette(paletteid);
        auto colors = std::make_shared<CtrSpriteColors>();
        colors->colors[0] = 0;
        for (int i = 1; i < 256; i++) { Color c = palette.colors[i]; colors->colors[i] = (c.r >> 3) << 11 | (c.g >> 3) << 6 | (c.b >> 3) << 1 | 1; }
        result = colors;
    }
    return result;
}

CtrRenderer::Wanted::iterator CtrRenderer::order(std::pair<GraphicsImage *, int> key, const LodReader::LodRegion &region, bool urgent) {
    int id = ctrSprites::request({uint32_t(region.offset), uint32_t(region.size)}, spriteColors(key.second).get(), urgent);
    _orders[id] = key;
    return _wanted.insert_or_assign(key, WantedSprite{id, _frame, urgent}).first;
}

void CtrRenderer::receiveSprites() {
    for (ctrSprites::Result &result : ctrSprites::take(6)) {
        auto pos = _orders.find(result.id);
        if (pos == _orders.end()) continue; // Not needed anymore.
        std::pair<GraphicsImage *, int> key = pos->second;
        _orders.erase(pos);
        _wanted.erase(key);
        if (_palettized.contains(key)) continue;
        if (CtrTexture *texture = CtrTexture::createSprite(result.sprite)) keep(key, texture);
    }
}

/**
 * While the map is being loaded: gets the pictures of everything that stands around, and of whoever lives close by, so that they are there from
 * the first moment. Works on both cores, and stops when it takes too long or too much memory. `planAhead` does the rest later.
 */
void CtrRenderer::preload() {
    if (!ctrSprites::isOpen() || !ctrSprites::sizes() || paletteSource) return;
    using Key = std::pair<GraphicsImage *, int>;
    const uint64_t start = svcGetSystemTick();
    std::vector<Key> keys;
    std::set<Key> known;
    std::set<int> sprites;
    auto addFrames = [&](SpriteFrame *frame, bool all) {
        for (;; frame++) {
            for (int octant : {0, 1, 7, 2, 6, 3, 5, 4}) {
                if (!all && octant > 2 && octant < 6) continue; // Fighters look at the party.
                Key key((frame->sprites[octant] ? frame->sprites[octant]->texture : nullptr), frame->paletteId);
                if (key.first && key.second > 0 && known.insert(key).second) keys.push_back(key);
            }
            if (!(frame->flags & SPRITE_FRAME_HAS_MORE)) break;
        }
    };
    auto add = [&](int sprite, bool all) {
        if (sprite <= 0 || sprite >= int(pSpriteFrameTable->pSpriteSFrames.size()) || !sprites.insert(sprite).second) return;
        pSpriteFrameTable->InitializeSprite(sprite);
        addFrames(&pSpriteFrameTable->pSpriteSFrames[sprite], all);
    };

    std::vector<std::pair<float, const LevelDecoration *>> things;
    for (const LevelDecoration &decoration : pLevelDecorations) things.emplace_back((decoration.vPosition - pParty->pos).lengthSqr(), &decoration);
    std::ranges::sort(things);
    std::vector<std::pair<float, const Actor *>> near;
    for (const Actor &actor : pActors) if (actor.aiState != Removed && actor.aiState != Disabled) near.emplace_back((actor.pos - pParty->pos).lengthSqr(), &actor);
    std::ranges::sort(near);
    static constexpr float CLOSE = 7000.0f * 7000.0f; // What's further away is small, and there's time to get it while the party walks there.
    bool close = true;
    auto addThings = [&] { for (auto [distance, decoration] : things) {
        if ((distance < CLOSE) != close) continue;
        const DecorationData *data = pDecorationTable->decoration(decoration->uDecorationDescID);
        if (!data || data->uFlags & (DECORATION_DESC_EMITS_FIRE | DECORATION_DESC_MARKER | DECORATION_DESC_DONT_DRAW)) continue;
        if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && engine->config->graphics.SeasonsChange.value()) {
            if (SpriteFrame *frame = LevelDecorationChangeSeason(data, 0_ticks, pParty->uCurrentMonth); frame && sprites.insert(-1 - int(frame - pSpriteFrameTable->pSpriteSFrames.data())).second) addFrames(frame, true);
        } else {
            add(data->uSpriteID, true);
        }
    } };
    addThings();
    for (auto [distance, actor] : near) if (distance < CLOSE) {
        if (actor->aiState == Dead) add(actor->spriteIds[ANIM_Dead], true);
        else { add(actor->spriteIds[ANIM_Standing], true); add(actor->spriteIds[ANIM_Walking], true); }
    }
    const size_t needed = keys.size();
    close = false;
    addThings();
    for (SpriteObject &object : pSpriteObjects) if (object.uObjectDescID) if (SpriteFrame *frame = object.spriteFrame()) addFrames(frame, true);

    for (auto [_, actor] : near) if (actor->aiState == Dead) add(actor->spriteIds[ANIM_Dead], true);
    for (auto [_, actor] : near) if (actor->aiState != Dead) { add(actor->spriteIds[ANIM_Standing], true); add(actor->spriteIds[ANIM_Walking], true); }
    for (auto [_, actor] : near) if (actor->aiState != Dead) for (ActorAnimation animation : {ANIM_Bored, ANIM_AtkMelee, ANIM_GotHit, ANIM_AtkRanged, ANIM_Dying, ANIM_Dead}) add(actor->spriteIds[animation], animation == ANIM_Bored);

    if (linearSpaceFree() < 20 * 1024 * 1024) { // Make room: whoever was on the last map isn't here.
        C3Di_RenderQueueWaitDone();
        for (auto pos = _palettized.begin(); pos != _palettized.end();) {
            if (!pos->second || known.contains(pos->first) || _inFrame && pos->second->lastUse >= _frame) { ++pos; continue; }
            discard(pos->second);
            pos = _palettized.erase(pos);
        }
        _shortcutsValid = false;
        for (auto &trash : _trash) std::erase_if(trash, [&](CtrTexture *texture) { if (_inFrame && texture->lastUse >= _frame) return false; CtrTexture::destroy(texture); return true; });
    }

    _ahead = std::move(keys); _aheadNeeded = needed; _aheadNext = 0;
    _aheadImages.clear();
    for (const Key &key : _ahead) _aheadImages.insert(key.first);

    // The other core gets started with that, while this one makes the world. Then both of them get what's close by.
    const int bar = pGameLoadingUI_ProgressBar->current();
    preloadWorld([&](float share) { if (_aheadNext < _aheadNeeded) orderAhead(3, true); else receiveSprites(); pGameLoadingUI_ProgressBar->advance(bar, share * 0.6f); });
    const uint64_t second = svcGetSystemTick(), longest = (ctrTightMemory ? 60 : 2500) * uint64_t(CPU_TICKS_PER_MSEC); // Tests have to get there as well.
    const size_t from = _aheadNext;
    const int middle = pGameLoadingUI_ProgressBar->current();
    while (_aheadNext < _aheadNeeded && svcGetSystemTick() - second < longest && linearSpaceFree() > 12 * 1024 * 1024) {
        orderAhead(3, true);
        pGameLoadingUI_ProgressBar->advance(middle, std::max(float(_aheadNext - from) / std::max<size_t>(_aheadNeeded - from, 1), float(svcGetSystemTick() - second) / longest));
        const LodReader::LodRegion *region = nextAhead();
        if (!region) break;
        const Key key = _ahead[_aheadNext++];
        if (CtrTexture *texture = CtrTexture::createSprite(ctrSprites::decode({uint32_t(region->offset), uint32_t(region->size)}, *spriteColors(key.second)))) keep(key, texture); else break;
    }
    for (int i = 0; i < 200 && !_orders.empty(); i++) { receiveSprites(); if (!_orders.empty()) svcSleepThread(1000 * 1000); }
    pGameLoadingUI_ProgressBar->advance(bar, 1);
    printf(" Vorgeladen: %d von %d nahen, %d im ganzen, Welt %d ms, Figuren %d ms, linear frei %d KB\n", int(std::min(_aheadNext, _aheadNeeded)), int(_aheadNeeded), int(_ahead.size()), int((second - start) / uint64_t(CPU_TICKS_PER_MSEC)), int((svcGetSystemTick() - second) / uint64_t(CPU_TICKS_PER_MSEC)), int(linearSpaceFree() / 1024));
}

// Goes on to the next one that isn't there yet.
const LodReader::LodRegion *CtrRenderer::nextAhead() {
    for (; _aheadNext < _ahead.size(); _aheadNext++) {
        const auto &key = _ahead[_aheadNext];
        if (!_palettized.contains(key) && !_wanted.contains(key)) if (const LodReader::LodRegion *region = engine->resources()->spriteRegion(key.first->name())) return region;
    }
    return nullptr;
}

void CtrRenderer::orderAhead(int most, bool urgent) {
    receiveSprites();
    while (ctrSprites::waiting() < most && linearSpaceFree() > 12 * 1024 * 1024) {
        const LodReader::LodRegion *region = nextAhead();
        if (!region) return;
        order(_ahead[_aheadNext++], *region, urgent);
    }
}

/** All that the ground, the houses or the rooms are covered with, so that the first picture doesn't have to wait for it. */
void CtrRenderer::preloadWorld(const std::function<void(float)> &progress) {
    const uint64_t start = svcGetSystemTick(), longest = 4000 * uint64_t(CPU_TICKS_PER_MSEC);
    using Picture = GraphicsImage *;
    std::vector<std::pair<Picture, bool>> pictures;
    std::set<std::pair<const void *, bool>> known;
    std::set<int> animations;
    auto add = [&](const Picture &image, bool repeat) { if (image && known.insert({&*image, repeat}).second) pictures.emplace_back(image, repeat); };
    auto addFaces = [&](const std::vector<BLVFace> &faces) { for (const BLVFace &face : faces) if (!face.Invisible() && face.vertexIds.size() >= 3 && !face.IsAnimated() && !isSkyHole(face)) add(face.texture, true); };
    auto addAnimation = [&](const BLVFace &face) {
        if (face.Invisible() || !face.IsAnimated()) return;
        const int id = face.animationId;
        if (!animations.insert(id).second) return;
        const Duration length = pTextureFrameTable->animationLength(id);
        Duration at;
        for (int i = 0; i < 16 && (!i || at < length); i++) { add(pTextureFrameTable->animationFrame(id, at), true); at += pTextureFrameTable->animationFrameLength(id + i); }
    };
    bool water = false;
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        TilePictures tiles;
        for (int y = 0; y < 127; y++) for (int x = 0; x < 127; x++) { add(tiles.at(x, y), false); water |= pOutdoor->pTerrain.isWaterByGrid({x, y}); }
        std::vector<std::pair<float, const BSPModel *>> models;
        for (const BSPModel &model : pOutdoor->pBModels) models.emplace_back((model.boundingCenter - pParty->pos).lengthSqr(), &model);
        std::ranges::sort(models);
        for (auto [_, model] : models) addFaces(model->faces);
        for (auto [_, model] : models) for (const BLVFace &face : model->faces) { addAnimation(face); water |= isWater(face); }
    } else if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        addFaces(pIndoor->faces);
        for (const BLVFace &face : pIndoor->faces) { addAnimation(face); water |= isWater(face); }
    }
    for (int i = 0; water && i < 7; i++) add(waterFrame(i), true);
    // This core starts with the first ones, the other one with the last ones.
    size_t first = 0, last = pictures.size();
    std::vector<size_t> own; // Only this one can do them.
    std::map<int, size_t> ordered;
    auto finish = [&](const ctrSprites::Picture &picture) {
        const auto pos = ordered.find(picture.id);
        if (pos == ordered.end()) return;
        const auto &[image, repeat] = pictures[pos->second];
        lod::LodLevels levels;
        if (picture.levels) {
            levels.size = {picture.width, picture.height};
            size_t used = 0;
            for (int w = picture.width, h = picture.height; w > 0 && h > 0 && used + size_t(w) * h <= picture.size; w /= 2, h /= 2, levels.count++) used += size_t(w) * h;
            for (int i = 0; i < 256; i++) levels.palette.colors[i] = Color(picture.palette[i * 3], picture.palette[i * 3 + 1], picture.palette[i * 3 + 2]);
            levels.zeroIsTransparent = picture.flags & 512;
            levels.pixels = Blob::view(picture.levels.get(), picture.size);
            image->finishLevels(&levels);
        }
        world.addTexture(image, repeat, levels);
        world.texture(image, repeat); // In case that wasn't enough.
        ordered.erase(pos);
    };
    bool late = false;
    while (first < last && !late || !own.empty() && !late || !ordered.empty()) {
        if (svcGetSystemTick() - start > 3 * longest) break; // The other core has stopped? Then the rest comes while playing.
        late = svcGetSystemTick() - start > longest || linearSpaceFree() < 12 * 1024 * 1024;
        progress(1 - float(last - first + own.size() + ordered.size()) / std::max<size_t>(pictures.size(), 1));
        for (const ctrSprites::Picture &picture : ctrSprites::takePictures()) finish(picture);
        while (!late && _aheadNext >= _aheadNeeded && ctrSprites::waiting() == 0 && ordered.size() < 2 && first + 1 < last) { // Figures go first there.
            const size_t i = --last;
            const LodReader::LodRegion *region = pictures[i].first->levelsRegion();
            const int id = region ? ctrSprites::requestPicture({uint32_t(region->offset), uint32_t(region->size)}) : 0;
            if (id) ordered[id] = i; else { own.push_back(i); break; }
        }
        size_t i = pictures.size();
        if (!late && first < last) i = first++;
        else if (!late && !own.empty()) { i = own.back(); own.pop_back(); }
        if (i < pictures.size()) world.texture(pictures[i].first, pictures[i].second);
        else if (!ordered.empty()) svcSleepThread(1000 * 1000);
    }
}

void ctrPreload() {
    CTR_PROFILE("Vorladen");
    if (CtrRenderer *renderer = dynamic_cast<CtrRenderer *>(render)) renderer->preload();
}

// Whoever is around will move and fight sooner or later, so get the pictures for that while there's nothing else to do.
void CtrRenderer::planAhead() {
    if (_plannedMap != engine->_currentLoadedMapId) { _plannedMap = engine->_currentLoadedMapId; _planned.clear(); }
    if (_frame % 8 || ctrSprites::waiting() > 4 || !ctrSprites::sizes() || linearSpaceFree() < 10 * 1024 * 1024 || current_screen_type != SCREEN_GAME) return;
    if (_aheadNext < _ahead.size() && linearSpaceFree() > 14 * 1024 * 1024) { orderAhead(3, false); if (ctrSprites::waiting() > 1) return; } // What else there is on this map.
    CTR_PROFILE("Vorausplanen");
    static constexpr ActorAnimation order1[] = {ANIM_Standing, ANIM_Walking}, order2[] = {ANIM_AtkMelee, ANIM_GotHit, ANIM_Dying, ANIM_Dead, ANIM_AtkRanged}, order3[] = {ANIM_Bored};
    static constexpr std::span<const ActorAnimation> orders[] = {order1, order2, order3};
    std::vector<std::pair<float, const Actor *>> near;
    for (const Actor &actor : pActors) if (actor.aiState != Removed && actor.aiState != Disabled && actor.aiState != Dead)
        if (float distance = (actor.pos - pParty->pos).length(); distance < 8000) near.emplace_back(distance, &actor);
    std::ranges::sort(near);
    if (near.size() > 40) near.resize(40);
    for (std::span<const ActorAnimation> animations : orders) for (auto [_, actor] : near) for (ActorAnimation animation : animations) {
        int sprite = actor->spriteIds[animation];
        if (!sprite || !_planned.insert(sprite).second) continue;
        pSpriteFrameTable->InitializeSprite(sprite);
        bool any = false;
        for (SpriteFrame *frame = &pSpriteFrameTable->pSpriteSFrames[sprite];; frame++) {
            for (int octant : {0, 1, 7, 2, 6, 3, 5, 4}) {
                if (animations.data() != order1 && octant > 2 && octant < 6) continue; // Fighters look at the party.
                std::pair<GraphicsImage *, int> key(frame->sprites[octant] ? frame->sprites[octant]->texture : nullptr, frame->paletteId);
                if (!key.first || key.second <= 0 || _palettized.contains(key) || _wanted.contains(key)) continue;
                if (const LodReader::LodRegion *region = engine->resources()->spriteRegion(key.first->name())) { order(key, *region, false); any = true; }
            }
            if (!(frame->flags & SPRITE_FRAME_HAS_MORE)) break;
        }
        if (any) return; // One animation at a time.
    }
}

void CtrRenderer::DoRenderBillboards_D3D() {
    if (static size_t told = 0; _frame % 300 == 0 && lateCount != told) { told = lateCount; printf(" Zu spaet gekommen: %d Bilder\n", int(lateCount)); }
    receiveSprites();
    planAhead();
    CTR_PROFILE("Figuren");
    { // By distance. With the distances side by side, instead of a look into the memory for every comparison.
        static std::vector<std::pair<int, RenderBillboardD3D *>> order;
        order.clear();
        for (unsigned i = 0; i < uNumBillboardsToDraw; i++) order.push_back({pSortedBillboardRenderListD3D[i]->view_space_z, pSortedBillboardRenderListD3D[i]});
        std::ranges::stable_sort(order, {}, &std::pair<int, RenderBillboardD3D *>::first);
        for (unsigned i = 0; i < uNumBillboardsToDraw; i++) pSortedBillboardRenderListD3D[i] = order[i].second;
    }

    collectBlood();
    if (!_decals.empty()) drawFigures(_decals);
    _decals.clear();

    static std::vector<Figure> figures;
    figures.clear();
    figures.reserve(uNumBillboardsToDraw);
    for (int i = int(uNumBillboardsToDraw) - 1; i >= 0; i--) {
        const RenderBillboardD3D &b = *pSortedBillboardRenderListD3D[i];
        GraphicsImage *image = b.texture ? b.texture : &*spell_fx_renderer->effpar03;
        CtrTexture *t = colored(image, b.paletteId);
        if (!t) continue;
        Figure &f = figures.emplace_back();
        f.texture = t;
        f.distance = b.view_space_z;
        f.glow = b.opacity != RenderBillboardD3D::Transparent;
        f.color = b.pQuads[0].diffuse;
        // Nobody pops up: what comes late fades in, and so does what comes into range.
        if (!f.glow) {
            const float young = t->bornAt >= 0 && _frame - t->bornAt < FADE ? (_frame - t->bornAt + 1) / float(FADE + 1) : 1;
            const float near = std::clamp((_camera.farClip - f.distance) / (_camera.farClip * 0.07f), 0.0f, 1.0f);
            if (const float share = young * near; share < 1) f.color.a = uint8_t(f.color.a * share);
        }
        const auto &last = b.pQuads[3].pos;
        bool triangle = last.x == 0 || last.y == 0 || last.z == 0;
        for (int k = 0; k < 4; k++) {
            const RenderVertexD3D3 &v = b.pQuads[k == 3 && triangle ? 2 : k];
            f.x[k] = v.pos.x;
            f.y[k] = v.pos.y;
            if (b.opacity == RenderBillboardD3D::Opaque_2) f.depth[k] = std::max(v.pos.z, _camera.nearClip * 1.01f); // Spheres. With one depth for each triangle, whole triangles vanish in walls.
            f.u[k] = t->u(std::clamp(v.texcoord.x, 0.01f, 0.99f) * t->size.w);
            f.v[k] = t->v(std::clamp(v.texcoord.y, 0.01f, 0.99f) * t->size.h);
        }
    }
    drawFigures(figures, true);
    end3D();
    if (!_wholeView && current_screen_type == SCREEN_GAME) {
        pickTarget();
        drawPointer();
    }
}

// Whoever is closest to the middle of the view gets attacked. No need to touch anybody.
void CtrRenderer::pickTarget() {
    if (CtrPanel::info == CtrPanel::INFO_WANTED) { // Whoever is in front of the party, friend or foe.
        CtrPanel::info = -1;
        std::vector<std::pair<float, int>> all;
        for (int i = 0; i < int(uNumBillboardsToDraw) && !CtrPanel::pointerVisible(); i++) {
            const RenderBillboardD3D &b = *pSortedBillboardRenderListD3D[i];
            if (b.sParentBillboardID == -1 || b.view_space_z > 8192) continue;
            const Pid pid = pBillboardRenderList[b.sParentBillboardID].object_pid;
            if (pid.type() != OBJECT_Actor || pid.id() >= int(pActors.size())) continue;
            const float cx = (b.pQuads[0].pos.x + b.pQuads[2].pos.x) / 2;
            if (cx < ctrWideView.x || cx > ctrWideView.x + ctrWideView.w) continue;
            all.push_back({std::abs(cx - pViewport.center().x) + b.view_space_z / 50 - (pid.id() == CtrPanel::target ? 1000 : 0), i});
        }
        std::ranges::sort(all);
        for (size_t i = 0; i < all.size() && i < 8; i++) if (EngineIocContainer::ResolveVis()->DoesRayIntersectBillboard(8192, all[i].second)) {
            CtrPanel::info = pBillboardRenderList[pSortedBillboardRenderListD3D[all[i].second]->sParentBillboardID].object_pid.id();
            break;
        }
    }
    const bool spell = CtrPanel::aimsAtActors(), pointed = CtrPanel::pointerVisible();
    const bool corpses = spell && CtrPanel::awakes();
    if (pointed && !spell) { CtrPanel::target = -1; return; } // The player aims.
    if (pointed) CtrPanel::locked = -1;
    if (!spell) CtrPanel::locked = -1;
    CtrPanel::seen.clear();
    static int checked = 0;
    static std::array<int, 512> hiddenAt = [] { std::array<int, 512> a; a.fill(-1000); return a; }();
    int best = -1, bestIndex = -1;
    float bestScore = 1e9f; Rectf frame;
    Pointi middle = pViewport.center();
    for (int i = 0; i < int(uNumBillboardsToDraw); i++) {
        const RenderBillboardD3D &b = *pSortedBillboardRenderListD3D[i];
        if (b.sParentBillboardID == -1 || b.view_space_z > 5120) continue;
        Pid pid = pBillboardRenderList[b.sParentBillboardID].object_pid;
        if (pid.type() != OBJECT_Actor || pid.id() >= int(pActors.size())) continue;
        const Actor &actor = pActors[pid.id()];
        if (corpses ? actor.aiState != Dead : !actor.CanAct() && !actor.CanBeDamaged() || actor.aiState == Dead || actor.aiState == Dying || !spell && !(actor.attributes & ACTOR_HOSTILE)) continue;
        float x0 = 1e9f, x1 = -1e9f, top = 1e9f, bottom = -1e9f;
        for (int k = 0; k < 4; k++) { bottom = std::max(bottom, b.pQuads[k].pos.y); x0 = std::min(x0, b.pQuads[k].pos.x); x1 = std::max(x1, b.pQuads[k].pos.x); top = std::min(top, b.pQuads[k].pos.y); }
        float cx = (x0 + x1) / 2;
        if (cx < pViewport.x || cx > pViewport.x + pViewport.w) continue;
        float score = std::abs(cx - middle.x) + b.view_space_z / 50 - (pid.id() == CtrPanel::target ? 45 : 0) + (actor.attributes & ACTOR_HOSTILE ? 0 : 2000) - (pid.id() == CtrPanel::locked ? 1e6f : 0); // Doesn't jump back and forth between two of them.
        if (spell) CtrPanel::seen.push_back({cx, pid.id()});
        if (pointed) { // Whoever is next to the pointer. Nobody can hit a rat that's three pixels wide.
            const Pointi p = mouse->position();
            const float dx = std::max({x0 - p.x, p.x - x1, 0.0f}), dy = std::max({top - p.y, p.y - bottom, 0.0f});
            score = std::sqrt(dx * dx + dy * dy) + std::abs(cx - p.x) / 100;
            if (score > 70) continue;
        }
        if (unsigned(_frame - hiddenAt[pid.id() % hiddenAt.size()]) < 20) continue; // Behind a wall the last time, so somebody else gets a chance.
        if (score >= bestScore) continue;
        bestScore = score; best = pid.id(); bestIndex = i; frame = Rectf(x0, top, x1 - x0, bottom - top);
    }
    // Not through walls. That takes a while to find out, so it isn't done all the time.
    if (best >= 0 && (best != CtrPanel::target || ++checked >= 15)) {
        checked = 0;
        if (!EngineIocContainer::ResolveVis()->DoesRayIntersectBillboard(5120, bestIndex)) { hiddenAt[best % hiddenAt.size()] = _frame; if (CtrPanel::locked == best) CtrPanel::locked = -1; best = -1; }
    }
    CtrPanel::target = best;
    if (best >= 0) _aimAt = Pointi(std::lround(std::clamp<float>(frame.x + frame.w / 2, ctrWideView.x, ctrWideView.x + ctrWideView.w)), std::lround(std::clamp<float>(frame.y + frame.h / 2, ctrWideView.y, ctrWideView.y + ctrWideView.h)));
}

CtrTexture *CtrRenderer::cursor(bool aiming) {
    static CtrTexture *cursors[2] = {}; // White on black, and the black is see-through no matter how the picture was loaded.
    CtrTexture *&t = cursors[aiming];
    if (!t) try {
        const auto source = assets->getIcon(aiming ? "MICON2" : "MICON1");
        const RgbaImage &from = source->rgba();
        const int w = from.width(), h = from.height();
        RgbaImage image = RgbaImage::solid(Color(0, 0, 0, 0), w + 2, h + 2);
        auto white = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && from[y][x].r + from[y][x].g + from[y][x].b > 240; };
        for (int y = 0; y < h + 2; y++) for (int x = 0; x < w + 2; x++) {
            if (white(x - 1, y - 1)) { image[y][x] = from[y - 1][x - 1]; image[y][x].a = 255; }
            else if (white(x - 2, y - 1) || white(x, y - 1) || white(x - 1, y - 2) || white(x - 1, y)) image[y][x] = Color(0, 0, 0, 170); // So that it can be seen on snow.
        }
        t = CtrTexture::create(image);
    } catch (const std::bad_alloc &) {}
    if (t) t->lastUse = _frame;
    return t;
}

void CtrRenderer::drawPointer() {
    const bool marks = CtrPanel::aimsAtActors() && CtrPanel::hero < 0 && CtrPanel::over < 0 && !CtrPanel::pointerVisible() && CtrPanel::target >= 0; // Whoever would get it.
    if (!CtrPanel::pointerVisible() && !marks) return;
    // The game's own: the arrow, or the cross to aim spells.
    const bool aiming = pGUIWindow_CastTargetedSpell != nullptr;
    CtrTexture *t = cursor(aiming);
    if (!t) return;
    t->lastUse = _frame;
    Pointi p = marks || CtrPanel::aimsAtActors() && CtrPanel::target >= 0 ? _aimAt : mouse->position(); // It jumps to whoever would get it.
    if (_shrunk) p = Pointi(std::lround(shrinkX(p.x)), std::lround(shrinkY(p.y)));
    if (aiming) p = p - Pointi(t->size.w / 2, t->size.h / 2);
    if (_inFrame) flush();
    unscaled = true;
    drawTexture(t, Recti(p, t->size));
    flush();
    unscaled = false;
}

void CtrRenderer::DrawProjectile(float srcX, float srcY, float srcDistance, float srcWidth, float dstX, float dstY, float dstDistance, float dstWidth, Ptr<GraphicsImage> texture) {
    CtrTexture *t = texture ? textureOf(&*texture) : nullptr;
    float dx = dstX - srcX, dy = dstY - srcY, length = std::sqrt(dx * dx + dy * dy);
    if (!t || length < 1) return;
    dx /= length; dy /= length;
    Figure f{t, std::max(srcDistance, dstDistance), true,
        {srcX + dy * srcWidth, dstX + dy * dstWidth, dstX - dy * dstWidth, srcX - dy * srcWidth},
        {srcY - dx * srcWidth, dstY - dx * dstWidth, dstY + dx * dstWidth, srcY + dx * srcWidth},
        {t->u(t->size.w), t->u(t->size.w), 0, 0}, {t->v(0), t->v(t->size.h), t->v(t->size.h), t->v(0)}, Color(255, 255, 255),
        {srcDistance, dstDistance, dstDistance, srcDistance}};
    drawFigures({f});
    end3D();
}

RgbaImage CtrRenderer::MakeViewportScreenshot(int width, int height) {
    RgbaImage result = RgbaImage::solid(Color(), width, height);
    if (uCurrentlyLoadedLevelType == LEVEL_NULL) return result;

    // Same as upstream: a menu might be covering the view, so draw it again.
    float yaw = 2 * float(M_PI) * pParty->_viewYaw / 2048;
    pCamera3D->_viewPitch = pParty->_viewPitch;
    pCamera3D->_viewYaw = pParty->_viewYaw;
    pCamera3D->vCameraPos = glm::vec3(pParty->pos.x - pParty->_yawGranularity * std::cos(yaw), pParty->pos.y - pParty->_yawGranularity * std::sin(yaw), pParty->pos.z + pParty->eyeLevel);
    pCamera3D->CalculateRotations(pParty->_viewYaw, pParty->_viewPitch);
    pCamera3D->CreateViewMatrixAndProjectionScale();
    pCamera3D->BuildViewFrustum();
    _wholeView = true;
    BeginScene3D();
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) pIndoor->Draw();
    else pOutdoor->Draw();
    DoRenderBillboards_D3D();
    _wholeView = false;

    finishCanvas(); // Read right from there: a copy of all of it would need more than a megabyte in one piece.
    for (int y = 0; y < height; y++) for (int x = 0; x < width; x++)
        result[y][x] = canvasPixel(pViewport.x + x * pViewport.w / width, pViewport.y + y * pViewport.h / height);
    return result;
}

std::string ctrStuckWhere() {
    std::string result = fmt::format("Messung {} Bild {} Schirm {} Spielzustand {} Aufteilung {}", CtrRenderer::probe, CtrPanel::frame, int(current_screen_type), int(uGameState), int(CtrPanel::layout()));
    if (pParty) result += fmt::format(" bei {:.0f} {:.0f} {:.0f} Blick {} {}", pParty->pos.x, pParty->pos.y, pParty->pos.z, int(pParty->_viewYaw), int(pParty->_viewPitch));
    if (engine && engine->_currentLoadedMapId != MAP_INVALID) result += fmt::format(" Karte {}", int(engine->_currentLoadedMapId));
    if (const CtrRenderer *renderer = dynamic_cast<CtrRenderer *>(render)) result += fmt::format(" {} Dreiecke, {} Befehle, {} Bilder, linear frei {} KB", renderer->world.triangles, renderer->world.batches, renderer->drawnQuads, linearSpaceFree() / 1024);
    return result;
}
