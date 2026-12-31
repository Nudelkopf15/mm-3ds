#pragma once
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>
#include "CtrTexture.h"
#include "CtrWorld.h"
#include "CtrSprites.h"
#include "Engine/MapEnums.h"
#include "Library/Lod/LodReader.h"
#include <array>
#include <functional>
#include <span>
#include <string_view>
#include "CtrPanel.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Utility/Ptr.h"

/**
 * Renderer for the 3DS GPU.
 *
 * The game draws into a 640x480 picture. The bottom screen shows all of it at exactly half size and doubles as a mouse.
 * The top screen shows either the 3D view or, in menus, a pixel-exact cutout around the cursor.
 *
 * The 3D world is drawn by `CtrWorld`.
 */
struct BLVFace;
enum class SpellId;
class CtrRenderer : public NullRenderer {
 public:
    /** From the card if it has been made before. */
    CtrTexture *kept(const std::string &name, const std::function<CtrTexture *()> &make);
    void preload();
    using NullRenderer::NullRenderer;
    virtual ~CtrRenderer();

    virtual void Initialize() override;
    void initGpu(Sizei renderSize); // Split out so that drawing can be tested without a running game.

    virtual void ClearTarget(Color color = {}) override;
    virtual void Present() override;
    virtual void flushAndScale() override;
    virtual void swapBuffers() override;

    virtual void BeginLines2D() override {}
    virtual void EndLines2D() override {}
    virtual void RasterLine2D(Pointi a, Pointi b, Color acolor, Color bcolor) override;

    virtual TextureRenderId CreateTexture(RgbaImageView image) override;
    virtual void DeleteTexture(TextureRenderId id) override;

    virtual void BeginScene2D() override;
    virtual void ScreenFade(Color color, float t) override;
    virtual void SetUIClipRect(const Recti &rect) override;
    virtual void ResetUIClipRect() override;

    using Renderer::DrawQuad2D;
    virtual void DrawQuad2D(Ptr<GraphicsImage> texture, const Recti &srcRect, const Recti &dstRect, Color color) override;
    virtual void DrawQuad2D(GraphicsImage *texture, Pointi dst, Color color = colorTable.White) override { Renderer::DrawQuad2D(texture, dst, color); } // The one of NullRenderer does nothing.
    virtual void DrawImage(Ptr<GraphicsImage> image, const Recti &rect, int paletteid = 0, Color colourmask = colorTable.White) override;
    virtual void BlendTextures(int x, int y, Ptr<GraphicsImage> item, Ptr<GraphicsImage> mask, int time, int start_opacity, int end_opacity) override;

    virtual void BeginTextNew(Ptr<GraphicsImage> texture) override;
    virtual void EndTextNew() override {}
    virtual void DrawTextNew(const Recti &srcRect, const Recti &dstRect, const TextColors &colors) override;
    virtual void DrawTwodVerts() override;

    virtual void BeginScene3D() override;
    virtual void DrawOutdoorSky() override;
    virtual void DrawOutdoorTerrain() override;
    virtual void DrawOutdoorBuildings() override;
    virtual void DrawIndoorFaces() override;
    virtual void DoRenderBillboards_D3D() override;
    virtual void DrawProjectile(float srcX, float srcY, float srcDistance, float srcWidth, float dstX, float dstY, float dstDistance, float dstWidth, Ptr<GraphicsImage> texture) override;
    virtual void BeginDecals() override { _decals.clear(); }
    void collectBlood();
    CtrTexture *_blood = nullptr;
    bool tidyUp(int age, size_t bytes = SIZE_MAX); // Throws away textures that haven't been drawn for some frames.
    virtual RgbaImage ReadScreenPixels() override;
    void finishCanvas();
    Color canvasPixel(int x, int y) const;
    virtual RgbaImage MakeViewportScreenshot(int width, int height) override;
    virtual RgbaImage MakeFullScreenshot() override { return ReadScreenPixels(); }
    virtual void ReleaseTerrain() override { world.releaseTerrain(); world.releaseModels(); tidyUp(0); }
    virtual void ReleaseBSP() override { world.releaseModels(); world.releaseTerrain(); _rooms.clear(); tidyUp(0); }

    // The same in terms of plain data. A figure is a textured quad in canvas coordinates, `distance` is measured along the view axis.
    struct Figure { CtrTexture *texture; float distance; bool glow; float x[4], y[4], u[4], v[4]; Color color; float depth[4] = {}; /* If not the same everywhere. */ mutable const Figure *next = nullptr, *last = nullptr; };
    struct Corner { Vec3f pos; float u, v; }; // Texture coordinates go from 0 to 1.
    void addFlat(std::vector<Figure> *to, CtrTexture *texture, const Corner (&corners)[3], Color color); // A triangle that lies on some surface.
    void begin3D(const CtrCamera &camera, const CtrLighting &lighting, const CtrFog &fog);
    void drawSky(CtrTexture *texture, Color tint, float seconds, bool fog);
    void drawFigures(const std::vector<Figure> &all, bool anyOrder = false); // Sorted from back to front.
    void end3D();
    void forget(GraphicsImage *image); // It is about to be deleted.
    CtrTexture *colored(GraphicsImage *image, int paletteid);
    void bindWorld();
    void waitForTurn();
    bool texturesReady(const std::vector<BLVFace> &faces, const std::vector<int> &ids, double milliseconds);
    uint64_t _preparing = 0; // Ticks spent on textures for this picture.
    size_t _aheadAt = 0;
    CtrWorld world;

    /** Area of the 640x480 picture for the top screen. If empty, a cutout around `focus` is shown. */
    Recti topArea;
    Pointi focus = {320, 240};
    bool touching = false;
    int drawnQuads = 0, droppedQuads = 0, batches = 0; // For the last finished frame.
    int evicted = 0; // Textures thrown away to make room, ever.

    Palette (*paletteSource)(int id) = nullptr;
    static char overlay[256]; // Shown at the left edge of the top screen, five letters per line fit next to the view.
    struct Slab { Recti canvas, screen; std::string label; bool active = false; bool dim = false; int look = 0, value = 0; }; // The last two are those of MM6, see CtrSix.inl.
    static std::vector<Slab> slabs(); // Buttons of the current window.
    static bool overlayVisible;
    static int probe; // Leaves out parts of the picture, to find out what they cost: 1 the world, 2 most of the world's area, 3 figures, 4 the bottom screen. 5 draws figures strictly from back to front. 0 is normal, see `statistics`.
    static int probeStart; // Asks for a run through all of them.
    CtrTexture *_overlayFont = nullptr;
    void makeOverlayFont();
    void drawPanel();
    void drawButtons();
    void drawBorder();
    void drawInfo();
    void drawHand();
    CtrTexture *ownIcon(int which);
    CtrTexture *largeIcon(const std::string &name);
    CtrTexture *_ownIcons[3][3] = {};
    void pickTarget();
    void drawPointer();
    bool _unseen = false;
    bool _onScreen = false, _shrunk = false;
    bool _borderDrawn = false, _wholeView = false;
    static void (*onFrame)(); // Called after every frame, for statistics.

 private:
    struct Vertex { float x, y, z, u, v; Color color; };
    struct Batch {
        CtrTexture *texture = nullptr;
        bool text = false;
        Color text1, text2, text3; // Colors for texture channels past the first, the first one is in the vertices.
        bool operator==(const Batch &) const = default;
    };

    void beginFrame();
    void flush();
 public:
    bool _plainText = false; // Without its shadow.
    static bool unscaled; // For windows on top of the smaller world.
 private:
    void bind2D();
    void collectLights();
    void prepareRooms();
    struct Room { std::vector<int> faces; std::vector<int> sectors; bool door = false;  Vec3f lo, hi; bool measured = false; int unsettled = 0; };
    glm::mat4 _flatView; float _flatScale = 1; // For what lies on surfaces. // Static part of a sector, or everything that moves with a door.
    std::vector<Room> _rooms;
    struct Stain { Vec3f pos; float radius = 0; int level = 0; std::vector<Corner> corners; };
    std::vector<Stain> _stains; // Of blood.
    std::vector<Figure> _decals; // Drawn on top of the finished world.

    void use(const Batch &batch);
    void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Color color);
    Vertex *allocate(int count);
    void copyToScreen(C3D_RenderTarget *target, Recti area, Rectf dst, float screenWidth);

 private:
    shaderProgram_s _program;
    DVLB_s *_shader = nullptr;
    int _uMvp = -1;
    C3D_Tex _canvasTexture;
    C3D_RenderTarget *_canvas = nullptr, *_top = nullptr, *_bottom = nullptr;
    C3D_Mtx _canvasMtx;
    shaderProgram_s _figureProgram;
    DVLB_s *_figureShader = nullptr;
    int _uFigureMvp = -1, _uFigureDepth = -1;
    bool _in3D = false;
    CtrCamera _camera;
    CtrLighting _lighting;
    CtrFog _fog;
    bool _inFrame = false;
    Recti _clip;

    Vertex *_vertices[2] = {};
    int _bufferIndex = 0, _used = 0, _batchStart = 0;
    Batch _batch;
    int _quads = 0, _dropped = 0, _batches = 0;

    CtrTexture *_white = nullptr, *_font = nullptr;
    void discard(CtrTexture *texture);
    CtrTexture *textureOf(GraphicsImage *image);
    bool makeRoom();
    void makeAllRoom();
    std::map<std::pair<GraphicsImage *, int>, CtrTexture *> _palettized;
    struct Shortcut { const void *image = nullptr; int palette = 0; CtrTexture *texture = nullptr; };
    std::array<Shortcut, 512> _shortcuts; bool _shortcutsValid = true; // To entries of `_palettized`.
    std::map<std::pair<uint32_t, int>, GraphicsImage *> _standIns; // Only used as keys for `_palettized`.
    u32 _shownAt = 0;
    bool _pictureKept = false;
    CtrTexture *_title = nullptr;
    bool _bottomIsTitle = false;
    void onScreen(C3D_RenderTarget *target, bool clear, const std::function<void()> &draw);
    void drawGuide();
    // See CtrPages.cpp.
    void write(class GUIFont *font, std::string_view text, int x, int y, Color color, int align = 0); // Or centered (1), or right-aligned (2).
    void picture(GraphicsImage *image, const Recti &from, const Recti &to, Color color);
    void slab(GraphicsImage *image, const Recti &from, const Recti &to, int border, Color color);
    void box(const Recti &rect, Color color);
    void outline(const Recti &rect, Color color);
    void fromCanvas(std::span<const CtrPanelPart> parts, Color color);
    CtrTexture *reduced(const char *name, const Recti &part, int width, int height);
    CtrTexture *reducedNow(const char *name, const Recti &part, int width, int height);
    void drawLogo(const Recti &rect);
    /** Cut out of a picture along an oval, with a smooth edge. */
    CtrTexture *oval(const char *name, const Rectf &shape);
    void drawOval(const char *name, const Rectf &shape, Pointi at, Color color);
    void drawMm6Extras();
    CtrTexture *mm6Marble(int which);
    void drawMm6Arch(bool playing);
    void drawMm6Saves(bool top);
    struct Six; // The pages of MM6, see CtrSix.inl.
 public:
    struct Hall; // The pages of MM7 and MM8, see CtrHall.inl.
 private:
    void drawMm6Supplies(), drawMm6Footer();
    void drawSixTalk(), drawSixGuide(), drawSixSpell(SpellId spell), drawSixLoading(std::string_view tip);
 public:
    static std::vector<CtrPanelPart> sixParts(int layout);
    static std::vector<CtrPanelPart> hallParts(int layout);
    static std::span<const CtrPanelButton> hallTalkButtons();
    void drawHallPlay(bool listening), drawHallTalk(), drawHallInn(bool top), drawHallFooter(), drawHallLoading(std::string_view tip), drawHallGuide(), drawHallSpell(SpellId spell);
 private:
    void drawSegue(bool top);
    CtrTexture *mm6Portrait(int face);
    CtrTexture *marbleStrip();
    CtrTexture *marbleNow();
    void drawFaces(std::span<const std::pair<int, Recti>> faces, Color color);
    void drawMm8Extras();
    void ellipse(const Rectf &to, float u0, float v0, float u1, float v1, Color color);
    void drawMm6Page();
    void drawMm6Map();
    void drawScroll();
    void drawMm8Page(bool map);
    void drawMm6Party(bool top);
    void drawLoading(bool top);
    void drawSaves(bool top);
    void drawStats(bool top);
    void drawSkills(bool top);
    void drawInventory(bool top);
    void drawTitleMenu(bool top);
    void drawSlabs();
    void drawItem(class Item *item, bool withPrice);
    void drawPortraits(int x, int y, bool column);
    void drawGoods(bool top);
    void drawBooks(bool top);
    void drawAwards(bool top);
    void drawRest(bool top);
    void drawParty(bool top);
    void marble(const Recti &r, Color color);
    void drawQuickReference(bool top);
    void drawSpell();
    void drawCredits(bool top);
    void drawSpellNames();
    void drawMm8Party(bool top);
    void drawLowerTitle(Color color);
    void drawPartyButtons();
    CtrTexture *swapIcon();
 public:
    CtrTexture *cut(const char *name, const Recti &part = {});
    struct Thing { CtrTexture *picture = nullptr; Recti shape; };
    Thing thing(const char *name, const Recti &part = {}, bool inside = true, float scale = 1);
    CtrTexture *thingNow(const char *name, const Recti &part, bool inside, float scale);
    void drawThing(const Thing &thing, float cx, float cy, float scale = 1, Color color = Color(255, 255, 255));
    void drawTexture(CtrTexture *texture, const Recti &rect, Color color = Color(255, 255, 255));
 private:
    void drawPaintedTitle(bool top); // MM6 and MM8.
    CtrTexture *_menu = nullptr, *_menuTop = nullptr;
    void drawTabs(int active);
    void drawHud();
    void ring(const Rectf &to, float width, Color color);
    void drawAimedHeroes();
    CtrTexture *cursor(bool aiming);
    void drawTalk();
    void drawGameMenu(bool top);
    void drawOptions(bool top);
    void drawStatus();
    bool drawPage();
    CtrTexture *_logo = nullptr, *_marble = nullptr;
    void drawTitle(bool top);
    int _loadFrame = -1;
    Pointi _aimAt; // Middle of `CtrPanel::target`.
    static constexpr int FADE = 14; // Pictures.
    std::set<std::pair<GraphicsImage *, int>> _late; // Weren't there when they were needed.
    // Sprites are read by another thread, see `ctrSprites`.
    struct WantedSprite { int id, frame; bool urgent; };
    using Wanted = std::map<std::pair<GraphicsImage *, int>, WantedSprite>;
    Wanted _wanted;
    std::map<int, std::pair<GraphicsImage *, int>> _orders;
    std::map<int, std::shared_ptr<const CtrSpriteColors>> _spriteColors;
    std::set<int> _planned;
    MapId _plannedMap = MAP_INVALID;
    CtrTexture *keep(std::pair<GraphicsImage *, int> key, CtrTexture *texture);
    static std::array<uint32_t, 2> similarNames(GraphicsImage *image);
    std::shared_ptr<const CtrSpriteColors> spriteColors(int paletteid);
    Wanted::iterator order(std::pair<GraphicsImage *, int> key, const LodReader::LodRegion &region, bool urgent);
    void receiveSprites();
    void planAhead();
    // The pictures of a map, in the order in which they are needed, see `preload`.
    std::vector<std::pair<GraphicsImage *, int>> _ahead;
    std::set<GraphicsImage *> _aheadImages;
    size_t _aheadNext = 0, _aheadNeeded = 0;
    const LodReader::LodRegion *nextAhead();
    void orderAhead(int most, bool urgent);
    void preloadWorld(const std::function<void(float)> &progress);
    std::set<CtrTexture *> _reloadable; // Have an owner. `_palettized` ones are not in here.
    int _frame = 3;
    std::vector<CtrTexture *> _trash[2]; // The GPU might still be using deleted textures, so they live a bit longer.
};
