#include "CtrDisk.h"
#include <sys/stat.h>
#include "GUI/UI/Mm6NpcTalk.h"
#include "GUI/UI/Mm6NpcTopics.h"
#include "CtrGames.h"
#include "CtrItemText.h"
#include "GUI/UI/Books/LloydsBook.h"
#include "CtrMarble.h"
#include "CtrStone.h"
#include "GUI/UI/Mm8PartyCreation.h"
#include "GUI/UI/Mm8Paperdoll.h"
#include "Engine/Graphics/TurnBasedOverlay.h"
#include "Engine/Objects/Mm8Ids.h"
#include "Utility/GameVariant.h"
#include <map>
#include "Engine/Resources/LodTextureCache.h"
#include "Library/Image/Pcx.h"
// Windows that are made for two screens: what can be touched is on the bottom one, titles and explanations are on the top one.
// Everything is drawn at the size of the screens' own pixels, with the game's pictures and fonts. Touches still go to the
// game's own buttons, see `CtrPanel::parts`.
#include "CtrRenderer.h"
#include "CtrProfile.h"
#include "CtrGuide.h"
#include "CtrHallShim.h"
#include "CtrSide.h"
#include "GUI/UI/Houses/AdventurersInn.h"
#include "CtrSlate.h"
#include "CtrPanel.h"
#include "GUI/UI/UICredits.h"
#include <3ds.h>
#include <unordered_set>
#include <unordered_map>
#include <fmt/format.h>
#include "Engine/AssetsManager.h"
#include "Engine/Data/AwardEnumFunctions.h"
#include "Engine/Data/AwardEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/AwardTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIChest.h"
#include "Engine/Tables/ChestTable.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/UIGame.h"
#include "CtrPlatform.h"
#include "Io/InputEnumFunctions.h"
extern std::unordered_map<InputAction, PlatformKey> curr_key_map;
extern InputAction currently_selected_action_for_binding;
extern std::unordered_set<InputAction> key_map_conflicted;
extern Color GameMenuUI_GetKeyBindingColor(InputAction action);
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"
#include "Engine/mm7_data.h"
#include "GUI/UI/UISaveLoad.h"
#include "Io/KeyboardInputHandler.h"
#include "Io/Mouse.h"
#include "Library/Image/Pcx.h"
#include "Library/Logger/Logger.h"
#include "Library/Snapshots/SnapshotSerialization.h"
#include "Media/Audio/AudioPlayer.h"
#include "Utility/Exception.h"
#include "Utility/IndexedArray.h"
#include "Utility/MapAccess.h"
#include "Utility/String/Ascii.h"
#include "Engine/Objects/Actor.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UICharacter.h"

#include "Engine/mm7_data.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "GUI/UI/UIBooks.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UIPartyCreation.h"
#include "GUI/UI/Books/AutonotesBook.h"
#include "GUI/GUIButton.h"

// Something in the hand never gets lost at the edge of the screen.
static Recti inSight(Recti r) { r.x = std::max(0, std::min(r.x, 320 - r.w)); r.y = std::max(0, std::min(r.y, 240 - r.h)); return r; }
static constexpr int CANVAS_W = 1024, CANVAS_H = 512;
static constexpr Color WHITE(255, 255, 255), HEADER(255, 255, 155), LINE(110, 118, 102);
static constexpr Recti TOP(0, 0, 400, 240), BOTTOM(0, 0, 320, 240);

std::string *ctrHintTitle = nullptr, *ctrHintText = nullptr; // Explanations go here instead of into a window, see `CharacterUI_DrawTooltip`.
extern void CharacterUI_StatsTab_ShowHint();
extern void CharacterUI_SkillsTab_ShowHint();
extern void Inventory_ItemPopupAndAlchemy();
extern void GameUI_DrawItemInfo(Item *item);
extern bool identifyOrRepairReactionPlayed;
extern GraphicsImage * ui_character_inventory_magnification_glass;

static int width(GUIFont *font, std::string_view text) { return font->GetLineWidth(text); }

void CtrRenderer::write(GUIFont *font, std::string_view text, int x, int y, Color color, int align) {
    if (align) x -= align == 1 ? width(font, text) / 2 : width(font, text);
    font->DrawTextLine(text, color, color, {x, y});
}

void CtrRenderer::picture(GraphicsImage *image, const Recti &from, const Recti &to, Color color) {
    if (!image) return;
    if (from.w != to.w || from.h != to.h) if (CtrTexture *t = textureOf(&*image)) C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
    DrawQuad2D(image, from, to, color);
}

// Stretches the middle and keeps the border.
void CtrRenderer::slab(GraphicsImage *image, const Recti &from, const Recti &to, int border, Color color) {
    const int xs[] = {0, border, to.w - border, to.w}, ys[] = {0, border, to.h - border, to.h}, us[] = {0, border, from.w - border, from.w}, vs[] = {0, border, from.h - border, from.h};
    for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) {
        // Repeated rather than stretched, it's stone.
        const int w = us[x + 1] - us[x], h = vs[y + 1] - vs[y];
        for (int dy = ys[y]; dy < ys[y + 1]; dy += h) for (int dx = xs[x]; dx < xs[x + 1]; dx += w) {
            const int pw = std::min(w, xs[x + 1] - dx), ph = std::min(h, ys[y + 1] - dy);
            DrawQuad2D(image, Recti(from.x + us[x], from.y + vs[y], pw, ph), Recti(to.x + dx, to.y + dy, pw, ph), color);
        }
    }
}

void CtrRenderer::box(const Recti &r, Color color) {
    use({_white});
    quad(r.x, r.y, r.x + r.w, r.y + r.h, 0.5f, 0.5f, 0.5f, 0.5f, color);
}

void CtrRenderer::outline(const Recti &r, Color color) { box({r.x, r.y, r.w, 1}, color); box({r.x, r.y + r.h - 1, r.w, 1}, color); box({r.x, r.y, 1, r.h}, color); box({r.x + r.w - 1, r.y, 1, r.h}, color); }

/** An oval part of a picture with smooth ends. `u` and `v` are those of the corners of `to`. A ring of triangles, as rows of quads were four times as many vertices. */
void CtrRenderer::ellipse(const Rectf &to, float u0, float v0, float u1, float v1, Color color) {
    static constexpr int PARTS = 36;
    static const auto circle = [] { std::array<std::pair<float, float>, PARTS + 1> result; for (int i = 0; i <= PARTS; i++) result[i] = {std::cos(2 * float(M_PI) * i / PARTS), std::sin(2 * float(M_PI) * i / PARTS)}; return result; }();
    Vertex *v = allocate(PARTS * 9);
    if (!v) return;
    const float x = to.x + to.w / 2, y = to.y + to.h / 2, du = (u1 - u0) / to.w, dv = (v1 - v0) / to.h;
    // Corners lie a bit further out, so that the sides are where the oval is on average.
    const float inX = to.w / 2 * 1.002f - 0.5f, inY = to.h / 2 * 1.002f - 0.5f;
    Color clear = color; clear.a = 0;
    auto at = [&](const std::pair<float, float> &c, float rx, float ry, Color part) { const float px = x + c.first * rx, py = y + c.second * ry; return Vertex{px, py, 0, u0 + (std::clamp(px, to.x, to.x + to.w) - to.x) * du, v0 + (std::clamp(py, to.y, to.y + to.h) - to.y) * dv, part}; };
    const Vertex middle = at({0, 0}, 0, 0, color);
    Vertex a = at(circle[0], inX, inY, color), b = at(circle[0], inX + 1, inY + 1, clear);
    for (int i = 1; i <= PARTS; i++, v += 9) {
        const Vertex c = at(circle[i], inX, inY, color), d = at(circle[i], inX + 1, inY + 1, clear);
        v[0] = middle; v[1] = a; v[2] = c;
        v[3] = a; v[4] = b; v[5] = d;
        v[6] = a; v[7] = d; v[8] = c;
        a = c; b = d;
    }
}

// Parts of the game's own picture.
void CtrRenderer::fromCanvas(std::span<const CtrPanelPart> parts, Color color) {
    CTR_PROFILE("P-Leinwand");
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
    C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_Both, GPU_MODULATE);
    C3D_TexBind(0, &_canvasTexture);
    int first = _used;
    std::vector<CtrPanelPart> ovals;
    std::vector<std::pair<int, Recti>> faces;
    for (const auto &[from, to] : parts) { // A negative width mirrors it.
        if (isMm8() && from.y == 388 && from.w == 69) { for (int i = 0; i < ctrHeroes(); i++) if (from == ctrPortrait(i)) faces.push_back({i, to}); continue; }
        if (isMm6() && (from == ctrPortrait(0) || from == ctrPortrait(1) || from == ctrPortrait(2) || from == ctrPortrait(3) || from.w == 10 && from.h == 13)) { ovals.push_back({from, to}); continue; }
        quad(to.x, to.y, to.x + to.w, to.y + to.h, float(from.x) / CANVAS_W, 1 - float(from.y) / CANVAS_H, float(from.x + from.w) / CANVAS_W, 1 - float(from.y + from.h) / CANVAS_H, color);
    }
    if (_used > first && !CtrWorld::draft) C3D_DrawArrays(GPU_TRIANGLES, first, _used - first);
    if (!faces.empty()) drawFaces(faces, color);
    if (!ovals.empty()) { // Portraits of MM6 without the marble around their frames, line by line, with smooth ends.
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO);
        C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Alpha, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_Alpha, GPU_REPLACE);
        C3D_TexSetFilter(&_canvasTexture, GPU_LINEAR, GPU_LINEAR);
        first = _used;
        for (const auto &[from, to] : ovals)
            ellipse(Rectf(to.x, to.y, to.w, to.h), float(from.x) / CANVAS_W, 1 - float(from.y) / CANVAS_H, float(from.x + from.w) / CANVAS_W, 1 - float(from.y + from.h) / CANVAS_H, color);
        if (_used > first && !CtrWorld::draft) C3D_DrawArrays(GPU_TRIANGLES, first, _used - first);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    }
    _batchStart = _used;
    _batch = {};
}

// Characters of MM8. Their pictures have some stone around an oval, which would never fit to what's behind it here.
void CtrRenderer::drawFaces(std::span<const std::pair<int, Recti>> faces, Color color) {
    extern GraphicsImage *ctrFace(int i), *ctrReadyLight(int i), *game_ui_player_selection_frame;
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO);
    C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Alpha, GPU_TEXTURE0, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_Alpha, GPU_MODULATE);
    auto draw = [&](CtrTexture *t, const Rectf &to, bool round, Color c) {
        if (!t) return;
        t->lastUse = _frame;
        const float w = t == _white ? 1 : t->size.w, h = t == _white ? 1 : t->size.h;
        if (t != _white) C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
        C3D_TexBind(0, &t->tex);
        const int first = _used;
        if (!round) quad(to.x, to.y, to.x + to.w, to.y + to.h, t->u(0), t->v(0), t->u(w), t->v(h), c);
        else if (t == _white) ellipse(to, 0.5f, 0.5f, 0.5f, 0.5f, c);
        else ellipse(to, t->u(0), t->v(0), t->u(w), t->v(h), c);
        if (_used > first && !CtrWorld::draft) C3D_DrawArrays(GPU_TRIANGLES, first, _used - first);
    };
    for (const auto &[i, all] : faces) {
        const float k = all.w / 69.0f;
        const Rectf to(all.x + std::round(7 * k), all.y + std::round(k), std::round(59 * k), std::round(79 * k));
        draw(_white, {to.x - 1, to.y - 1, to.w + 2, to.h + 2}, true, Color(16, 20, 18));
        draw(textureOf(ctrFace(i)), to, true, color);
        if (pParty->hasActiveCharacter() && pParty->activeCharacterIndex() == i && !CtrPanel::aimsAtHeroes()) draw(textureOf(game_ui_player_selection_frame), {to.x - 1, to.y - 1, to.w + 2, to.h + 2}, true, color);
        if (GraphicsImage *light = ctrReadyLight(i)) draw(textureOf(light), {to.x - std::round(4 * k), to.y + std::round(62 * k), std::round(19 * k), std::round(23 * k)}, false, color);
    }
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
}

// A picture of the game without the stone behind it.
CtrTexture *CtrRenderer::cut(const char *name, const Recti &part) {
    static std::map<std::string, CtrTexture *> all;
    const std::string key = part.w ? fmt::format("{} {} {}", name, part.x, part.y) : name;
    if (const auto known = all.find(key); known != all.end()) { known->second->lastUse = _frame; return known->second; }
    try {
        GraphicsImage *source = assets->getImage_ColorKey(name);
        RgbaImage piece;
        if (part.w) { const RgbaImage &whole = source->rgba(); piece = RgbaImage::uninitialized(part.w, part.h); for (int y = 0; y < part.h; y++) for (int x = 0; x < part.w; x++) piece[y][x] = whole[part.y + y][part.x + x]; }
        const RgbaImage &from = part.w ? piece : source->rgba();
        const int w = from.width(), h = from.height();
        std::array<std::vector<uint8_t>, 3> edge;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (const Color c = from[y][x]; c.a && (x < 4 || y < 3 || x >= w - 4 || y >= h - 3)) { edge[0].push_back(c.r); edge[1].push_back(c.g); edge[2].push_back(c.b); }
        RgbaImage image = RgbaImage::solid(Color(0, 0, 0, 0), w, h);
        int stone[3] = {-1000, -1000, -1000};
        if (edge[0].size() > 40) for (int k = 0; k < 3; k++) { std::ranges::nth_element(edge[k], edge[k].begin() + edge[k].size() / 2); stone[k] = edge[k][edge[k].size() / 2]; }
        // How much another color it is, no matter how bright. The stone has no color of its own.
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            Color c = from[y][x];
            if (!c.a) continue;
            if (stone[0] >= 0) {
                const int light = (c.r + c.g + c.b) / 3, base = (stone[0] + stone[1] + stone[2]) / 3;
                const int hue = std::max({std::abs((c.r - light) - (stone[0] - base)), std::abs((c.g - light) - (stone[1] - base)), std::abs((c.b - light) - (stone[2] - base))});
                c.a = std::clamp(std::max((hue - 7) * 26, (light - base - 34) * 12), 0, 255);
            }
            image[y][x] = c;
        }
        CtrTexture *t = CtrTexture::create(image);
        if (t) { t->lastUse = _frame; all[key] = t; }
        return t;
    } catch (const std::bad_alloc &) { return nullptr; }
}

// Which pixels of the knight of MM8 are the knight, from the 14th column and the 3rd row on: at his feet and hands, he is as gray as the stone.
static constexpr uint64_t KNIGHT[] = {0x401000, 0x603000, 0x783000, 0x7ff000, 0x3fe000, 0x1fe000, 0x1fe000, 0x1fe000, 0x3fe000, 0x3fe000, 0x3fe000, 0x3fe000, 0x1fffc00, 0x7fffc00, 0xffffe00, 0xffffe00, 0xffffe00, 0x1ffffe00, 0x1fffff00, 0x1fffff00, 0x3fffc700, 0x787fc380, 0x787fc1c0, 0x787fc1c0, 0xf0ffe1c0, 0xf8ffe0c0, 0xf0ffe0c0, 0x70fff0e0, 0x73fff860, 0xf1fff870, 0xf3fff860, 0xe3fffc60, 0xc3f3fc20, 0x7f1fc00, 0x7e1fc00, 0xfc0fe00, 0x780fe00, 0xf007f00, 0x1f007f00, 0x1f003f80, 0x1f003f80, 0x1e003e00, 0x1e003e00, 0x1e003e00, 0x1e003e00, 0x3e003e00, 0x3e003e00, 0x3e003c00, 0x3e003c00, 0x3c003c00, 0x38003c00, 0x78003c00, 0xf8007f00, 0x78007f00};

// A thing alone, without the stone that it's on in its picture: that is whatever has the color of the stone or is as dark as a shadow, from the edges on. With a dark rim, so that it stands out.
CtrRenderer::Thing CtrRenderer::thing(const char *name, const Recti &part, bool inside, float scale) {
    static std::map<std::string, CtrTexture *> all;
    const std::string key = part.w ? fmt::format("{} {}", name, part.x) : name;
    CtrTexture *&known = all[key];
    if (!known) {
        std::string file = fmt::format("ding-{}-{}-{}", name, part.w ? part.x : -1, int(scale * 100 + 0.5f));
        std::ranges::replace(file, '.', '_');
        known = kept(file, [&] { return thingNow(name, part, inside, scale); });
    }
    if (!known) return {};
    known->lastUse = _frame;
    return {known, known->shape};
}

CtrTexture *CtrRenderer::thingNow(const char *name, const Recti &part, bool inside, float scale) {
    static constexpr int PAD = 3;
    const bool alone = std::string_view(name).starts_with("item"), marbled = std::string_view(name) == "border1.pcx", figure = std::string_view(name).starts_with("asi") || marbled; // Items have no stone. The spells of the figures are as dark as these.
    try {
        GraphicsImage *source = assets->getImage_ColorKey(name);
        const RgbaImage &from = source->rgba();
        const Recti r = part.w ? part : Recti({0, 0}, source->size());
        const int w = r.w + PAD * 2, h = r.h + PAD * 2;
        enum : uint8_t { THING, STONE_LIKE, OUTSIDE, EMPTY };
        std::vector<uint8_t> kind(w * h, EMPTY);
        std::vector<int> stack;
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            const Color c = from[r.y + y][r.x + x];
            if (!c.a) continue;
            if (alone) { kind[(y + PAD) * w + x + PAD] = THING; continue; }
            const int light = (c.r + c.g + c.b) / 3; // The stone is about 88, 104, 89.
            const int hue = std::max({std::abs(c.r - light + 5), std::abs(c.g - light - 10), std::abs(c.b - light + 5)});
            kind[(y + PAD) * w + x + PAD] = light < 30 || (marbled ? std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) < 42 : hue < 13 && light < 120) ? inside ? STONE_LIKE : OUTSIDE : THING;
        }
        for (int i = 0; i < w * h; i++) if (kind[i] == EMPTY) stack.push_back(i);
        if (marbled && r.x == 12) for (int y = 6; y < 12; y++) for (int x = 15; x < 22; x++) { // The stalk of the apple is gray as well.
            const Color c = from[r.y + y][r.x + x];
            if (c.r + c.g + c.b < 300) kind[(y + PAD) * w + x + PAD] = THING;
        }
        if (const std::string_view which = name; which == "asir00") { // The skull of the stone skin has the same shape, and no stone.
            GraphicsImage *shape = assets->getImage_ColorKey("asir01");
            for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) kind[(y + PAD) * w + x + PAD] = shape->rgba()[y][x].a ? THING : OUTSIDE;
        } else if (which == "asil00") {
            for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) kind[(y + PAD) * w + x + PAD] = y >= 3 && y - 3 < int(std::size(KNIGHT)) && x >= 14 && x < 50 && KNIGHT[y - 3] >> (x - 14) & 1 ? THING : OUTSIDE;
        }
        while (!stack.empty()) {
            const int at = stack.back(), x = at % w, y = at / w; stack.pop_back();
            for (const auto &[dx, dy] : {std::pair(1, 0), {-1, 0}, {0, 1}, {0, -1}}) if (x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h) if (uint8_t &next = kind[(y + dy) * w + x + dx]; next == STONE_LIKE) { next = OUTSIDE; stack.push_back((y + dy) * w + x + dx); }
        }
        auto solid = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && kind[y * w + x] < OUTSIDE; };
        if (inside && !figure) { // Dark parts between two others belong to it as well.
            std::vector<int> more;
            for (int y = PAD; y < h - PAD; y++) for (int x = PAD; x < w - PAD; x++) if (kind[y * w + x] == OUTSIDE) {
                const Color c = from[r.y + y - PAD][r.x + x - PAD];
                bool above = false, below = false, left = false, right = false;
                for (int d = 1; d <= 5; d++) { above |= solid(x, y - d); below |= solid(x, y + d); left |= solid(x - d, y); right |= solid(x + d, y); }
                if (c.r + c.g + c.b < 200 && above && below && left + right) more.push_back(y * w + x);
            }
            for (int at : more) kind[at] = THING;
        }
        std::vector<uint8_t> seen(w * h); // Without crumbs.
        for (int i = 0; i < w * h; i++) if (!seen[i] && kind[i] < OUTSIDE) {
            std::vector<int> group = {i}; seen[i] = 1;
            for (size_t k = 0; k < group.size(); k++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                const int x = group[k] % w + dx, y = group[k] / w + dy;
                if (solid(x, y) && !seen[y * w + x]) { seen[y * w + x] = 1; group.push_back(y * w + x); }
            }
            if (group.size() <= 12) for (int at : group) kind[at] = OUTSIDE;
        }
        RgbaImage image = RgbaImage::solid(Color(0, 0, 0, 0), w, h);
        int x0 = w, y0 = h, x1 = 0, y1 = 0;
        auto pixel = [&](int x, int y) { return from[r.y + y - PAD][r.x + x - PAD]; };
        auto stained = [&](int x, int y) { // At the edge, the stone shines through.
            if (alone || marbled) return false;
            bool edge = false;
            for (const auto &[dx, dy] : {std::pair(1, 0), {-1, 0}, {0, 1}, {0, -1}}) edge |= !solid(x + dx, y + dy);
            const Color c = pixel(x, y);
            const int light = (c.r + c.g + c.b) / 3;
            return edge && std::max({std::abs(c.r - light + 5), std::abs(c.g - light - 10), std::abs(c.b - light + 5)}) <= 9;
        };
        const bool painted = !alone && !figure; // Those have their own shadow on their own stone. It goes onto the new one.
        auto bright = [&](float v) { return v; };
        auto depth = [&](int x, int y) { // How dark the stone is there.
            if (x < PAD || y < PAD || x >= w - PAD || y >= h - PAD || solid(x, y)) return -1.0f;
            const Color c = pixel(x, y);
            return c.a ? std::clamp((78 - (c.r + c.g + c.b) / 3.0f) / 78, 0.0f, 1.0f) : -1.0f;
        };
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            if (solid(x, y)) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x + 1); y1 = std::max(y1, y + 1); }
            float covered = 0, shadow = 0, sum[4] = {}; // Smooth edges, and a soft shadow instead of a line around it.
            for (int dy = -3; dy <= 3; dy++) for (int dx = -3; dx <= 3; dx++) {
                const int u = x + dx, v = y + dy;
                if (!solid(u, v)) continue;
                const float far = dx * dx + dy * dy, near = std::exp(-far / 0.845f) * 0.377f;
                covered += near;
                const float below = (dx + 1) * (dx + 1) + (dy + 1) * (dy + 1);
                shadow += std::exp(-below / 3.38f) * 0.094f;
                if (std::abs(dx) < 3 && std::abs(dy) < 3 && !stained(u, v)) { const Color c = pixel(u, v); const float part = std::exp(-far / 1.28f); sum[0] += c.r * part; sum[1] += c.g * part; sum[2] += c.b * part; sum[3] += part; }
            }
            if (painted) {
                float sum = 0, parts = 0;
                for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { const float d = depth(x + dx, y + dy), part = dx || dy ? dx && dy ? 0.35f : 0.6f : 1; if (d >= 0) sum += d * part, parts += part; else if (!solid(x + dx, y + dy)) parts += part; }
                shadow = parts > 0 ? sum / parts : 0;
            } else shadow = std::min(1.0f, shadow) * (figure && !marbled ? 0.35f : 0.5f);
            const float alpha = std::clamp((covered - 0.28f) / 0.44f, 0.0f, 1.0f), dark = shadow, all = alpha + dark * (1 - alpha);
            if (all <= 0.01f) continue;
            float c[3] = {};
            if (solid(x, y) && !stained(x, y)) { const Color p = pixel(x, y); c[0] = p.r; c[1] = p.g; c[2] = p.b; }
            else if (sum[3] > 0) for (int k = 0; k < 3; k++) c[k] = sum[k] / sum[3];
            image[y][x] = Color(bright(c[0]) * alpha / all, bright(c[1]) * alpha / all, bright(c[2]) * alpha / all, all * 255);
        }
        source->dropPixels();
        if (scale < 1) { // The average of all that gets into a pixel.
            const int sw = std::ceil(w * scale), sh = std::ceil(h * scale);
            RgbaImage smaller = RgbaImage::solid(Color(0, 0, 0, 0), sw, sh);
            for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) {
                float sum[4] = {}, area = 0;
                for (int v = y / scale; v < h && v < (y + 1) / scale; v++) for (int u = x / scale; u < w && u < (x + 1) / scale; u++) {
                    const float part = (std::min(u + 1.0f, (x + 1) / scale) - std::max(float(u), x / scale)) * (std::min(v + 1.0f, (y + 1) / scale) - std::max(float(v), y / scale));
                    const Color c = image[v][u];
                    area += part; sum[0] += c.r * part * c.a; sum[1] += c.g * part * c.a; sum[2] += c.b * part * c.a; sum[3] += c.a * part;
                }
                if (sum[3] > 0) smaller[y][x] = Color(sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3], std::min(255.0f, sum[3] / area));
            }
            image = std::move(smaller);
            x0 *= scale; y0 *= scale; x1 = std::ceil(x1 * scale); y1 = std::ceil(y1 * scale);
        }
        CtrTexture *t = CtrTexture::create(image);
        if (!t || x1 <= x0) return nullptr;
        t->shape = Recti(x0, y0, x1 - x0, y1 - y0);
        return t;
    } catch (const std::bad_alloc &) { return nullptr; }
}

void CtrRenderer::drawThing(const Thing &thing, float cx, float cy, float scale, Color color) {
    if (!thing.picture) return;
    CtrTexture *t = thing.picture;
    const Recti &b = thing.shape;
    use({t});
    const auto filter = scale == 1 ? GPU_NEAREST : GPU_LINEAR;
    C3D_TexSetFilter(&t->tex, filter, filter);
    float x = cx - (b.x + b.w / 2.0f) * scale, y = cy - (b.y + b.h / 2.0f) * scale;
    if (scale == 1) x = std::round(x), y = std::round(y);
    quad(x, y, x + t->size.w * scale, y + t->size.h * scale, t->u(0), t->v(0), t->u(t->size.w), t->v(t->size.h), color);
}

// MM8: everything but the map and the characters, on the same stone.
void CtrRenderer::drawMm8Extras() {
    CTR_PROFILE("P-Extras");
    extern GraphicsImage *game_ui_minimap_compass;
    static constexpr Color DARK(16, 20, 18), BRIGHT(132, 146, 134);
    GUIFont *font = &*assets->pFontSmallnum;
    const bool game = CtrPanel::layout() != LAYOUT_TALK;
    for (int i = ctrHeroes(); i < 5; i++) { // Its shields for the free places.
        const Recti at = ctrMm8Bar(i, 0);
        DrawQuad2D(assets->getImage_ColorKey(fmt::format("ibshield{:02}", i)), Recti(0, 0, 67, 92), Recti(at.x - 1, 151, 62, 85), WHITE);
    }
    for (int i = 0; i < ctrHeroes(); i++) { // Health and spell points, below the picture.
        const Character &c = pParty->pCharacters[i];
        const Recti hp = ctrMm8Bar(i, 0), mp = ctrMm8Bar(i, 1);
        const float health = std::clamp(float(c.health) / std::max(1, c.GetMaxHealth()), 0.0f, 1.0f), mana = std::clamp(float(c.mana) / std::max(1, c.GetMaxMana()), 0.0f, 1.0f);
        for (int k = 0; k < 2; k++) {
            const Recti &r = k ? mp : hp;
            const float full = k ? mana : health;
            box({r.x - 1, r.y - 1, r.w + 2, r.h + 2}, DARK);
            box({r.x, r.y + r.h, r.w + 1, 1}, Color(110, 124, 112)); box({r.x + r.w, r.y, 1, r.h}, Color(110, 124, 112));
            if (full <= 0) continue;
            const Color c = k ? Color(70, 130, 235) : full > 0.5f ? Color(45, 190, 70) : full > 0.25f ? Color(235, 205, 50) : Color(225, 45, 35), lit(c.r + (255 - c.r) / 2, c.g + (255 - c.g) / 2, c.b + (255 - c.b) / 2);
            if (r.w > r.h) { const int w = std::max(1, int(r.w * full + 0.5f)); box({r.x, r.y, w, r.h}, c); box({r.x, r.y, w, 1}, lit); }
            else { const int h = std::max(1, int(r.h * full + 0.5f)); box({r.x, r.y + r.h - h, r.w, h}, c); box({r.x, r.y + r.h - h, 1, h}, lit); }
        }
    }
    if (!game) return;
    outline({-1, -1, 108, 118}, DARK); box({107, 0, 1, 117}, BRIGHT); box({0, 117, 108, 1}, BRIGHT);
    // The compass on the map.
    const int turned = int(floorf(pParty->_viewYaw * 0.1171875f + 0.5f));
    picture(game_ui_minimap_compass, {250 - turned, 0, 36, 9}, {41, 101, 36, 9}, WHITE);
    DrawQuad2D(assets->getImage_ColorKey("compcovr"), {30, 94});
    // Food, gold and the time, each of them in the middle.
    const Recti fields[] = {{3, 121, 76, 25}, {84, 121, 124, 25}, {213, 121, 104, 25}};
    for (const Recti &r : fields) { box(r, Color(0, 0, 0, 90)); outline(r, DARK); box({r.x + 1, r.y + r.h, r.w, 1}, BRIGHT); box({r.x + r.w, r.y + 1, 1, r.h}, BRIGHT); }
    for (int i = 0; i < 2; i++) {
        const Thing t = thing("scorebg", i ? Recti(94, 0, 48, 23) : Recti(0, 0, 46, 23));
        const std::string text = fmt::format("{}", i ? pParty->GetGold() : pParty->GetFood());
        const int gap = 7, w = font->GetLineWidth(text), all = t.shape.w + gap + w, x = fields[i].x + (fields[i].w - all) / 2;
        drawThing(t, x + t.shape.w / 2.0f, fields[i].y + fields[i].h / 2.0f);
        write(font, text, x + t.shape.w + gap + w / 2, 129, WHITE, 1);
    }
    const CivilTime time = pParty->GetPlayingTime().toCivilTime();
    write(font, fmt::format("{} {}:{:02} {}", localization->dayName(time.dayOfWeek - 1).substr(0, 3), time.hourAmPm, time.minute, localization->amPm(time.isPm)), 265, 129, WHITE, 1);
    // The skull is at the top screen, with the spells that it shows, see `ctrDrawBuffFigures`. A spell book of the game is here instead.
    static constexpr struct { const char *picture, *label; float scale; } names[] = {{"item209", "Spells", 0.56f}, {"butn1u", "Quests", 1.25f}, {"", "Map", 1}, {"butn2u", "Rest", 1.25f}, {"butn3u", "Party", 1}, {"butn4u", "Menu", 1}};
    const std::span<const CtrPanelButton> buttons = CtrPanel::buttons();
    for (size_t i = 0; i < std::min(buttons.size(), std::size(names)); i++) {
        const Recti &r = buttons[i].screen;
        const bool down = CtrPanel::pressed == int(i);
        marble(r, down ? Color(150, 135, 100) : Color(225, 225, 225));
        const int x = r.x + r.w / 2, y = r.y + 21 + down;
        if (i == 2) { if (CtrTexture *t = oval("ira-1_01", Rectf(16.5f, 17.5f, 46, 46))) { C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR); drawTexture(t, {x - 18, y - 18, 36, 36}); } }
        else drawThing(thing(names[i].picture, {}, i != 5, names[i].scale), x, y, std::max(1.0f, names[i].scale));
        write(font, names[i].label, x, r.y + r.h - 17 + down, WHITE, 1);
    }
}

// Which protections are active, as in the original: they dress the figure and the skull. Only as long as there are some.
void ctrDrawBuffFigures(int *x, int top) {
    static constexpr PartyBuff left[] = {PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_RESIST_WATER, PARTY_BUFF_RESIST_AIR, PARTY_BUFF_RESIST_EARTH, PARTY_BUFF_RESIST_MIND, PARTY_BUFF_RESIST_BODY, PARTY_BUFF_SHIELD, PARTY_BUFF_HEROISM, PARTY_BUFF_HASTE, PARTY_BUFF_IMMOLATION};
    static constexpr PartyBuff right[] = {PARTY_BUFF_STONE_SKIN, PARTY_BUFF_WIZARD_EYE, PARTY_BUFF_DETECT_LIFE, PARTY_BUFF_PROTECTION_FROM_MAGIC, PARTY_BUFF_DAY_OF_GODS, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_FEATHER_FALL};
    CtrRenderer *renderer = dynamic_cast<CtrRenderer *>(render);
    if (!renderer) return;
    // Always there, as in the game, one below the other: the name of a monster is at their left.
    *x -= 64;
    auto draw = [&](std::span<const PartyBuff> buffs, const char *name, int y) {
        const CtrRenderer::Thing t = renderer->thing(fmt::format("{}00", name).c_str());
        if (t.picture) renderer->drawTexture(t.picture, {*x - 3, y - 3, t.picture->size.w, t.picture->size.h});
        for (size_t i = 0; i < buffs.size(); i++) if (pParty->pPartyBuffs[buffs[i]].Active()) render->DrawQuad2D(assets->getImage_ColorKey(fmt::format("{}{:02}", name, i + 1)), {*x, y});
    };
    draw(right, "asir", top);
    draw(left, "asil", top + 62);
}

const char *ctrMoon = nullptr; // For the calendar.

// The whole page with all of its edges, although only its text has its own size: the edges come closer, and the paper fades into itself.
void CtrRenderer::drawMm6Page() {
    static constexpr CtrPanelPart page = {{28, 8, 380, 216}, {0, 0, 380, 216}};
    fromCanvas({&page, 1}, WHITE);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO);
    C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Alpha, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_Alpha, GPU_REPLACE);
    const int first = _used;
    auto copy = [&](int cx, int cy, int x, int y, int w, int h, int alpha) { quad(x, y, x + w, y + h, float(cx) / CANVAS_W, 1 - float(cy) / CANVAS_H, float(cx + w) / CANVAS_W, 1 - float(cy + h) / CANVAS_H, Color(255, 255, 255, alpha)); };
    static constexpr int FADE = 10, RIGHT = 366, RIGHT_FROM = 406, LOW = 206, LOW_FROM = 318;
    for (int i = 0; i < FADE; i++) copy(RIGHT_FROM + i, 8, RIGHT + i, 0, 1, 216, 255 * (i + 1) / (FADE + 1));
    copy(RIGHT_FROM + FADE, 8, RIGHT + FADE, 0, 400 - RIGHT - FADE, 216, 255);
    // Below, once more with both.
    for (int k = 0; k <= FADE; k++) {
        const int h = k < FADE ? 1 : 240 - LOW - FADE, alpha = k < FADE ? 255 * (k + 1) / (FADE + 1) : 255;
        copy(28, LOW_FROM + k, 0, LOW + k, RIGHT + FADE / 2, h, alpha);
        copy(RIGHT_FROM + FADE / 2, LOW_FROM + k, RIGHT + FADE / 2, LOW + k, 400 - RIGHT - FADE / 2, h, alpha);
    }
    if (_used > first && !CtrWorld::draft) C3D_DrawArrays(GPU_TRIANGLES, first, _used - first);
    _batchStart = _used;
    _batch = {};
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    if (ctrMoon && pGUIWindow_CurrentMenu->eWindowType == WindowType::WINDOW_CalendarBook) onScreen(_top, false, [&] { drawOval(ctrMoon, Rectf(1.5f, 1.5f, 73, 74), {288, 104}, WHITE); });
}

// The scroll of MM8 as a whole: its rolls are half as large, and between them the paper keeps its size.
void CtrRenderer::drawScroll() {
    GraphicsImage *scroll = assets->getImage_Solid("irbgrnd");
    picture(scroll, {85, 54, 326, 240}, {37, 0, 326, 240}, WHITE);
    CtrTexture *t = textureOf(scroll);
    if (!t) return;
    C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
    use({t});
    // Its upper and lower edge, fading into the paper. The mug would be cut off, so there's more of the left part instead.
    static constexpr int SPLIT = 250, TOP_ROWS = 26, LOW_ROWS = 28;
    for (int y = 0; y < TOP_ROWS; y++) {
        const Color c(255, 255, 255, y < TOP_ROWS - 8 ? 255 : (TOP_ROWS - y) * 255 / 9);
        quad(37, y, 37 + SPLIT, y + 1, t->u(85), t->v(20 + y), t->u(85 + SPLIT), t->v(21 + y), c);
        quad(37 + SPLIT, y, 363, y + 1, t->u(85 + SPLIT), t->v(20 + y), t->u(85 + SPLIT - (326 - SPLIT)), t->v(21 + y), c); // Mirrored.
    }
    for (int y = 0; y < LOW_ROWS; y++) quad(37, 240 - LOW_ROWS + y, 363, 241 - LOW_ROWS + y, t->u(85), t->v(434 + y), t->u(411), t->v(435 + y), Color(255, 255, 255, y >= 8 ? 255 : (y + 1) * 255 / 9));
    picture(scroll, {10, 0, 75, 480}, {0, 0, 37, 240}, WHITE);
    picture(scroll, {482, 0, 75, 480}, {363, 0, 37, 240}, WHITE);
}

// What's written on it comes from the canvas, where it has the same paper.
void CtrRenderer::drawMm8Page(bool map) {
    if (!map) {
        onScreen(_top, false, [&] { drawScroll(); });
        static constexpr CtrPanelPart text = {{85, 62, 326, 190}, {37, 22, 326, 190}};
        fromCanvas({&text, 1}, WHITE);
        onScreen(_top, false, [&] { // Once more, where the text would hide its end.
            CtrTexture *t = textureOf(assets->getImage_Solid("irbgrnd"));
            if (!t) return;
            use({t});
            for (int y = 0; y < 28; y++) quad(37, 212 + y, 363, 213 + y, t->u(85), t->v(434 + y), t->u(411), t->v(435 + y), WHITE);
        });
        return;
    }
    static constexpr CtrPanelPart part = {{151, 128, 264, 264}, {150, 15, 208, 208}};
    onScreen(_top, false, [&] {
        drawScroll();
        for (const Rectf &r : {Rectf(100, 23.5f, 70, 70), Rectf(120, 12, 30, 30), Rectf(120, 74, 30, 30), Rectf(87, 43.5f, 30, 30), Rectf(153, 43.5f, 30, 30)}) drawOval("irb-1", r, {int(r.x) - 41, int(r.y) + 14}, WHITE);
        const std::string name = pMapTable->pInfos[engine->_currentLoadedMapId].name;
        bool fits = true; // Every single word.
        for (size_t at = 0; at < name.size();) { const size_t end = std::min(name.find(' ', at), name.size()); fits &= width(&*assets->pFontBookTitle, name.substr(at, end - at)) < 96; at = end + 1; }
        GUIWindow::DrawTitleText(fits ? &*assets->pFontBookTitle : &*assets->pFontCreate, 0, 0, Color(120, 30, 15), name, 3, Recti(42, 145, 104, 80));
        box({part.screen.x + 1, part.screen.y + 2, part.screen.w + 2, part.screen.h + 2}, Color(60, 35, 10, 90));
        outline({part.screen.x - 2, part.screen.y - 2, part.screen.w + 4, part.screen.h + 4}, Color(120, 80, 35)); outline({part.screen.x - 1, part.screen.y - 1, part.screen.w + 2, part.screen.h + 2}, Color(50, 28, 10));
    });
    C3D_TexSetFilter(&_canvasTexture, GPU_LINEAR, GPU_LINEAR);
    fromCanvas({&part, 1}, WHITE);
}

// Only the map and its frame, which is 309 x 306 and at (75, 22), on stone.
void CtrRenderer::drawMm6Map() {
    static constexpr float SCALE = 236 / 306.0f;
    auto at = [](const Recti &r) { return Recti(79 + std::lround((r.x - 75) * SCALE), 2 + std::lround((r.y - 22) * SCALE), std::lround(r.w * SCALE), std::lround(r.h * SCALE)); };
    static constexpr Recti inside(95, 47, 268, 268), bar(87, 24, 284, 22);
    const CtrPanelPart parts[] = {{inside, at(inside)}, {bar, at(bar)}};
    C3D_TexSetFilter(&_canvasTexture, GPU_LINEAR, GPU_LINEAR);
    onScreen(_top, false, [&] { const Recti r = at({86, 22, 288, 306}); box({r.x + 3, r.y + 3, r.w, r.h}, Color(0, 0, 0, 90)); });
    fromCanvas({parts, 1}, WHITE);
    onScreen(_top, false, [&] { picture(assets->getImage_ColorKey("mapbordr"), {0, 0, 309, 306}, at({75, 22, 309, 306}), WHITE);
        // Next to the S the book would be visible.
        picture(assets->getImage_ColorKey("mapbordr"), {112, 291, 18, 11}, at({75 + 130, 22 + 291, 18, 11}), WHITE);
        picture(assets->getImage_ColorKey("mapbordr"), {180, 291, 17, 11}, at({75 + 162, 22 + 291, 17, 11}), WHITE);
    });
    fromCanvas({parts + 1, 1}, WHITE);
}

// A small copy of a part of some picture, as the whole one takes much more memory.
// Where a finished picture is, and what it was made from.
static std::pair<std::string, std::string> placeOf(const std::string &name) {
    static const std::string folder = [] { std::string result = std::string(ctrPath("bilder")); mkdir(result.c_str(), 0777); return result; }();
    static constexpr int VERSION = 1; // To be raised whenever one of them gets another look.
    return {folder + "/" + name + ".bld", fmt::format("{} {} {}", name, VERSION, pIcons_LOD->archiveSize())};
}

CtrTexture *CtrRenderer::kept(const std::string &name, const std::function<CtrTexture *()> &make) {
    const auto [file, key] = placeOf(name);
    CtrTimed timed("behalten", name);
    if (CtrTexture *known = CtrTexture::load(file, key)) return known;
    CtrTexture *made = make();
    if (made) made->save(file, key);
    return made;
}

bool ctrIsPainting(const std::string &name) {
    return name != "sprites.pcx" && name != "image.pcx" && (name.ends_with(".pcx") || name.starts_with("ctr-"));
}

static std::string wholeName(std::string name) {
    std::ranges::replace(name, '.', '_');
    return name + "-ganz";
}

CtrTexture *ctrKeptPainting(const std::string &name, const std::function<CtrTexture *()> &make) {
    return static_cast<CtrRenderer *>(render)->kept(wholeName(name), make);
}

Sizei ctrKeptSize(const std::string &name) {
    const auto [file, key] = placeOf(wholeName(name));
    return CtrTexture::sizeOf(file, key);
}

CtrTexture *CtrRenderer::reduced(const char *name, const Recti &part, int W, int H) {
    std::string file = fmt::format("{}-{}-{}-{}-{}-{}x{}", name, part.x, part.y, part.w, part.h, W, H);
    std::ranges::replace(file, '.', '_');
    return kept(file, [&] { return reducedNow(name, part, W, H); });
}

CtrTexture *CtrRenderer::reducedNow(const char *name, const Recti &part, int W, int H) {
    CtrTimed timed("klein", name);
    static std::map<std::string, int> failed; // When there's no memory, trying again on every frame would only take time.
    if (const auto at = failed.find(name); at != failed.end() && _frame - at->second < 60) return nullptr;
    try {
        struct Sum { unsigned r = 0, g = 0, b = 0, n = 0; };
        std::vector<uint16_t> small(W * H);
        std::vector<Sum> sums(W); // Of the line that's being put together.
        int line = 0, rows = 0;
        auto finish = [&] {
            for (int x = 0; x < W; x++) if (const Sum &s = sums[x]; s.n) small[line * W + x] = (s.r / s.n) >> 3 << 11 | (s.g / s.n) >> 2 << 5 | (s.b / s.n) >> 3;
            std::ranges::fill(sums, Sum());
        };
        auto add = [&](int y, std::span<const Color> pixels) {
            if (y < part.y || y >= part.y + part.h || int(pixels.size()) < part.x + part.w) return;
            rows++;
            for (; line < H; line++) {
                const int y0 = part.y + line * part.h / H, y1 = std::max(y0 + 1, part.y + (line + 1) * part.h / H);
                if (y < y0) return;
                if (y < y1) for (int x = 0; x < W; x++) {
                    const int x0 = x * part.w / W, x1 = std::max(x0 + 1, (x + 1) * part.w / W);
                    for (int u = x0; u < x1; u++) { const Color c = pixels[part.x + u]; sums[x].r += c.r; sums[x].g += c.g; sums[x].b += c.b; sums[x].n++; }
                }
                if (y < y1 - 1) return;
                finish();
                if ((part.y + (line + 1) * part.h / H) > y) { line++; return; }
            }
        };
        if (std::string_view(name).ends_with(".pcx")) { // Line by line, as all of it would need more than a megabyte.
            if (!pcx::decodeLines(pIcons_LOD->LoadCompressedTexture(name), add)) return nullptr;
        } else {
            GraphicsImage *source = assets->getIcon(name);
            const RgbaImage &from = source->rgba();
            for (int y = 0; y < int(from.height()); y++) add(y, {&from[y][0], size_t(from.width())});
            source->dropPixels();
        }
        if (rows < part.h) return nullptr;
        return CtrTexture::createPicture(small.data(), W, H);
    } catch (const std::bad_alloc &) {
        failed[name] = _frame;
        return nullptr;
    }
}

void CtrRenderer::drawLogo(const Recti &to) {
    if (isMm6() || isMm8()) { // Without the stone behind it, it fits everywhere.
        static bool tried = false;
        if (!_logo && !tried) {
            tried = true;
            if (FILE *f = fopen("romfs:/logo.bin", "rb")) {
                uint16_t size[2] = {};
                if (fread(size, 2, 2, f) == 2 && size[0] <= 512 && size[1] <= 128) try {
                    RgbaImage image = RgbaImage::uninitialized(size[0], size[1]);
                    for (int y = 0; y < size[1]; y++) if (fread(image[y].data(), 4, size[0], f) != size[0]) break;
                    _logo = CtrTexture::create(image);
                } catch (const std::bad_alloc &) { tried = false; }
                fclose(f);
            }
        }
        if (!_logo) return;
        _logo->lastUse = _frame;
        drawTexture(_logo, {to.x + (to.w - _logo->size.w) / 2, to.y + (to.h - _logo->size.h) / 2, _logo->size.w, _logo->size.h});
        return;
    }
    if (!_logo) _logo = reduced("loadsave", {16, 14, 430, 112}, 300, 78);
    if (!_logo) return;
    C3D_TexSetFilter(&_logo->tex, GPU_LINEAR, GPU_LINEAR);
    _logo->lastUse = _frame;
    outline({to.x - 2, to.y - 2, to.w + 4, to.h + 4}, Color(150, 158, 140));
    outline({to.x - 1, to.y - 1, to.w + 2, to.h + 2}, Color(40, 46, 38));
    drawTexture(_logo, to);
}

CtrTexture *CtrRenderer::oval(const char *name, const Rectf &shape) {
    static std::map<std::string, CtrTexture *> all;
    const std::string key = fmt::format("{} {} {}", name, shape.x, shape.y);
    if (const auto known = all.find(key); known != all.end()) { known->second->lastUse = _frame; return known->second; }
    const int x0 = std::floor(shape.x) - 1, y0 = std::floor(shape.y) - 1, w = std::ceil(shape.w) + 3, h = std::ceil(shape.h) + 3;
    const float cx = shape.x + shape.w / 2 - x0, cy = shape.y + shape.h / 2 - y0, rx = shape.w / 2, ry = shape.h / 2;
    try {
        RgbaImage image = RgbaImage::solid(Color(0, 0, 0, 0), w, h);
        auto line = [&](int y, std::span<const Color> from) {
            if (y -= y0; y < 0 || y >= h) return;
            for (int x = 0; x < w; x++) if (x + x0 >= 0 && x + x0 < int(from.size())) {
                const float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry, d = std::sqrt(dx * dx + dy * dy), slope = std::max(0.02f, std::sqrt(dx * dx / (rx * rx) + dy * dy / (ry * ry)) / std::max(d, 0.01f));
                Color c = from[x + x0];
                c.a = std::clamp((1 - d) / slope + 0.5f, 0.0f, 1.0f) * 255;
                image[y][x] = c;
            }
        };
        if (std::string_view(name).ends_with(".pcx")) { if (!pcx::decodeLines(pIcons_LOD->LoadCompressedTexture(name), line)) return nullptr; }
        else {
            GraphicsImage *source = assets->getImage_Solid(name); // The real one, see `AssetsManager::getIcon`.
            const RgbaImage &pixels = source->rgba();
            for (int y = 0; y < int(pixels.height()); y++) line(y, pixels[y]);
            source->dropPixels();
        }
        CtrTexture *t = CtrTexture::create(image);
        if (t) { t->lastUse = _frame; all[key] = t; }
        return t;
    } catch (const std::bad_alloc &) { return nullptr; }
}

void CtrRenderer::drawOval(const char *name, const Rectf &shape, Pointi at, Color color) {
    if (CtrTexture *t = oval(name, shape)) drawTexture(t, {at.x - 1, at.y - 1, t->size.w, t->size.h}, color);
}

// The marble of MM6, and the parts of it that only are there while playing. The map is under the second one.
CtrTexture *CtrRenderer::mm6Marble(int which) {
    static CtrTexture *all[3] = {};
    static constexpr const char *names[] = {"marmor-grund", "marmor-karte", "marmor-knoepfe"};
    CtrTexture *&known = all[which];
    if (!known) known = kept(names[which], [&]() -> CtrTexture * {
        try {
            const RgbaImage whole = ctrMarbleScreen(which > 0);
            if (!which) return CtrTexture::create(whole);
            const Recti &r = which == 1 ? mm6panel::mapTile : mm6panel::buttonTile;
            RgbaImage part = RgbaImage::uninitialized(r.w, r.h);
            for (int y = 0; y < r.h; y++) std::copy_n(whole[r.y + y].begin() + r.x, r.w, part[y].begin());
            return CtrTexture::create(part);
        } catch (const std::bad_alloc &) { return nullptr; }
    });
    if (known) known->lastUse = _frame;
    return known;
}

void CtrRenderer::drawMm6Arch(bool playing) {
    extern GraphicsImage *game_ui_minimap_compass;
    drawTexture(mm6Marble(1), mm6panel::mapTile);
    if (playing) drawTexture(mm6Marble(2), mm6panel::buttonTile);
    // 240 pixels of the strip are a full turn.
    picture(game_ui_minimap_compass, {250 - int(std::floor(pParty->_viewYaw * 0.1171875 + 0.5)), 0, mm6panel::slot.w, 9}, mm6panel::slot, WHITE);
}

// What lies on the marble while playing.
void CtrRenderer::drawMm6Extras() {
    using namespace mm6panel;
    static constexpr float xs[] = {24, 58, 92, 126.1f};
    const bool held = CtrPanel::touched;
    for (int i = 0; i < 4; i++) {
        const int x = buttonX + i * buttonStep;
        drawOval("border1.pcx", Rectf(xs[i], 257.5f + (i == 2 ? -0.4f : 0), i == 2 ? 28 : 27.3f, i == 2 ? 62.4f : 61.3f), {x, buttonY}, held && Recti(x - 1, 86, 29, 64).contains(CtrPanel::stylus) ? Color(170, 160, 140) : WHITE);
    }
    drawMm6Supplies();
    // Zoom, which the arch has a sign for on both sides.
    if (held) for (const Recti &r : {Recti(12, 18, 30, 32), Recti(95, 18, 30, 32)}) if (r.contains(CtrPanel::stylus)) { const bool in = r.x > 50; const int x = in ? 105 : 33, y = 39; box({x - 4, y, 9, 1}, Color(255, 235, 150)); if (in) box({x, y - 4, 1, 9}, Color(255, 235, 150)); }
}

void CtrRenderer::drawMm6Supplies() {
    using namespace mm6panel;
    // The pictures that are at them in the game's own panel.
    drawThing(thing("border1.pcx", {12, 206, 34, 40}, true, 0.74f), 25, 131.5f);
    drawThing(thing("border1.pcx", {120, 206, 48, 40}, true, 0.68f), 113.5f, 131.5f);
    extern std::string toCompactString(int value);
    GUIFont *font = &*assets->pFontSmallnum;
    const std::string food = toCompactString(pParty->GetFood());
    std::string gold = toCompactString(pParty->GetGold());
    const int left = std::max(20, width(font, food) + 6), right = fields.w - 3 - left;
    if (width(font, gold) > right - 3 && pParty->GetGold() < 1000000) gold = fmt::format("{}k", pParty->GetGold() / 1000);
    for (int i = 0; i < 2; i++) { // Sunk into the marble.
        const Recti r(fields.x + i * (left + 3), fields.y, i ? right : left, fields.h);
        static constexpr Color DARK(44, 40, 38), LIGHT(232, 226, 220);
        box(r, Color(24, 20, 18, 185));
        box({r.x - 1, r.y - 1, r.w + 2, 1}, DARK); box({r.x - 1, r.y, 1, r.h + 1}, DARK);
        box({r.x, r.y + r.h, r.w + 1, 1}, LIGHT); box({r.x + r.w, r.y, 1, r.h}, LIGHT);
        write(font, i ? gold : food, r.x + r.w / 2, r.y + 2, WHITE, 1);
    }
}

static constexpr const char *ctrTips[] = {
    "Hold L and touch something\nto find out more about it.",
    "Tap a portrait to choose\na character, and once more\nto open the inventory.",
    "Drag the stylus over the map\nto point at something\non the top screen.",
    "Drag an item onto a portrait\nto give it to somebody.",
    "Temples heal the party,\nand resting takes food.",
    "Save often, and not always\nin the same place.",
    "Training halls raise your level\nfor experience and gold.",
    "Teachers all over the land\nturn skills into masteries.",
    "Hirelings take a share of all\ngold, but most are worth it.",
    "Turn-based mode gives you time\nto think in a hard fight."};

void CtrRenderer::drawLoading(bool top) {
    if (top) {
        // All of the picture. What's left of the screen continues it, darker.
        copyToScreen(_top, {0, 0, 640, 480}, Rectf(40, 0, 320, 240), 400);
        const CtrPanelPart sides[] = {{{80, 0, -80, 480}, {0, 0, 40, 240}}, {{640, 0, -80, 480}, {360, 0, 40, 240}}};
        fromCanvas(sides, Color(95, 95, 95));
    } else {
        onScreen(_bottom, true, [&] {
            static unsigned number = svcGetSystemTick() / 1000;
            std::string_view tip = ctrTips[number++ % std::size(ctrTips)];
            if (isMm6()) return drawSixLoading(tip);
            return drawHallLoading(tip);
            picture(assets->getIcon("leather"), {60, 50, 320, 240}, BOTTOM, WHITE);
            drawLogo({22, 24, 276, 72});
            for (int y = 130; !tip.empty(); y += 24) {
                const size_t end = tip.find('\n');
                write(&*assets->pFontArrus, tip.substr(0, end), 160, y, WHITE, 1);
                tip = end == tip.npos ? std::string_view() : tip.substr(end + 1);
            }
        });
    }
}

// -------------------------------------------- Loading & saving --------------------------------------------

static constexpr int ROWS = 7, ROW_H = 26; // The game shows as many.

static std::span<const CtrPanelPart> savesParts() {
    static std::vector<CtrPanelPart> parts;
    parts.clear();
    if (!pGUIWindow_CurrentMenu) return parts;
    if (isMm6() || isMm8()) {
        const GUIButton *bar = nullptr;
        for (const GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
            const Recti &r = button->rect, inner(r.x + 2, r.y + 2, r.w - 4, r.h - 4);
            if (button->msg == UIMSG_SelectLoadSlot && int(button->msg_param) < ROWS) parts.push_back({inner, {9, 8 + int(button->msg_param) * ROW_H, 268, ROW_H}});
            else if (button->msg == UIMSG_SaveLoadScroll) bar = button;
            else if (button->msg == UIMSG_SaveLoadBtn) parts.push_back({inner, {30, 192, 125, 44}});
            else if (button->msg == UIMSG_Cancel) parts.push_back({inner, {165, 192, 125, 44}});
        }
        if (bar) parts.push_back({{bar->rect.x, bar->rect.y + 1, bar->rect.w, bar->rect.h - 2}, {279, 40, 32, 118}});
        for (const GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_ArrowUp || button->msg == UIMSG_DownArrow) parts.push_back({button->rect, {279, button->msg == UIMSG_ArrowUp ? 8 : 158, 32, 32}});
        return parts;
    }
    const Pointi at = pGUIWindow_CurrentMenu->frameRect.topLeft();
    const int step = current_screen_type == SCREEN_SAVEGAME ? 20 : 21;
    for (int i = 0; i < ROWS; i++) parts.push_back({{at.x + 22, at.y + 199 + i * step, 189, 16}, {9, 8 + i * ROW_H, 268, ROW_H}});
    parts.push_back({{at.x + 216, at.y + 217, 15, 105}, {279, 40, 32, 118}});
    parts.push_back({{at.x + 216, at.y + 200, 15, 15}, {279, 8, 32, 32}});
    parts.push_back({{at.x + 216, at.y + 324, 15, 15}, {279, 158, 32, 32}});
    parts.push_back({{at.x + 242, at.y + 303, 103, 37}, {30, 192, 125, 44}});
    parts.push_back({{at.x + 351, at.y + 303, 103, 37}, {165, 192, 125, 44}});
    return parts;
}

void CtrRenderer::drawMm6Saves(bool top) {
    const bool saving = current_screen_type == SCREEN_SAVEGAME;
    GUIWindow_SaveLoad *menu = saveLoadMenu();
    const std::vector<SavegameSlot> &slots = menu->slots();
    GraphicsImage *stone = assets->getIcon("leather");
    static constexpr Color GOLD(235, 200, 110), BRIGHT(150, 146, 136), DARK(16, 16, 16);
    auto inset = [&](const Recti &r) { box(r, Color(0, 0, 0, 110)); outline({r.x - 1, r.y - 1, r.w + 2, r.h + 2}, DARK); outline({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, BRIGHT); };
    if (!top) {
        DrawQuad2D(stone, Recti(60, 50, 320, 240), BOTTOM, WHITE);
        inset({8, 7, 268, ROWS * ROW_H});
        const bool held = CtrPanel::touched;
        for (int i = 0; i < ROWS; i++) {
            const int slot = menu->scrollPosition() + i, y = 7 + i * ROW_H;
            if (i) { box({8, y - 1, 268, 1}, Color(20, 20, 20)); box({8, y, 268, 1}, Color(88, 88, 88)); }
            const bool selected = menu->hasSelectedSlot() && slot == menu->selectedIndex();
            if (selected) { box({8, y + 1, 268, ROW_H - 2}, Color(235, 200, 110, 45)); outline({9, y + 1, 266, ROW_H - 2}, GOLD); }
            if (slot >= int(slots.size())) continue;
            write(&*assets->pFontSmallnum, slots[slot].fileName.empty() ? localization->str(LSTR_NEW_SAVE) : slots[slot].header.name, 18, y + 7, selected ? GOLD : WHITE);
        }
        inset({286, 41, 24, 114});
        for (int i = 0; i < 2; i++) { // The arrows are as large as they are, only what's around them is bigger.
            const Recti r(284, i ? 159 : 7, 28, 30);
            marble(r, held && r.contains(CtrPanel::stylus) ? Color(120, 108, 80) : Color(200, 200, 200));
            DrawQuad2D(assets->getIcon(i ? "ar_dn_up" : "ar_up_up"), {r.x + 6, r.y + 7});
        }
        if (int more = int(slots.size()) - ROWS; more > 0) DrawQuad2D(assets->getIcon(isMm8() ? "but_thum" : "con_x"), {290, 42 + std::min(menu->scrollPosition(), more) * 96 / more});
        if (isMm8()) {
            const char *names[] = {saving ? "bt_save" : "bt_load", "bt_cncl"};
            for (int i = 0; i < 2; i++) DrawQuad2D(assets->getImage_ColorKey(fmt::format("{}{}", names[i], held && Recti(30 + i * 135, 192, 125, 44).contains(CtrPanel::stylus) ? "h" : "u")), {39 + i * 135, 196});
            return;
        }
        for (int i = 0; i < 2; i++) drawOval("loadsave", Rectf(267 + i * 100, 297, 63, 30.3f), {61 + i * 135, 199}, held && Recti(30 + i * 135, 192, 125, 44).contains(CtrPanel::stylus) ? Color(170, 160, 140) : WHITE);
        return;
    }
    DrawQuad2D(stone, Recti(30, 50, 400, 240), TOP, WHITE);
    drawLogo({48, 2, 304, 72});
    const Recti view(14, 82, 200, 148);
    inset(view);
    GraphicsImage *plate = isMm8() ? assets->getImage_ColorKey(saving ? "bt_saveu" : "t_load_up") : assets->getIcon(saving ? "save_up" : "load_up");
    if (isMm8()) DrawQuad2D(plate, {253, 230 - int(plate->height())});
    else picture(plate, Recti({}, plate->size()), {225, 198, 164, 164 * int(plate->height()) / std::max<int>(1, plate->width())}, WHITE);
    if (!menu->hasSelectedSlot() || menu->selectedSlot().fileName.empty()) return;
    const SavegameSlot &slot = menu->selectedSlot();
    if (slot.thumbnail) {
        if (CtrTexture *t = textureOf(&*slot.thumbnail)) C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
        DrawQuad2D(slot.thumbnail.get(), Recti({}, slot.thumbnail->size()), view, WHITE);
    }
    CivilTime time = slot.header.playingTime.toCivilTime();
    const std::string lines[] = {pMapTable->pInfos[pMapTable->GetMapInfo(slot.header.locationName)].name, fmt::format("{} {}:{:02} {}", localization->dayName(time.dayOfWeek - 1), time.hourAmPm, time.minute, localization->amPm(time.isPm)),
        fmt::format("{} {}", time.day, localization->monthName(time.month - 1)), fmt::format("{}", time.year)};
    for (int i = 0; i < 4; i++) write(&*(width(&*assets->pFontArrus, lines[i]) > 168 ? assets->pFontSmallnum : assets->pFontArrus), lines[i], 226, 86 + i * 25, i ? WHITE : GOLD);
}

void CtrRenderer::drawSaves(bool top) {
    if (isMm6() || isMm8()) return drawMm6Saves(top);
    const bool saving = current_screen_type == SCREEN_SAVEGAME;
    GUIWindow_SaveLoad *menu = saveLoadMenu();
    GraphicsImage *frame = assets->getIcon("loadsave"), *leather = assets->getIcon("leather");
    const std::vector<SavegameSlot> &slots = menu->slots();
    if (!top) {
        slab(frame, {0, 0, 460, 344}, BOTTOM, 8, WHITE);
        picture(leather, {70, 60, 306, 226}, {7, 7, 306, 226}, WHITE);
        for (int i = 0; i < ROWS; i++) {
            const Recti r(10, 8 + i * ROW_H, 266, ROW_H - 2);
            const int slot = menu->scrollPosition() + i;
            const bool selected = menu->hasSelectedSlot() && slot == menu->selectedIndex();
            slab(frame, {13, 211, 191, 19}, r, 3, selected ? Color(115, 115, 115) : Color(205, 205, 205));
            if (selected) outline({r.x + 1, r.y + 1, r.w - 2, r.h - 2}, Color(190, 180, 160));
            if (slot >= int(slots.size())) continue;
            std::string name = slots[slot].fileName.empty() ? localization->str(LSTR_NEW_SAVE) : slots[slot].header.name;
            write(&*assets->pFontSmallnum, name, r.x + 10, r.y + 6, WHITE);
        }
        slab(frame, {205, 217, 19, 90}, {280, 8, 30, 180}, 3, WHITE);
        picture(frame, {207, 190, 18, 18}, {280, 8, 30, 30}, WHITE);
        picture(frame, {207, 315, 18, 18}, {280, 158, 30, 30}, WHITE);
        if (int more = int(slots.size()) - ROWS; more > 0) {
            GraphicsImage * stop = assets->getIcon(isMm8() ? "but_thum" : "con_x");
            picture(stop, {0, 0, 16, 16}, {283, 40 + std::min(menu->scrollPosition(), more) * 92 / more, 24, 24}, WHITE);
        }
        if (isMm6()) {
            DrawQuad2D(assets->getIcon("check_p"), {60, 198}); DrawQuad2D(assets->getIcon("buttesc2"), {197, 200});
            picture(assets->getIcon("ar_up_up"), {0, 0, 16, 16}, {280, 8, 30, 30}, WHITE); picture(assets->getIcon("ar_dn_up"), {0, 0, 16, 16}, {280, 158, 30, 30}, WHITE);
            return;
        }
        if (isMm8()) {
            DrawQuad2D(assets->getIcon(saving ? "bt_saveU" : "bt_loadU"), {39, 196}); DrawQuad2D(assets->getIcon("bt_cnclU"), {174, 196});
            picture(assets->getIcon("ar_up_up"), {0, 0, 17, 17}, {280, 8, 30, 30}, WHITE); picture(assets->getIcon("ar_dn_up"), {0, 0, 17, 17}, {280, 158, 30, 30}, WHITE);
            return;
        }
        DrawQuad2D(assets->getIcon(saving ? "LS_saveU" : "LS_loadU"), {40, 194});
        DrawQuad2D(assets->getIcon("x_u"), {175, 194});
        return;
    }
    drawTexture(_title, {0, -60, 400, 300}, Color(75, 75, 75));
    drawLogo({77, 6, 246, 64});
    GraphicsImage *plate = assets->getIcon(isMm8() ? saving ? "bt_sageU" : "bt_loagU" : saving ? "save_up" : "load_up");
    picture(plate, Recti({}, plate->size()), {224, 188, 166, 166 * int(plate->height()) / std::max<int>(1, plate->width())}, WHITE);
    const Recti view(14, 77, 196, 146);
    for (int i = 2; i; i--) box({view.x - i, view.y - i, view.w + 2 * i, view.h + 2 * i}, i == 2 ? Color(150, 158, 140) : Color(40, 46, 38));
    if (!menu->hasSelectedSlot() || menu->selectedSlot().fileName.empty()) { box(view, Color(10, 10, 10)); return; }
    const SavegameSlot &slot = menu->selectedSlot();
    if (slot.thumbnail) {
        if (CtrTexture *t = textureOf(&*slot.thumbnail)) C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
        DrawQuad2D(slot.thumbnail.get(), Recti({}, slot.thumbnail->size()), view, WHITE);
    }
    CivilTime time = slot.header.playingTime.toCivilTime();
    std::string place = pMapTable->pInfos[pMapTable->GetMapInfo(slot.header.locationName)].name;
    GUIFont *font = &*assets->pFontArrus;
    if (width(font, place) > 172) font = &*assets->pFontSmallnum;
    write(font, place, 222, 82, WHITE);
    const std::string day = fmt::format("{} {}:{:02} {}", localization->dayName(time.dayOfWeek - 1), time.hourAmPm, time.minute, localization->amPm(time.isPm));
    write(&*(width(&*assets->pFontArrus, day) > 170 ? assets->pFontLucida : assets->pFontArrus), day, 222, 106, WHITE);
    write(&*assets->pFontArrus, fmt::format("{} {}", time.day, localization->monthName(time.month - 1)), 222, 130, WHITE);
    write(&*assets->pFontArrus, fmt::format("{}", time.year), 222, 154, WHITE);
}

// -------------------------------------------- The character --------------------------------------------

static std::vector<CtrPanelPart> tabParts() {
    std::vector<CtrPanelPart> result;
    for (int i = 0; i < 4; i++) {
        const Recti screen(i * 80, 204, 80, 36);
        if (isMm6()) result.push_back({{22 + i * 93, 320, 64, 28}, screen});
        else if (isMm8()) result.push_back({{12 + i * 90, 341, 73, 24}, screen});
        else result.push_back({{20 + i * 90, 316, 75, 33}, screen});
    }
    return result;
}

void CtrRenderer::drawTabs(int active) {
    auto tapped = [](int i) { return CtrPanel::touched && Recti(i * 80, 204, 80, 36).contains(CtrPanel::stylus); };
    static constexpr const char *pressed[] = {"ib-cd1-d", "ib-cd2-d", "ib-cd3-d", "ib-cd4-d"};
    static constexpr int xs[] = {12, 102, 192, 282};
    if (isMm6() || isMm8()) { // Their own buttons on stone.
        static constexpr const char *mm6[] = {"buttsta", "buttski", "buttinv", "buttawa"};
        picture(assets->getIcon("leather"), {60, 254, 320, 36}, {0, 204, 320, 36}, WHITE);
        box({0, 204, 320, 1}, LINE);
        if (isMm6()) { // The game has a picture for the chosen one, the others are darker.
            for (int i = 0; i < 4; i++) {
                const int x = i * 80 + 8, y = 206;
                drawOval(fmt::format("{}{}", mm6[i], i == active ? 2 : 1).c_str(), Rectf(0.5f, 0.5f, 63, 31), {x - 1 + 1, y}, tapped(i) ? Color(115, 115, 115) : i == active ? WHITE : Color(175, 175, 175));
            }
            return;
        }
        for (int i = 0; i < 4; i++) {
            GraphicsImage *image = assets->getImage_ColorKey(isMm6() ? fmt::format("{}{}", mm6[i], i == active ? 2 : 1) : fmt::format("but{}{}", 20 + i, tapped(i) ? 'd' : i == active ? 'h' : 'u'));
            picture(image, Recti({}, image->size()), {i * 80 + (80 - int(image->width())) / 2, 204 + (37 - int(image->height())) / 2, int(image->width()), int(image->height())}, tapped(i) ? Color(130, 130, 130) : i == active ? WHITE : Color(165, 165, 165));
        }
        return;
    }
    GraphicsImage *from = ui_character_stats_background;
    for (int i = 0; i < 4; i++) {
        DrawQuad2D(from, Recti(xs[i], 306, 80, 36), Recti(i * 80, 204, 80, 36), WHITE);
        if (i == active) DrawQuad2D(assets->getIcon(pressed[i]), {i * 80, 206});
    }
}

/** @return Whether something has an explanation where the game was touched the last time. */
static bool hint(std::string *title, std::string *text) {
    title->clear(); text->clear();
    if (Pointi at = mouse->position(); at.y < 40 || at.y > 312 || at.x > 462) return false;
    ctrHintTitle = title; ctrHintText = text;
    current_character_screen_window == WindowType::WINDOW_CharacterWindow_Skills ? CharacterUI_SkillsTab_ShowHint() : CharacterUI_StatsTab_ShowHint();
    ctrHintTitle = ctrHintText = nullptr;
    return !title->empty();
}

static std::span<const CtrPanelPart> statsParts() { // The lines of the game, see `stat_string_coord`.
    static const std::vector<CtrPanelPart> parts = [] {
        static constexpr int left[] = {0x39, 0x4A, 0x5B, 0x6C, 0x7D, 0x8E, 0x9F}, right[] = {0x7E, 0x8F, 0xA0, 0xB1, 0xCA, 0xDD, 0xF0, 0x103, 0x116, 0x129};
        std::vector<CtrPanelPart> result = tabParts();
        for (int i = 0; i < 7; i++) result.push_back({{0x1A, left[i] + 4, 0xDC, 10}, {0, 1 + i * 29, 168, 29}});
        for (int i = 0; i < 10; i++) result.push_back({{0x111, right[i] + 4, 0xBA, 10}, {169, 1 + i * 19 + (i > 3 ? 9 : 0), 151, 19}});
        return result;
    }();
    return parts;
}

static Attribute resistanceOf(DamageType type) {
    return type == DAMAGE_FIRE ? ATTRIBUTE_RESIST_FIRE : type == DAMAGE_AIR ? ATTRIBUTE_RESIST_AIR : type == DAMAGE_WATER ? ATTRIBUTE_RESIST_WATER : type == DAMAGE_EARTH ? ATTRIBUTE_RESIST_EARTH : type == DAMAGE_MIND ? ATTRIBUTE_RESIST_MIND : ATTRIBUTE_RESIST_BODY;
}

void CtrRenderer::drawStats(bool top) {
    Character &c = pParty->activeCharacter();
    GraphicsImage * leather = assets->getIcon("leather");
    auto str = [](LstrId id) { return localization->str(id); };
    auto valueColor = [](int current, int max) { return UI_GetHealthManaAndOtherQualitiesStringColor(current, max); };
    std::string title, text;
    const bool explained = hint(&title, &text);
    if (!top) {
        picture(leather, {60, 50, 320, 204}, {0, 0, 320, 204}, WHITE);
        GUIFont *font = &*assets->pFontLucida;
        // The part behind the slash is always white, like in the game.
        auto line = [&](const std::string &name, int current, int max, int x, int right, int y, bool immune = false) {
            if (explained && name == title) box({x - 4, y - 3, right - x + 8, 19}, Color(74, 70, 52));
            write(font, name, x, y, WHITE);
            if (immune) { write(font, str(LSTR_IMMUNE), right, y, valueColor(current, max), 2); return; }
            std::string rest = fmt::format(" / {}", max);
            write(font, rest, right, y, WHITE, 2);
            write(font, fmt::format("{}", current), right - width(font, rest), y, valueColor(current, max), 2);
        };
        box({168, 2, 1, 200}, LINE);
        box({172, 82, 146, 1}, LINE);
        const std::tuple<LstrId, int, int> attributes[] = {{LSTR_MIGHT, c.GetActualMight(), c.GetBaseMight()}, {LSTR_INTELLECT, c.GetActualIntelligence(), c.GetBaseIntelligence()},
            {LSTR_PERSONALITY, c.GetActualPersonality(), c.GetBasePersonality()}, {LSTR_ENDURANCE, c.GetActualEndurance(), c.GetBaseEndurance()}, {LSTR_ACCURACY, c.GetActualAccuracy(), c.GetBaseAccuracy()},
            {LSTR_SPEED, c.GetActualSpeed(), c.GetBaseSpeed()}, {LSTR_LUCK, c.GetActualLuck(), c.GetBaseLuck()}};
        for (int i = 0; i < 7; i++) line(str(std::get<0>(attributes[i])), std::get<1>(attributes[i]), std::get<2>(attributes[i]), 7, 162, 7 + i * 29);
        const std::pair<LstrId, std::string> fight[] = {{LSTR_ATTACK, fmt::format("{:+}", c.GetActualAttack(false))}, {LSTR_DAMAGE, c.GetMeleeDamageString()}, {LSTR_SHOOT, fmt::format("{:+}", c.GetRangedAttack())}, {LSTR_DAMAGE, c.GetRangedDamageString()}};
        const LstrId fightTitles[] = {LSTR_ATTACK_BONUS, LSTR_ATTACK_DAMAGE, LSTR_SHOOT_BONUS, LSTR_SHOOT_DAMAGE};
        for (int i = 0; i < 4; i++) {
            if (explained && title == str(fightTitles[i])) box({171, i * 19, 148, 19}, Color(74, 70, 52));
            write(font, str(fight[i].first), 175, 3 + i * 19, WHITE);
            write(font, fight[i].second, 315, 3 + i * 19, WHITE, 2);
        }
        if (isMm6()) {
            const std::pair<LstrId, Attribute> all[] = {{LSTR_FIRE, ATTRIBUTE_RESIST_FIRE}, {LSTR_ELECTRICITY, ATTRIBUTE_RESIST_AIR}, {LSTR_COLD, ATTRIBUTE_RESIST_WATER}, {LSTR_POISON, ATTRIBUTE_RESIST_BODY}, {LSTR_MAGIC, ATTRIBUTE_RESIST_MIND}};
            for (int i = 0; i < 5; i++) line(str(all[i].first), c.GetActualResistance(all[i].second), c.GetBaseResistance(all[i].second), 175, 315, 88 + i * 19);
            drawTabs(0);
            return;
        }
        const std::pair<LstrId, DamageType> resistances[] = {{LSTR_FIRE, DAMAGE_FIRE}, {LSTR_AIR, DAMAGE_AIR}, {LSTR_WATER, DAMAGE_WATER}, {LSTR_EARTH, DAMAGE_EARTH}, {LSTR_MIND, DAMAGE_MIND}, {LSTR_BODY, DAMAGE_BODY}};
        for (int i = 0; i < 6; i++) {
            Attribute resistance = resistanceOf(resistances[i].second);
            line(str(resistances[i].first), c.GetActualResistance(resistance), c.GetBaseResistance(resistance), 175, 315, 88 + i * 19, (resistances[i].second == DAMAGE_MIND || resistances[i].second == DAMAGE_BODY) && (isMm8() ? c.GetBaseResistance(resistance) == MM8_IMMUNE_RESISTANCE : c.classType == CLASS_LICH));
        }
        drawTabs(0);
        return;
    }
    picture(leather, {30, 50, 400, 240}, TOP, WHITE);
    GUIFont *font = &*assets->pFontArrus;
    write(font, fmt::format("{}: {}", str(LSTR_SKILL_POINTS), c.uSkillPoints), 384, 4, c.uSkillPoints ? Color(0, 255, 0) : WHITE, 2);
    if (explained) {
        write(font, title, 16, 4, HEADER);
        GUIWindow::DrawText(&*assets->pFontSmallnum, {0, 0}, WHITE, text, Recti(16, 40, 372, 196));
        return;
    }
    std::string name = NameAndTitle(c.name, c.classType);
    const int space = 384 - 16 - 10 - width(font, fmt::format("{}: {}", str(LSTR_SKILL_POINTS), c.uSkillPoints));
    GUIFont *nameFont = width(font, name) <= space ? font : width(&*assets->pFontLucida, name) <= space ? &*assets->pFontLucida : &*assets->pFontSmallnum;
    if (width(nameFont, name) > space) name = c.name;
    write(nameFont, name, 16, nameFont == &*assets->pFontSmallnum ? 7 : 4, HEADER);
    int y = 36;
    auto line = [&](LstrId id, int current, int max) {
        write(font, str(id), 60, y, WHITE);
        std::string rest = fmt::format(" / {}", max);
        write(font, rest, 340, y, WHITE, 2);
        write(font, fmt::format("{}", current), 340 - width(font, rest), y, valueColor(current, max), 2);
        y += 23;
    };
    auto gap = [&] { box({60, y + 2, 281, 1}, LINE); y += 9; };
    line(LSTR_LEVEL, c.GetActualLevel(), c.GetBaseLevel());
    write(font, str(LSTR_EXPERIENCE), 60, y, WHITE); write(font, fmt::format("{}", c.experience), 340, y, c.GetExperienceDisplayColor(), 2); y += 23;
    line(LSTR_AGE, c.GetActualAge(), c.GetBaseAge());
    gap();
    line(LSTR_HIT_POINTS, c.health, c.GetMaxHealth());
    line(LSTR_SPELL_POINTS, c.mana, c.GetMaxMana());
    line(LSTR_ARMOR_CLASS, c.GetActualAC(), c.GetBaseAC());
    gap();
    const Condition condition = c.GetMajorConditionIdx();
    write(font, str(LSTR_CONDITION), 60, y, WHITE); write(font, localization->characterConditionName(condition), 340, y, GetConditionDrawColor(condition), 2); y += 23;
    write(font, str(LSTR_QUICK_SPELL), 60, y, WHITE); write(font, c.uQuickSpell != SPELL_NONE ? pSpellStats->pInfos[c.uQuickSpell].pShortName : std::string(str(LSTR_NONE)), 340, y, WHITE, 2);
}

std::vector<Skill> tabMagicSkills(), tabMiscSkills(); // See UICharacter.cpp.

// Skills: the first touch explains one, the next one raises it.
struct SkillRow { Skill skill; LstrId title; bool header; Recti canvas, screen; };

static const std::vector<SkillRow> &skillRows() {
    static std::vector<SkillRow> rows;
    rows.clear();
    if (!pGUIWindow_CurrentMenu) return rows;
    auto column = [&](int x, auto first, LstrId firstTitle, auto second, LstrId secondTitle) {
        const size_t start = rows.size();
        auto group = [&](const auto &skills, LstrId title) {
            rows.push_back({SKILL_INVALID, title, true});
            const size_t before = rows.size();
            for (Skill skill : skills) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
                if (button->msg == UIMSG_SkillUp && button->msg_param == std::to_underlying(skill)) rows.push_back({skill, title, false, button->rect});
            if (rows.size() == before) rows.push_back({SKILL_INVALID, LSTR_NONE, false});
        };
        group(first, firstTitle);
        group(second, secondTitle);
        const int count = rows.size() - start;
        {
            const int h = std::min(17, (isMm6() ? 184 : 186) / count);
            int y = 8;
            for (size_t i = start; i < rows.size(); i++) {
                if (i > start && rows[i].header) y += std::clamp(184 - count * h, 0, 5);
                rows[i].screen = {x == 1 ? 8 : 166, y, 146, h};
                y += h;
            }
            return;
        }
        const int h = std::min(21, 200 / count);
        int y = 2;
        for (size_t i = start; i < rows.size(); i++) {
            if (i > start && rows[i].header) y += std::clamp(200 - count * h, 0, 8);
            rows[i].screen = {x, y, 158, h};
            y += h;
        }
    };
    column(1, allWeaponSkills(), LSTR_WEAPONS, tabMagicSkills(), LSTR_MAGIC);
    column(161, allArmorSkills(), LSTR_ARMOR, tabMiscSkills(), LSTR_MISC);
    return rows;
}

static std::span<const CtrPanelPart> skillParts() {
    static std::vector<CtrPanelPart> parts;
    parts = tabParts();
    for (const SkillRow &row : skillRows()) if (row.skill != SKILL_INVALID)
        parts.push_back({{row.canvas.x + 2, row.canvas.y + 2, row.canvas.w - 4, row.canvas.h - 4}, row.screen});
    return parts;
}

/** @return Whether this is a skill that hasn't been chosen before. */
bool ctrNewSkill(Pointi at, Pointi before) {
    for (const SkillRow &row : skillRows()) if (row.skill != SKILL_INVALID && row.canvas.contains(at)) return !row.canvas.contains(before);
    return false;
}

void CtrRenderer::drawSkills(bool top) {
    Character &c = pParty->activeCharacter();
    GraphicsImage * leather = assets->getIcon("leather");
    const Pointi pointer = mouse->position();
    auto canRaise = [&](Skill skill) { const int level = c.getSkillValue(skill).level(); return c.uSkillPoints > level && skills_max_level[skill] > level && skills_max_level[skill] != 1; };
    static constexpr Color BLUE(0, 175, 255);
    if (!top) {
        picture(leather, {60, 50, 320, 204}, {0, 0, 320, 204}, WHITE);
        box({160, 2, 1, 200}, LINE);
        for (const SkillRow &row : skillRows()) {
            const Recti &r = row.screen;
            const int y = r.y + (r.h - 17) / 2;
            if (row.header || row.skill == SKILL_INVALID) { write(&*(row.header ? assets->pFontArrus : assets->pFontLucida), localization->str(row.title), r.x + (row.header ? 3 : 9), y, row.header ? HEADER : WHITE); continue; }
            if (row.canvas.contains(pointer)) { box({r.x + 2, r.y, r.w - 4, r.h}, Color(60, 57, 45)); outline({r.x + 2, r.y, r.w - 4, r.h}, Color(200, 195, 170)); }
            const CombinedSkillValue value = c.getSkillValue(row.skill);
            const Color color = canRaise(row.skill) ? BLUE : WHITE;
            GUIFont *font = &*assets->pFontLucida;
            write(font, characterSkillName(c, row.skill), r.x + 6, y, color);
            write(font, skills_max_level[row.skill] == 1 ? "-" : fmt::format("{}", value.level()), r.x + r.w - 4, y, color, 2);
        }
        drawTabs(1);
        return;
    }
    picture(leather, {30, 50, 400, 240}, TOP, WHITE);
    GUIFont *font = &*assets->pFontArrus;
    write(font, fmt::format("{}: {}", localization->str(LSTR_SKILL_POINTS), c.uSkillPoints), 384, 4, c.uSkillPoints ? Color(0, 255, 0) : WHITE, 2);
    for (const SkillRow &row : skillRows()) if (row.skill != SKILL_INVALID && row.canvas.contains(pointer)) {
        const CombinedSkillValue value = c.getSkillValue(row.skill);
        write(font, characterSkillName(c, row.skill), 16, 4, HEADER);
        write(&*assets->pFontLucida, value.mastery() == MASTERY_NONE || value.mastery() == MASTERY_NOVICE ? fmt::format("{} {}", localization->str(LSTR_LEVEL), value.level()) : fmt::format("{} {}, {}", localization->str(LSTR_LEVEL), value.level(), localization->masteryName(value.mastery())), 16, 26, WHITE);
        std::string title, text;
        hint(&title, &text);
        GUIWindow::DrawText(&*assets->pFontSmallnum, {0, 0}, WHITE, text, Recti(16, 50, 372, 168));
        if (canRaise(row.skill)) write(font, fmt::format("Tap again to raise it to {}", value.level() + 1), 16, 218, BLUE);
        else if (skills_max_level[row.skill] > value.level() && skills_max_level[row.skill] != 1) write(font, fmt::format("The next level takes {} points", value.level() + 1), 16, 218, WHITE);
        return;
    }
    write(font, c.name, 16, 4, HEADER);
    GUIWindow::DrawText(&*assets->pFontSmallnum, {0, 0}, WHITE, isMm6() ? std::string("Tap a skill to read about it, and once more to raise it. Skill points are awarded whenever your character trains for a new level.") : std::string(localization->skillPointsDescription()), Recti(16, 50, 372, 180));
}

// The inventory: everything that can be done with an item is on the bottom screen.
static std::span<const CtrPanelPart> inventoryParts() {
    static std::vector<CtrPanelPart> parts;
    const bool casting = current_screen_type == SCREEN_CASTING; // A spell for an item. There are no tabs then.
    if (casting) parts.clear();
    else parts = tabParts();
    for (int i = 0, n = ctrHeroes(), w = 224 / n; i < n; i++) parts.push_back({ctrPortrait(i), {i * w + (w - 44) / 2, 146, 44, 58}});
    parts.push_back({Recti(inventoryGridOrigin(), Sizei(448, 288)), {0, 0, 224, 144}});
    parts.push_back({isMm8() ? Recti(472, 28, 154, 338) : isMm6() ? Recti(481, 8, 156, 342) : Recti(477, 8, 156, 342), {227, 0, 93, 204}});
    if (ringscreenactive()) parts.push_back({{475, 449, 20, 10}, {288, 172, 32, 32}}); // Back to the figure.
    if (casting && pBtn_ExitCancel) { const Recti &r = pBtn_ExitCancel->rect; parts.push_back({{r.x + 8, r.y + 8, r.w - 16, r.h - 16}, {100, 206, 120, 34}}); }
    return parts;
}

void CtrRenderer::drawInventory(bool top) {
    extern Item **ctrHintItem; extern bool ctrItemPage;
    Item *item = pParty->pPickedItem.itemId != ITEM_NULL ? &pParty->pPickedItem : nullptr;
    GraphicsImage * leather = assets->getIcon("leather");
    if (!top) {
        if (current_screen_type == SCREEN_CASTING) { // It needs an item, nothing else.
            const Recti r(100, 207, 120, 30);
            picture(leather, {60, 254, 320, 36}, {0, 204, 320, 36}, WHITE);
            marble(r, CtrPanel::touched && r.contains(CtrPanel::stylus) ? Color(150, 150, 150) : Color(210, 210, 210));
            write(&*assets->pFontCreate, localization->str(LSTR_CANCEL), 160, r.y + 7, WHITE, 1);
        } else drawTabs(2);
        box({0, 144, 224, 60}, Color(35, 40, 33));
        picture(leather, {60, 50, 224, 58}, {0, 146, 224, 58}, WHITE);
        for (const Recti &r : {Recti(224, 0, 1, 204), Recti(225, 0, 2, 204), Recti(0, 144, 225, 2)}) box(r, r.w == 1 ? Color(35, 40, 33) : Color(120, 128, 112));
        return;
    }
    picture(leather, {30, 50, 400, 240}, TOP, WHITE);
    if (!item) { ctrHintItem = &item; Inventory_ItemPopupAndAlchemy(); ctrHintItem = nullptr; }
    if (item) {
        static const Item *last = nullptr; static ItemId lastId = ITEM_NULL;
        identifyOrRepairReactionPlayed = item == last && item->itemId == lastId; // Says something about it only once.
        last = item; lastId = item->itemId;
        ctrItemPage = true;
        GameUI_DrawItemInfo(item);
        ctrItemPage = false;
        return;
    }
    Character &c = pParty->activeCharacter();
    write(&*assets->pFontArrus, NameAndTitle(c.name, c.classType), 200, 8, HEADER, 1);
    GUIWindow::DrawText(&*assets->pFontSmallnum, {0, 0}, WHITE, current_screen_type == SCREEN_CASTING ? "Touch the item that the spell is for.\n\nTap a portrait for somebody else's items." : "Drag an item onto the figure to put it on, or onto a portrait to give it to somebody.\n\nHold L and touch an item to only look at it.", Recti(40, 60, 330, 160));
}

// The title: the painting is on the top screen, and the sword with the buttons on the bottom one.
static constexpr CtrPanelPart titleParts[] = {{{497, 176, 80, 30}, {112, 20, 98, 50}}, {{497, 231, 80, 30}, {112, 75, 98, 50}}, {{497, 286, 80, 30}, {112, 130, 98, 50}}, {{497, 341, 80, 30}, {112, 185, 98, 50}}};

// MM6 has its buttons painted into the title, MM8 has pictures of them.
static std::span<const CtrPanelPart> paintedTitleParts() {
    static constexpr CtrPanelPart mm6[] = {{{494, 14, 110, 34}, {92, 6, 136, 48}}, {{494, 76, 110, 34}, {92, 64, 136, 48}}, {{494, 138, 110, 34}, {92, 122, 136, 48}}, {{494, 200, 110, 34}, {92, 180, 136, 48}}};
    static constexpr CtrPanelPart mm8[] = {{{520, 207, 96, 24}, {86, 4, 148, 56}}, {{520, 245, 96, 24}, {86, 62, 148, 56}}, {{520, 283, 96, 24}, {86, 120, 148, 56}}, {{520, 321, 96, 24}, {86, 178, 148, 56}}};
    if (isMm6()) return mm6;
    return mm8;
}

// The painting of MM6 goes on from the upper screen to the lower one, line by line. That of MM8 is too wide for this because of its name.
static constexpr Recti MM6_TOP(9, 0, 400, 240), MM6_BOTTOM(49, 240, 320, 240);

void CtrRenderer::drawLowerTitle(Color color) {
    static CtrTexture *lower = nullptr;
    if (!lower) lower = isMm6() ? reduced("mm6title.pcx", MM6_BOTTOM, 320, 240) : reduced("loading01.pcx", {0, 0, 640, 480}, 320, 240);
    if (!lower) return;
    lower->lastUse = _frame;
    drawTexture(lower, BOTTOM, color);
}

void CtrRenderer::drawPaintedTitle(bool top) {
    if (!_menuTop) _menuTop = reduced("mm6title.pcx", isMm6() ? MM6_TOP : Recti(0, 0, 640, 384), 400, 240);
    if (_menuTop) _menuTop->lastUse = _frame;
    if (top) { drawTexture(_menuTop, TOP); return; }
    drawLowerTitle(isMm6() ? Color(150, 150, 150) : Color(185, 185, 185));
    const std::span<const CtrPanelPart> parts = paintedTitleParts();
    const bool held = CtrPanel::touched;
    auto isPressed = [&](int i) { return held && parts[i].screen.contains(CtrPanel::stylus) || CtrPanel::chosen == i + 2; };
    if (isMm6()) {
        if (!_menu) _menu = kept("knoepfe", []() -> CtrTexture * { try { // Ovals of 131x44, 62 lines apart.
            RgbaImage image = RgbaImage::solid(Color(0, 0, 0, 0), 136, 192);
            if (!pcx::decodeLines(pIcons_LOD->LoadCompressedTexture("title.pcx"), [&](int y, std::span<const Color> line) {
                for (int i = 0; i < 4; i++) if (const int row = y - (7 + 62 * i); row >= 0 && row < 48 && line.size() >= 620) for (int x = 0; x < 136; x++) {
                    const float dx = (x + 481 - 549.3f) / 66, dy = (row - 24) / 22.5f, edge = 1 - std::sqrt(dx * dx + dy * dy);
                    Color c = line[481 + x];
                    c.a = std::clamp(edge * 22 + 0.5f, 0.0f, 1.0f) * 255;
                    image[i * 48 + row][x] = c;
                }
            })) return nullptr;
            return CtrTexture::create(image);
        } catch (const std::bad_alloc &) { return nullptr; } });
        if (_menu) {
            _menu->lastUse = _frame;
            use({_menu});
            for (int i = 0; i < 4; i++) { const Recti &r = parts[i].screen; quad(r.x, r.y, r.x + 136, r.y + 48, _menu->u(0), _menu->v(i * 48), _menu->u(136), _menu->v(i * 48 + 48), isPressed(i) ? Color(255, 255, 255) : Color(215, 215, 215)); }
        }
    } else {
        static constexpr const char *names[] = {"t_new", "t_load", "t_cred", "t_quit"};
        for (int i = 0; i < 4; i++) {
            GraphicsImage *image = assets->getImage_ColorKey(fmt::format("{}_{}", names[i], isPressed(i) ? "ht" : "up"));
            const Recti &r = parts[i].screen; // As large as it is, so it stays sharp. Only the space around it can be touched, too.
            DrawQuad2D(image, {r.x + (r.w - int(image->width())) / 2, r.y + (r.h - int(image->height())) / 2});
        }
    }
    for (int i = 0; i < 2; i++) {
        const Recti &r = ctrTitleButtons[i].screen;
        marble(r, CtrPanel::pressed == i || CtrPanel::chosen == i ? Color(255, 255, 255) : Color(200, 200, 200));
        if (!i) { CtrTexture *t = swapIcon(); t->lastUse = _frame; drawTexture(t, {r.x + (r.w - t->size.w) / 2, r.y + (r.h - t->size.h) / 2, t->size.w, t->size.h}); }
        else write(&*assets->pFontArrus, "?", r.x + r.w / 2, r.y + (r.h - int(assets->pFontArrus->GetHeight())) / 2, WHITE, 1);
    }
    write(&*assets->pFontSmallnum, "World", 5, 172, WHITE); // Two lines, as the buttons begin right of it.
    write(&*assets->pFontSmallnum, CtrPanel::mode ? "below" : "on top", 5, 184, WHITE);
}

void CtrRenderer::drawTitleMenu(bool top) {
    if (isMm6() || isMm8()) return drawPaintedTitle(top);
    if (!_menuTop) _menuTop = reduced("mm6title.pcx", {0, 0, 640, 384}, 400, 240);
    if (top) { drawTexture(_menuTop, TOP); if (_menuTop) _menuTop->lastUse = _frame; return; }
    if (!_menu) {
        // The game has the same painting with and without the sword, so what differs is the sword.
        GraphicsImage *with = assets->getIcon("title.pcx"), *without = assets->getIcon("mm6title.pcx");
        const RgbaImage &a = with->rgba(), &b = without->rgba();
        if (a.width() < 640 || b.width() < 640 || a.height() < 480 || b.height() < 480) return;
        constexpr int W = 320, H = 240, X = 374, Y = 144, KNOWN = 266; // The painting ends right of that, but the sword is symmetrical.
        std::vector<uint8_t> mask(W * H), other(W * H);
        for (int y = 0; y < H; y++) for (int x = 55; x < KNOWN; x++) {
            const Color p = a[Y + y][X + x], q = b[Y + y][X + x];
            mask[y * W + x] = std::abs(p.r - q.r) + std::abs(p.g - q.g) + std::abs(p.b - q.b) > 78 ? 255 : 0;
        }
        auto spread = [&](int radius, bool grow) { // Across, then down.
            for (int pass = 0; pass < 2; pass++) {
                for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                    int v = grow ? 0 : 255;
                    for (int d = -radius; d <= radius; d++) {
                        const int u = std::clamp(pass ? y + d : x + d, 0, (pass ? H : W) - 1), m = pass ? mask[u * W + x] : mask[y * W + u];
                        v = grow ? std::max(v, m) : std::min(v, m);
                    }
                    other[y * W + x] = v;
                }
                std::swap(mask, other);
            }
        };
        auto soften = [&](std::vector<uint8_t> &m, int radius) {
            for (int pass = 0; pass < 2; pass++) {
                const int step = pass ? W : 1, n = pass ? H : W;
                for (int line = 0; line < (pass ? W : H); line++) {
                    const uint8_t *from = &m[pass ? line : line * W];
                    int sum = 0;
                    for (int d = -radius; d <= radius; d++) sum += from[std::clamp(d, 0, n - 1) * step];
                    for (int i = 0; i < n; i++) {
                        other[(pass ? line : line * W) + i * step] = sum / (2 * radius + 1);
                        sum += from[std::min(i + radius + 1, n - 1) * step] - from[std::max(i - radius, 0) * step];
                    }
                }
                std::swap(m, other);
            }
        };
        spread(2, true); spread(2, false); spread(1, false);
        for (int y = 0; y < H; y++) for (int x = KNOWN; x < W; x++) mask[y * W + x] = mask[y * W + W - 1 - x + 0];
        std::vector<uint8_t> shadow(W * H);
        for (int y = 5; y < H; y++) for (int x = 4; x < W; x++) shadow[y * W + x] = mask[(y - 5) * W + x - 4];
        soften(shadow, 4); soften(shadow, 4);
        soften(mask, 1);
        std::vector<uint16_t> pixels(W * H);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            const float edge = std::max(std::abs(x - W / 2) / (W / 2.0f), std::abs(y - H / 2) / (H / 2.0f)), dark = edge < 0.7f ? 1 : 1 - 0.7f * std::pow((edge - 0.7f) / 0.3f, 1.5f);
            const float ends = std::min({1.0f, y / 16.0f, (H - 1 - y) / 14.0f}), m = mask[y * W + x] / 255.0f * ends, light = 0.55f * dark * (1 - 0.7f * shadow[y * W + x] / 255.0f);
            const Color back = b[168 + y][320 + x], sword = a[Y + y][X + (x < KNOWN ? x : W - 1 - x)];
            auto mix = [&](int s, int g) { return int(s * m + g * light * (1 - m)); };
            pixels[y * W + x] = mix(sword.r, back.r) >> 3 << 11 | mix(sword.g, back.g) >> 2 << 5 | mix(sword.b, back.b) >> 3;
        }
        // Two more buttons, from the ends of an empty one: swap the screens, and explain the controls.
        for (int side = 0; side < 2; side++) for (int y = 0; y < 37; y++) for (int x = 0; x < 44; x++) {
            const bool inner = y > 8 && y < 29;
            const Color p = a[223 + y][492 + (x < 5 ? x : x >= 39 ? 90 - 44 + x : inner ? 6 + x % 5 : 6 + x)];
            pixels[(197 + y) * W + (side ? 270 : 6) + x] = p.r >> 3 << 11 | p.g >> 2 << 5 | p.b >> 3;
        }
        for (int y = 0; y < 17; y++) for (int x = 0; x < 9; x++) { // The I of EXIT.
            const int bright = std::clamp((int(a[344 + y][540 + x].r) - 70) * 2, 0, 255);
            if (bright > 100) pixels[(207 + y) * W + 270 + 18 + x] = bright >> 3 << 11 | bright >> 2 << 5 | 31;
        }
        auto dot = [&](int x, int y) { pixels[(197 + y) * W + 6 + x] = 0xFFFF; };
        for (int x = 11; x < 33; x++) for (int k = 0; k < 2; k++) { dot(x, 13 + k); dot(x, 23 + k); }
        for (int k = 0; k < 6; k++) for (int d = -k; d <= k; d++) { dot(34 - k, 13 + d + (d > 0)); dot(10 + k, 23 + d + (d > 0)); }
        _menu = CtrTexture::createPicture(pixels.data(), W, H);
        with->dropPixels(); without->dropPixels();
    }
    if (!_menu) return;
    _menu->lastUse = _frame;
    drawTexture(_menu, BOTTOM);
    if (CtrPanel::touched) {
        static constexpr const char *lit[] = {"title_new", "title_load", "title_cred", "title_exit"};
        for (int i = 0; i < 4; i++) if (titleParts[i].screen.contains(CtrPanel::stylus)) DrawQuad2D(assets->getIcon(lit[i]), {495 - 374, 172 + i * 55 - 144});
        if (CtrPanel::pressed >= 0 && CtrPanel::pressed < 2) outline(ctrTitleButtons[CtrPanel::pressed].screen, WHITE);
    }
    write(&*assets->pFontSmallnum, CtrPanel::mode ? "World below" : "World on top", 4, 180, WHITE);
}

// -------------------------------------------- Chests & shops --------------------------------------------

std::string *ctrSideText = nullptr, ctrStatusText;
static std::string sideText;
static CtrPanelPart goods() { return {ctrGoodsArea(), {0, 0, 272, 204}}; }

/** @return What's under the stylus, or was the last time. */
static Item *touchedItem() {
    extern Item **ctrHintItem; extern void ShowPopupShopItem();
    const Pointi at = mouse->position();
    if (!goods().canvas.contains(at)) return nullptr;
    Item *item = nullptr;
    if (current_screen_type == SCREEN_CHEST) {
        if (InventoryEntry entry = vChests[pGUIWindow_CurrentChest->chestId()].inventory.entry(mapToInventoryGrid(at, chestTable[vChests[pGUIWindow_CurrentChest->chestId()].chestTypeId].inventoryOffset))) item = entry.get();
        return item;
    }
    ctrHintItem = &item;
    if (current_screen_type == SCREEN_CHEST_INVENTORY) { if (at.x < 462 && at.x > 13) Inventory_ItemPopupAndAlchemy(); }
    else ShowPopupShopItem();
    ctrHintItem = nullptr;
    return item;
}

/** @return Whether these are goods that haven't been looked at yet. The first touch only shows them, so that nothing is bought by accident. */
bool ctrNewGoods(Pointi at, Pointi before) {
    const Pointi now = mouse->position();
    mouse->setPosition(before);
    Item *old = touchedItem();
    mouse->setPosition(at);
    Item *item = touchedItem();
    mouse->setPosition(now);
    return item && item != old;
}

void CtrRenderer::drawItem(Item *item, bool withPrice) {
    extern bool ctrItemPage;
    static const Item *last = nullptr; static ItemId lastId = ITEM_NULL;
    identifyOrRepairReactionPlayed = item == last && item->itemId == lastId; // Says something about it only once.
    last = item; lastId = item->itemId;
    ctrItemPage = true;
    GameUI_DrawItemInfo(item);
    ctrItemPage = false;
}

void CtrRenderer::drawGoods(bool top) {
    GraphicsImage * leather = assets->getIcon("leather");
    const bool shop = CtrPanel::layout() == LAYOUT_SHOP;
    if (!top) {
        picture(leather, {60, 50, 320, 240}, BOTTOM, WHITE);
        box({272, 0, 2, 204}, Color(120, 128, 112));
        box({0, 204, 320, 2}, Color(120, 128, 112));
        drawSlabs();
        write(&*assets->pFontArrus, fmt::format("{}: {}", localization->str(LSTR_GOLD), pParty->GetGold()), 126, 214, WHITE);
        return;
    }
    picture(leather, {30, 50, 400, 240}, TOP, WHITE);
    Item *item = !shop && pParty->pPickedItem.itemId != ITEM_NULL ? &pParty->pPickedItem : touchedItem();
    if (item) drawItem(item, shop);
    if (shop && !sideText.empty()) { // The price, and what else the shopkeeper says.
        GUIFont *font = &*assets->pFontArrus;
        const int h = font->CalcTextHeight(sideText, 380, 0);
        if (item) { box({0, 230 - h, 400, h + 10}, Color(30, 28, 26)); box({0, 229 - h, 400, 1}, LINE); }
        GUIWindow::DrawTitleText(font, 0, 0, WHITE, sideText, 3, Recti(10, item ? 233 - h : 110 - h / 2, 380, h));
    }
    if (item) return;
    Character &c = pParty->activeCharacter();
    write(&*assets->pFontArrus, shop ? ctrStatusText : NameAndTitle(c.name, c.classType), 200, 10, HEADER, 1);
    if (!shop) GUIWindow::DrawText(&*assets->pFontSmallnum, {0, 0}, WHITE, "Drag an item onto a portrait to give it to somebody. Tap the portrait of the active character to see the inventory.\n\nHold L and touch an item to only look at it.", Recti(40, 60, 330, 160));
    else if (sideText.empty()) GUIWindow::DrawText(&*assets->pFontSmallnum, {0, 0}, WHITE, "Touch something to see what it is and what it costs. Touch it again to go ahead.", Recti(60, 100, 290, 100));
}

// -------------------------------------------- Books, rest, overview --------------------------------------------

static GUIButton *bookButton(BookButtonAction action) {
    if (pGUIWindow_CurrentMenu) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_ClickBooksBtn && button->msg_param == unsigned(std::to_underlying(action))) return button;
    return nullptr;
}

static int sliderY(UIMessageType message) { return message == UIMSG_ChangeSoundVolume ? 72 : message == UIMSG_ChangeMusicVolume ? 98 : message == UIMSG_ChangeVoiceVolume ? 124 : 8; }

static bool sixSlabs(std::vector<CtrRenderer::Slab> *all); // See CtrSix.inl.
static bool hallSlabs(std::vector<CtrRenderer::Slab> *all); // See CtrHall.inl.

std::vector<CtrRenderer::Slab> CtrRenderer::slabs() {
    std::vector<Slab> result;
    if (isMm6() ? sixSlabs(&result) : hallSlabs(&result)) return result;
    auto str = [](LstrId id) { return std::string(localization->str(id)); };
    auto add = [&](const GUIButton *button, const Recti &screen, std::string label, bool active = false) { if (button) result.push_back({button->rect, screen, std::move(label), active}); };
    auto escape = [&](const Recti &screen, std::string label) {
        if (pGUIWindow_CurrentMenu) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_Escape && button->rect.w > 4) { add(button, screen, std::move(label)); return; }
        if (pBtn_ExitCancel) add(pBtn_ExitCancel, screen, std::move(label));
    };
    switch (CtrPanel::layout()) {
    case LAYOUT_CREDITS: if (GUICredits::shown) for (GUIButton *button : GUICredits::shown->vButtons) add(button, {85, 196, 150, 34}, "Back"); break;
    case LAYOUT_CHEST: escape({6, 208, 110, 30}, "Close"); break;
    case LAYOUT_SHOP:
        for (GUIWindow *window : lWindowList) for (GUIButton *button : window->vButtons) if (button->msg == UIMSG_Escape && button->rect.w > 4 && result.empty()) add(button, {6, 208, 110, 30}, "Back");
        break;
    case LAYOUT_REST:
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) switch (button->msg) {
            case UIMSG_Rest8Hour: add(button, {10, 8, 300, 54}, fmt::format("{}   ({} {})", str(LSTR_REST_HEAL_8_HOURS), foodRequiredToRest, str(LSTR_FOOD))); break;
            case UIMSG_WaitTillDawn: add(button, {10, 70, 300, 38}, str(LSTR_WAIT_UNTIL_DAWN)); break;
            case UIMSG_Wait1Hour: add(button, {10, 114, 147, 38}, str(LSTR_WAIT_1_HOUR)); break;
            case UIMSG_Wait5Minutes: add(button, {163, 114, 147, 38}, str(LSTR_WAIT_5_MINUTES)); break;
            case UIMSG_ExitRest: add(button, {10, 192, 300, 40}, str(LSTR_EXIT_REST)); break;
            default: break;
        }
        break;
    case LAYOUT_QUICK: escape({90, 200, 140, 34}, str(LSTR_EXIT_DIALOGUE)); break;
    case LAYOUT_OPTIONS: {
        const auto &settings = engine->config->settings; const auto &graphics = engine->config->graphics;
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        static constexpr Recti RETURN = {163, 206, 151, 30};
        if (type == WindowType::WINDOW_GameMenu) {
            const Recti page = isMm8() ? Recti(0, 0, 640, 480) : Recti(8, 8, 460, 344);
            for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (!button->vTextures.empty()) add(button, {(button->rect.x - page.x) * 320 / page.w, (button->rect.y - page.y) * 240 / page.h, button->rect.w * 320 / page.w, button->rect.h * 240 / page.h}, "");
            break;
        }
        if (type == WindowType::WINDOW_KeyMappingOptions) {
            for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) switch (button->msg) {
                case UIMSG_SelectKeyPage1: add(button, {6, 178, 100, 24}, "Page 1", KeyboardPageNum == 1); break;
                case UIMSG_SelectKeyPage2: add(button, {110, 178, 100, 24}, "Page 2", KeyboardPageNum == 2); break;
                case UIMSG_ResetKeyMapping: add(button, {214, 178, 100, 24}, "Default"); break;
                case UIMSG_Game_OpenOptionsDialog: add(button, {6, 206, 151, 30}, "Back"); break;
                case UIMSG_ChangeKeyButton: add(button, {button->msg_param < 7 ? 88 : 246, 4 + int(button->msg_param % 7) * 24, 68, 22}, ctrKeyName(curr_key_map[static_cast<InputAction>(button->msg_param + (KeyboardPageNum == 1 ? 0 : 14))])); break;
                default: break;
            }
            escape(RETURN, "Return");
            break;
        }
        int slider = 0;
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) switch (button->msg) {
            case UIMSG_OpenKeyMappingOptions: add(button, {6, 4, 151, 30}, "Configure keys"); break;
            case UIMSG_OpenVideoOptions: add(button, {163, 4, 151, 30}, "Video options"); break;
            case UIMSG_SetTurnSpeed: add(button, {button->msg_param == 128 ? 88 : button->msg_param == 64 ? 164 : 240, 40, 74, 26}, button->msg_param == 128 ? "16x" : button->msg_param == 64 ? "32x" : "Smooth", int(settings.TurnSpeed.value()) == int(button->msg_param)); break;
            case UIMSG_ChangeSoundVolume: case UIMSG_ChangeMusicVolume: case UIMSG_ChangeVoiceVolume: case UIMSG_ChangeGammaLevel:
                if (button->msg_param) add(button, {button->msg_param == 4 ? 80 : 290, sliderY(button->msg), 24, 24}, button->msg_param == 4 ? "<" : ">");
                break;
            case UIMSG_ToggleWalkSound: add(button, {6, 152, 151, 24}, "Walk sound", settings.WalkSound.value()); break;
            case UIMSG_ToggleShowDamage: add(button, {163, 152, 151, 24}, "Show hits", settings.ShowHits.value()); break;
            case UIMSG_ToggleAlwaysRun: add(button, {6, 179, 151, 24}, "Always run", settings.AlwaysRun.value()); break;
            case UIMSG_ToggleFlipOnExit: add(button, {163, 179, 151, 24}, "Flip on exit", settings.FlipOnExit.value()); break;
            case UIMSG_ToggleBloodsplats: add(button, {6, 104, 308, 28}, "Bloodsplats", graphics.BloodSplats.value()); break;
            case UIMSG_ToggleColoredLights: add(button, {6, 136, 308, 28}, "Colored lights", graphics.ColoredLights.value()); break;
            case UIMSG_ToggleTint: add(button, {6, 168, 308, 28}, "Tinting", graphics.Tinting.value()); break;
            default: break;
        }
        if (ctrGuide::isOffered()) result.push_back({Recti(-100, -100, 1, 1), ctrGuide::BUTTON, "Guide"}); // See CtrPlatform.
        escape(RETURN, "Return");
        break;
    }
    case LAYOUT_AWARDS: {
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
            if (button->msg == UIMSG_ClickAwardsUpBtn) add(button, {8, 120, 148, 58}, "Up");
            if (button->msg == UIMSG_ClickAwardsDownBtn) add(button, {164, 120, 148, 58}, "Down");
        }
        break;
    }
    case LAYOUT_BOOKS: {
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        std::vector<std::tuple<GUIButton *, const char *, WindowType>> books = {{pBtn_Quests, "Quests", WindowType::WINDOW_QuestBook}, {pBtn_Autonotes, "Notes", WindowType::WINDOW_AutonotesBook}, {pBtn_Maps, "Map", WindowType::WINDOW_MapsBook}, {pBtn_Calendar, "Time", WindowType::WINDOW_CalendarBook}, {pBtn_History, "Story", WindowType::WINDOW_JournalBook}};
        std::erase_if(books, [](const auto &book) { return isMm6() && std::get<0>(book) == pBtn_History || isMm8() && std::get<0>(book) == pBtn_Calendar || !std::get<0>(book); });
        if (isMm8()) { // The buttons of the open book.
            auto find = [](UIMessageType message) -> GUIButton * { for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == message) return button; return nullptr; };
            std::get<0>(books[0]) = find(UIMSG_OpenQuestBook); std::get<0>(books[1]) = find(UIMSG_OpenAutonotes); std::get<0>(books[2]) = find(UIMSG_OpenMapBook); std::get<0>(books[3]) = find(UIMSG_OpenHistoryBook);
        }
        const int each = 320 / std::max<int>(1, books.size());
        for (int i = 0; i < int(books.size()); i++) add(std::get<0>(books[i]), {i * each, 0, each, 40}, std::get<1>(books[i]), std::get<2>(books[i]) == type);
        escape({90, 204, 140, 34}, str(LSTR_EXIT_DIALOGUE));
        const bool notes = type == WindowType::WINDOW_AutonotesBook;
        if (type == WindowType::WINDOW_MapsBook) {
            add(bookButton(BOOK_SCROLL_UP), {110, 46, 100, 36}, "North"); add(bookButton(BOOK_SCROLL_LEFT), {6, 84, 100, 36}, "West");
            add(bookButton(BOOK_SCROLL_RIGHT), {214, 84, 100, 36}, "East"); add(bookButton(BOOK_SCROLL_DOWN), {110, 122, 100, 36}, "South");
            add(bookButton(BOOK_ZOOM_IN), {6, 163, 151, 36}, str(LSTR_ZOOM_IN)); add(bookButton(BOOK_ZOOM_OUT), {163, 163, 151, 36}, str(LSTR_ZOOM_OUT));
        } else if (type != WindowType::WINDOW_CalendarBook) {
            const int y = notes ? 162 : 90, h = notes ? 36 : 60;
            add(bookButton(BOOK_PREV_PAGE), {6, y, 151, h}, "Previous page"); add(bookButton(BOOK_NEXT_PAGE), {163, y, 151, h}, "Next page");
            for (Slab &slab : result) if (slab.screen.y == y && slab.screen.w == 151) slab.dim = !static_cast<GUIWindow_Book *>(pGUIWindow_CurrentMenu.get())->canTurnPage(slab.screen.x > 100); // Nothing more to read there.
        }
        if (notes) {
            const std::tuple<BookButtonAction, const char *, AutonoteType> kinds[] = {{BOOK_NOTES_POTION, "Potions", AUTONOTE_POTION_RECIPE}, {BOOK_NOTES_FOUNTAIN, "Fountains", AUTONOTE_STAT_HINT}, {BOOK_NOTES_OBELISK, "Obelisks", AUTONOTE_OBELISK},
                {BOOK_NOTES_SEER, "Seer", AUTONOTE_SEER}, {BOOK_NOTES_MISC, "Other", AUTONOTE_MISC}, {BOOK_NOTES_INSTRUCTORS, "Teachers", AUTONOTE_TEACHER}};
            for (int i = 0; i < 6; i++) add(bookButton(std::get<0>(kinds[i])), {6 + i % 3 * 104, 50 + i / 3 * 48, 100, 42}, std::get<1>(kinds[i]), std::get<2>(kinds[i]) == autonoteBookDisplayType);
        }
        break;
    }
    default: break;
    }
    return result;
}

// MM6: the margin of a picture, turned by 90 degrees. Long enough for every button, so that nothing repeats.
CtrTexture *CtrRenderer::marbleStrip() {
    if (_marble) return _marble;
    return _marble = !isMm6() && !isMm8() ? reduced("loadsave", {240, 296, 98, 36}, 98, 36) : kept("marmor", [&] { return marbleNow(); });
}

CtrTexture *CtrRenderer::marbleNow() {
    if (isMm8()) try { // The lighter stone of its bars.
        RgbaImage image = RgbaImage::solid(Color(0, 0, 0), 320, 60);
        GraphicsImage *bar = assets->getImage_Solid("topbar");
        ctrQuilt(image, bar->rgba(), Recti(0, 3, 640, 23), Sizei(90, 23), 7);
        return CtrTexture::create(image);
    } catch (const std::bad_alloc &) { return nullptr; }
    static constexpr int X = 577, Y = 108, W = 320, H = 60;
    try {
        RgbaImage image = RgbaImage::solid(Color(0, 0, 0), W, H);
        if (!pcx::decodeLines(pIcons_LOD->LoadCompressedTexture("segue_bg.pcx"), [&](int y, std::span<const Color> line) {
            if (y >= Y && y < Y + W && int(line.size()) >= X + H) for (int i = 0; i < H; i++) image[i][y - Y] = line[X + i];
        })) return nullptr;
        return CtrTexture::create(image);
    } catch (const std::bad_alloc &) { return nullptr; }
}

void CtrRenderer::marble(const Recti &r, Color color) {
    if (isMm6() || isMm8()) {
        CtrTexture *t = marbleStrip();
        if (!t) return;
        t->lastUse = _frame;
        use({t});
        const int u = r.w >= 320 ? 0 : (r.x * 7 + r.y * 3) % (321 - r.w), v = r.h >= 60 ? 0 : (r.y * 5 + r.x) % (61 - r.h); // Not the same piece everywhere.
        const int percent = isMm8() ? 95 : 70;
        const Color stone(color.r * percent / 100, color.g * percent / 100, color.b * percent / 100);
        for (int y = 0; y < r.h; y += 60) { const int h = std::min(60, r.h - y); quad(r.x, r.y + y, r.x + r.w, r.y + y + h, t->u(u), t->v(v), t->u(u + r.w), t->v(v + h), stone); }
        const Color light(210, 206, 196, 170), dark(0, 0, 0, 170);
        for (int i = 0; i < 2; i++) {
            box({r.x + i, r.y + i, r.w - 2 * i, 1}, i ? Color(210, 206, 196, 70) : light); box({r.x + i, r.y + i + 1, 1, r.h - 2 * i - 1}, i ? Color(210, 206, 196, 70) : light);
            box({r.x + i, r.y + r.h - 1 - i, r.w - 2 * i, 1}, i ? Color(0, 0, 0, 90) : dark); box({r.x + r.w - 1 - i, r.y + i, 1, r.h - 2 * i - 1}, i ? Color(0, 0, 0, 90) : dark);
        }
        return;
    }
    if (!_marble) _marble = reduced("loadsave", {240, 296, 98, 36}, 98, 36);
    CtrTexture *t = _marble;
    if (!t) return;
    t->lastUse = _frame;
    use({t});
    const int xs[] = {0, 5, r.w - 5, r.w}, ys[] = {0, 5, r.h - 5, r.h}, us[] = {0, 5, 93, 98}, vs[] = {0, 5, 31, 36};
    for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) for (int dy = ys[y]; dy < ys[y + 1]; dy += vs[y + 1] - vs[y]) for (int dx = xs[x]; dx < xs[x + 1]; dx += us[x + 1] - us[x]) {
        const int w = std::min(us[x + 1] - us[x], xs[x + 1] - dx), h = std::min(vs[y + 1] - vs[y], ys[y + 1] - dy);
        quad(r.x + dx, r.y + dy, r.x + dx + w, r.y + dy + h, t->u(us[x]), t->v(vs[y]), t->u(us[x] + w), t->v(vs[y] + h), color);
    }
}

void CtrRenderer::drawSlabs() {
    if (!marbleStrip()) return;
    _marble->lastUse = _frame;
    const bool held = CtrPanel::touched;
    GUIFont *font = &*assets->pFontCreate;
    const std::vector<Slab> all = slabs();
    for (int pass = 0; pass < 2; pass++) for (const Slab &slab : all) {
        const Recti &r = slab.screen;
        const bool pressed = held && r.contains(CtrPanel::stylus);
        const Color color = pressed ? Color(120, 108, 80) : slab.active || slab.dim ? Color(140, 140, 140) : Color(200, 200, 200);
        if (!pass) { marble(r, color); continue; }
        const bool wide = width(font, slab.label) > r.w - 6; // For names of keys.
        write(wide ? &*assets->pFontSmallnum : font, slab.label, r.x + r.w / 2, r.y + (r.h - 14) / 2 - 1 + wide * 2 + pressed, slab.active ? Color(235, 200, 110) : slab.dim ? Color(130, 130, 130) : WHITE, 1);
    }
}

void CtrRenderer::drawBooks(bool top) {
    picture(assets->getIcon("leather"), top ? Recti(30, 50, 400, 240) : Recti(60, 50, 320, 240), top ? TOP : BOTTOM, WHITE);
    if (top) return;
    if (pGUIWindow_CurrentMenu->eWindowType == WindowType::WINDOW_CalendarBook) drawLogo({37, 88, 246, 64});
    drawSlabs();
}

void CtrRenderer::drawAwards(bool top) {
    picture(assets->getIcon("leather"), top ? Recti(30, 50, 400, 240) : Recti(60, 50, 320, 204), top ? TOP : Recti(0, 0, 320, 204), WHITE);
    if (top) return;
    drawSlabs();
    drawTabs(3);
}

void CtrRenderer::drawCredits(bool top) {
    GUICredits *credits = GUICredits::shown;
    if (!credits) return;
    if (!top) {
        picture(assets->getIcon("leather"), Recti(60, 50, 320, 240), BOTTOM, WHITE);
        drawLogo({20, 24, 280, 76});
        drawSlabs();
        return;
    }
    drawTitleMenu(true);
    box({56, 0, 288, 240}, Color(0, 0, 0, 165));
    static u64 last = 0;
    const u64 now = svcGetSystemTick();
    const float passed = std::min((now - last) / float(CPU_TICKS_PER_MSEC), 100.0f);
    last = now;
    credits->_moveY += passed * (hidKeysHeld() & (KEY_CPAD_DOWN | KEY_DDOWN) ? 0.16f : 0.026f); // Down is for the impatient.
    float y = 240 - credits->_moveY;
    for (const auto &[heading, text] : credits->_lines) {
        GUIFont *font = heading ? &*credits->_fontCChar : &*credits->_fontQuick;
        const int height = font->GetHeight() - 3;
        if (y > -40 && y < 240 && !text.empty()) font->DrawTextLine(text, heading ? colorTable.Primrose : colorTable.CornFlowerBlue, colorTable.Black, {200 - width(font, text) / 2, int(y)});
        y += height;
    }
    if (y < 0) engine->_messageQueue->addMessageCurrentFrame(UIMSG_CreditsFinished);
}

void CtrRenderer::drawRest(bool top) {
    extern GraphicsImage * rest_ui_sky_frame_current;
    picture(assets->getIcon("leather"), top ? Recti(30, 50, 400, 240) : Recti(60, 50, 320, 240), top ? TOP : BOTTOM, WHITE);
    if (!top) { drawSlabs(); return; }
    if (rest_ui_sky_frame_current) picture(rest_ui_sky_frame_current, Recti({}, rest_ui_sky_frame_current->size()), {0, 0, 400, 104}, WHITE);
    box({0, 104, 400, 2}, Color(120, 128, 112));
}

void CtrRenderer::drawQuickReference(bool top) {
    picture(assets->getIcon("leather"), top ? Recti(30, 50, 400, 240) : Recti(60, 50, 320, 240), top ? TOP : BOTTOM, WHITE);
    auto str = [](LstrId id) { return std::string(localization->str(id)); };
    if (!top) {
        GUIFont *font = &*assets->pFontArrus;
        const int reputation = pParty->GetPartyReputation();
        const Color color = reputation < 0 ? Color(0, 255, 0) : reputation <= 5 ? WHITE : Color(255, 60, 60);
        const std::string name = str(LSTR_REPUTATION) + ": ", value = isMm6() ? mm6_talk::reputationString(mm6_topics::partyReputation()) : GetReputationString(reputation);
        const int x = 160 - (width(font, name) + width(font, value)) / 2;
        write(font, name, x, 112, WHITE); write(font, value, x + width(font, name), 112, color);
        write(font, fmt::format("{}: {}", str(LSTR_FAME), pParty->fame()), 160, 138, WHITE, 1);
        write(font, fmt::format("{}: {}   {}: {}", str(LSTR_GOLD), pParty->GetGold(), str(LSTR_FOOD), pParty->GetFood()), 160, 164, WHITE, 1);
        drawSlabs();
        return;
    }
    GUIFont *font = &*assets->pFontSmallnum;
    const LstrId names[] = {LSTR_LEVEL, LSTR_CLASS, LSTR_HP, LSTR_SP, LSTR_AC, LSTR_ATTACK, LSTR_DMG, LSTR_SHOOT, LSTR_DMG, LSTR_SKILLS, LSTR_POINTS, LSTR_COND, LSTR_QSPELL};
    for (int i = 0; i < 13; i++) { write(font, str(names[i]), 4, 26 + i * 16, HEADER); if (i & 1) box({0, 24 + i * 16, 400, 16}, Color(255, 255, 255, 14)); }
    box({0, 21, 400, 1}, LINE);
    const int heroes = std::min<int>(ctrHeroes(), pParty->pCharacters.size()), column = 345 / std::max(4, heroes);
    for (int n = 0; n < heroes; n++) {
        Character &c = pParty->pCharacters[n];
        const int x = 58 + n * column;
        box({x - 4, 0, 1, 240}, LINE);
        int y = 26;
        auto cell = [&](std::string text, Color color) {
            // Too long: the first word becomes a letter, or the last one gets a full stop.
            if (size_t gap = text.find(' '); width(font, text) > column - 5 && gap != text.npos && std::isalpha(text[0])) text = text.substr(0, 1) + ". " + text.substr(gap + 1);
            if (width(font, text) > column - 5) { while (text.size() > 1 && width(font, text + ".") > column - 5) text.pop_back(); text += '.'; }
            write(font, text, x, y, color);
            y += 16;
        };
        std::string shortName = c.name;
        if (size_t gap = shortName.find(' '); width(font, shortName) > column - 6 && gap != shortName.npos) shortName.resize(gap); // The first name is enough.
        while (!shortName.empty() && width(font, shortName) > column - 6) shortName.pop_back();
        write(font, shortName, x, 5, HEADER);
        cell(fmt::format("{}", c.GetActualLevel()), c.GetActualLevel() <= c.GetBaseLevel() ? c.GetExperienceDisplayColor() : Color(0, 255, 0));
        cell(std::string(localization->expand(localization->className(c.classType))), WHITE);
        cell(fmt::format("{}", c.health), UI_GetHealthManaAndOtherQualitiesStringColor(c.health, c.GetMaxHealth()));
        cell(fmt::format("{}", c.mana), UI_GetHealthManaAndOtherQualitiesStringColor(c.mana, c.GetMaxMana()));
        cell(fmt::format("{}", c.GetActualAC()), UI_GetHealthManaAndOtherQualitiesStringColor(c.GetActualAC(), c.GetBaseAC()));
        cell(fmt::format("{:+}", c.GetActualAttack(false)), WHITE);
        cell(c.GetMeleeDamageString(), WHITE);
        cell(fmt::format("{:+}", c.GetRangedAttack()), WHITE);
        cell(c.GetRangedDamageString(), WHITE);
        cell(fmt::format("{}", int(std::ranges::count_if(allVisibleSkills(), [&](Skill skill) { return !!c.pActiveSkills[skill]; }))), WHITE);
        cell(fmt::format("{}", c.uSkillPoints), c.uSkillPoints ? Color(0, 255, 0) : WHITE);
        cell(std::string(localization->characterConditionName(c.GetMajorConditionIdx())), GetConditionDrawColor(c.GetMajorConditionIdx()));
        cell(c.uQuickSpell != SPELL_NONE ? pSpellStats->pInfos[c.uQuickSpell].pShortName : str(LSTR_NONE), WHITE);
    }
}

// In MM6 they're on the pages. Written at their own size, long ones in two lines.
extern void forMm6SpellNames(const std::function<void(GUIFont *font, const std::string &name, Pointi top, Color color)> &draw);
void CtrRenderer::drawSpellNames() {
    forMm6SpellNames([&](GUIFont *font, const std::string &name, Pointi top, Color color) {
        const int x = (top.x - 8) * 320 / 460, y = (top.y - 8) * 240 / 344;
        size_t cut = std::string::npos;
        if (font->GetLineWidth(name) > 86)
            for (size_t i = 0; i < name.size(); i++) if (name[i] == ' ' && (cut == std::string::npos || std::abs(int(i) * 2 - int(name.size())) < std::abs(int(cut) * 2 - int(name.size())))) cut = i;
        auto line = [&](const std::string &text, int at) { int half = font->GetLineWidth(text) / 2; write(font, text, std::clamp(x, 27 + half, std::max(27 + half, 285 - half)), at, color, 1); }; // Between spine and tabs.
        if (cut == std::string::npos) return line(name, y);
        const int up = y > 195 ? 8 : 5; // There's less room in the last row.
        line(name.substr(0, cut), y - up);
        line(name.substr(cut + 1), y - up + 10);
    });
}

// The spell book itself is on the bottom screen, this explains the spell that was touched.
void CtrRenderer::drawSpell() {
    extern void DrawSpellDescriptionPopup(SpellId spell); extern bool ctrItemPage; extern SpellId spellbookSelectedSpell;
    if (!pParty->hasActiveCharacter() || !pGUIWindow_CurrentMenu) return;
    Character &c = pParty->activeCharacter();
    SpellId spell = spellbookSelectedSpell;
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_SelectSpell && button->rect.contains(mouse->position())) spell = static_cast<SpellId>(button->msg_param);
    if (isMm6()) drawSixSpell(spell); else drawHallSpell(spell);
}

// ------------------------------------------------------------------------------------------------------

// ------------------------------------------------- Guide --------------------------------------------------

// Looks like the other books. Lines with a tab are a button and what it does.
struct GuideChapter { const char *name, *title, *text; const char *icon; };
static constexpr GuideChapter mm8Screens = {"Two Screens", "Two Screens",
     "The world is on the top screen. The skull and the knight show which spells protect you.\n\n"
     "Your map, your party and the buttons are on the bottom one. A coat of arms is a free place for another hero.\n\n"
     "Books and people keep to the same order: read above, choose below."};
static constexpr GuideChapter guideChapters[ctrGuide::PAGES] = {
    {"Two Screens", "Two Screens",
     "The world is on the top screen. Your map, your books and your companions are on the bottom one.\n\n"
     "Books and people keep to the same order: read above, choose below.\n\n"
     "The shelf holds your quests, notes, maps, the date and the story so far. The buttons below it are for spells, rest, an overview of the party, and the game menu."},
    {"Buttons", "Buttons",
     "Circle Pad\tWalk and turn\nA\tUse, talk and take\nB\tMenu, or back\nX\tAttack\nR\tQuick spell\nY\tJump\nLeft, Right\tChoose a character\nUp\tMap of the region\nDown\tSpell book\nSTART\tTurn based combat\nSELECT\tRest"},
    {"Shortcuts", "Shortcuts",
     "L + Circle Pad\tStep sideways\nL + A\tInventory\nL + X, L + B\tFly up, fly down\nL + Y\tLand\nL + START\tSkip a turn\nL + Left\tQuests\nL + Right\tNotes\nL + Up, Down\tLook up, look down\n\n"
     "Hold L and drag the stylus over the bottom screen to look around."},
    {"Touch", "The Touch Screen",
     "Touch a portrait to choose that character, and touch it again to open the character screen.\n\n"
     "Slide over the map to move the pointer above, then touch the map to click. Things on the ground are picked up when you let go.\n\n"
     "Hold SELECT to have the world on the bottom screen. In windows, the Control Pad and A work as well."},
    {"Combat", "Combat",
     "The name of the enemy closest to the middle is shown above. X attacks that enemy, with bow or wand if there is one. R casts the quick spell at it.\n\n"
     "To set a quick spell, open the spell book, touch a spell and then Set Spell. Everybody has one of their own.\n\n"
     "Fights go on in real time. Press START to have everybody wait for their turn."},
    {"Aiming", "Aiming",
     "Slide over the map, and X and R go to where the pointer is, even to the ground. That's good for a Fireball among many enemies.\n\n"
     "After five seconds the pointer disappears, and the closest enemy is the target again.\n\n"
     "Spells that need a target show a cross. Drag it over the map to aim at an enemy, or onto a portrait to help somebody, and let go."},
    {"Items", "Items",
     "What you find goes to the active character. If there's no room, it's shown in place of the map. Drag it onto a portrait.\n\n"
     "In the inventory, drag an item onto the figure to wear it, or onto a portrait to give it away.\n\n"
     "In shops the first touch shows an item and its price. The second one buys it. The price depends on the Merchant skill of whoever is active."},
    {"Information", "Information",
     "Hold L and keep the stylus on something to learn more about it.\n\n"
     "The map\tWhoever is ahead\nA portrait\tHealth and spells\nFood and gold\tSpells on the party\nA hireling\tWhat they do for you\nAn item\tIts properties\n\n"
     "How much you learn about monsters depends on the Identify Monster skill."},
    {"Good to know", "Good to Know",
     "Save often, and not always in the same place.\n\nBuy a bow for everybody who can use one. Arrows never run out.\n\n"
     "Eight hours of rest heal you, but cost food. In the wild somebody may find you asleep.\n\n"
     "People in the streets can be hired. They want a share of the gold you find."},
    {"Options", "Options",
     "Gyro sensor\tTurn the console to look around. The buttons keep working.\n\nReverse\tIf the view turns the wrong way for you.\n\n"
     "FPS display\tShows how fast the game runs, at the edge of this screen.\n\nSound, speed and the meaning of the buttons are found in the game menu."},
};

void CtrRenderer::drawGuide() {
    if (!assets) return;
    const GuideChapter &chapter = isMm8() && ctrGuide::page() == 1 ? mm8Screens : guideChapters[ctrGuide::page() - 1];
    if (!assets->pFontBookTitle) assets->pFontBookTitle = GUIFont::LoadFont("book2.fnt"); // Like GUIWindow_Book.
    if (!assets->pFontBookOnlyShadow) assets->pFontBookOnlyShadow = GUIFont::LoadFont("autonote.fnt");
    static constexpr Color INK(0, 0, 0), RED(130, 20, 10);
    onScreen(_top, true, [&] {
        // A page of the notes, as a whole: a bit smaller in height, but never cut off.
        if (isMm8()) drawScroll();
        else picture(assets->getIcon(isMm6() ? "book" : "sbplayrnot"), {0, 0, 460, 344}, TOP, WHITE);
        write(&*assets->pFontBookTitle, chapter.title, 196, 12, RED, 1);
        GUIFont *font = &*assets->pFontBookOnlyShadow;
        constexpr int LEFT = 30, WIDTH = 312; // DrawText adds 12.
        int y = 44;
        std::string own = chapter.text;
        if (isMm6()) if (const size_t at = own.find("How much you learn about monsters"); at != std::string::npos) own = own.substr(0, at) + "The picture of a monster also shows which spells it is under."; // There's no skill for it yet.
        auto instead = [&](std::string_view from, std::string_view to) { if (const size_t at = own.find(from); at != std::string::npos) own.replace(at, from.size(), to); };
        if (isMm6()) instead("quests, notes, maps, the date and the story so far", "quests, notes, maps and the date"); // It has four books.
        if (isMm8()) { // Nobody is for hire there.
            instead("A hireling\tWhat they do for you\n", "");
            instead("People in the streets can be hired. They want a share of the gold you find.", "Some people you meet want to join you. Up to five can travel together, the others wait at the inn.");
        }
        std::string_view rest = own;
        while (!rest.empty()) {
            const size_t end = std::min(rest.find('\n'), rest.size());
            std::string line(rest.substr(0, end));
            rest.remove_prefix(std::min(end + 1, rest.size()));
            if (line.empty()) { y += 7; continue; }
            int x = LEFT;
            if (const size_t tab = line.find('\t'); tab != std::string::npos) {
                font->DrawTextLine(line.substr(0, tab), RED, RED, {LEFT + 12, y});
                x += 118;
                line.erase(0, tab + 1);
            }
            const std::string lines = font->WrapText(line, LEFT + WIDTH - x, 0);
            for (size_t from = 0; from <= lines.size();) {
                const size_t to = std::min(lines.find('\n', from), lines.size());
                font->DrawTextLine(lines.substr(from, to - from), INK, INK, {x + 12, y});
                y += font->GetHeight() - 3; from = to + 1;
            }
            y -= 1;
        }
    });
    onScreen(_bottom, true, [&] { if (isMm6()) drawSixGuide(); else drawHallGuide(); });
    return;
    onScreen(_bottom, true, [&] {
        picture(assets->getIcon("leather"), Recti(60, 50, 320, 240), BOTTOM, WHITE);
        GUIFont *font = &*assets->pFontCreate;
        const bool options = ctrGuide::page() == ctrGuide::PAGES;
        static constexpr const char *names[ctrGuide::OPTIONS] = {"Gyro sensor", "Gyro speed", "Reverse left and right", "Reverse up and down", "FPS display"};
        for (int pass = 0; pass < 2; pass++) {
            auto button = [&](const Recti &r, const std::string &label, bool active) {
                if (!pass) marble(r, active ? Color(140, 140, 140) : Color(200, 200, 200));
                else write(font, label, r.x + r.w / 2, r.y + (r.h - 14) / 2 - 1, active ? Color(235, 200, 110) : WHITE, 1);
            };
            if (!options) {
                for (int i = 0; i < ctrGuide::CHAPTERS; i++) button(ctrGuide::chapterButton(i), guideChapters[i].name, i == ctrGuide::page() - 1);
                button(ctrGuide::SETTINGS, "Change the options  >", false);
            } else for (int i = 0; i < ctrGuide::OPTIONS; i++) {
                button(ctrGuide::optionButton(i), ctrGuide::optionValue(i), i == ctrGuide::row);
                if (pass) write(font, names[i], 14, ctrGuide::optionButton(i).y + 6, i == ctrGuide::row ? Color(235, 200, 110) : WHITE);
            }
            if (options) { button(ctrGuide::BACK, "<  Back to the guide", false); button(ctrGuide::NEXT, "Exit", false); continue; }
            button(ctrGuide::PREVIOUS, "Previous", false);
            button(ctrGuide::EXIT, "Exit", false);
            button(ctrGuide::NEXT, "Next", false);
        }
    });
}

// -------------------------------------------- Creating a party --------------------------------------------

// One character at a time on the bottom screen, all of them on the top one.
enum MakeAction { PARTY_NOTHING, PARTY_WHO, PARTY_PAGE, PARTY_CLEAR, PARTY_OK, PARTY_FACE, PARTY_VOICE, PARTY_NAME, PARTY_ATTRIBUTE, PARTY_LESS, PARTY_MORE, PARTY_CLASS, PARTY_SKILL, PARTY_CREATE, PARTY_QUICK };
struct PartyButton { MakeAction action; int value; Recti screen; std::string label; bool active; };

static int partyPage = 0;
bool ctrSegue = false; // The first screen of MM6: create a party, or start with the one that is there.
static u64 segueStart = 0;
void ctrMusicShare(float share); // See CtrAudio.cpp.
static void ctrEndSegue() { pAudioPlayer->stopSounds(); ctrMusicShare(1); } // Nobody goes on talking.
static MakeAction partyHintOf = PARTY_NOTHING; static int partyHintValue = 0;
static std::string partyError;
static bool partyHeld = false; // For a while.
static constexpr Class partyClasses[] = {CLASS_KNIGHT, CLASS_CLERIC, CLASS_ARCHER, CLASS_PALADIN, CLASS_DRUID, CLASS_MONK, CLASS_RANGER, CLASS_SORCERER, CLASS_THIEF};

static constexpr Class mm6PartyClasses[] = {CLASS_KNIGHT, CLASS_CLERIC, CLASS_SORCERER, CLASS_PALADIN, CLASS_ARCHER, CLASS_DRUID};
static std::span<const Class> classesToChoose() { if (isMm6()) return mm6PartyClasses; return partyClasses; }
static int mm8Attribute = 0;

static int partyMember() { if (isMm8()) return 0; return std::clamp((pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) / 7, 0, 3); }
static int partyAttribute() { if (isMm8()) return mm8Attribute; return (pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) % 7; }
static void partySelect(int member, int attribute) { if (isMm8()) { mm8Attribute = attribute; return; } pGUIWindow_CurrentMenu->pCurrentPosActiveItem = pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * member + attribute; uPlayerCreationUI_SelectedCharacter = member; }

static std::string partySkillName(Skill skill) {
    std::string name = localization->skillName(skill);
    return name == "Body Building" ? "Body Build" : name.size() > 13 ? name.substr(0, 12) : name;
}

// MM8 only has one character here, and its class comes with the face.
static std::vector<PartyButton> mm8PartyButtons() {
    std::vector<PartyButton> all;
    Character &c = pParty->pCharacters[0];
    if (partyPage == 0) {
        all.push_back({PARTY_FACE, -1, {3, 52, 27, 44}, "<", false});
        all.push_back({PARTY_FACE, 1, {93, 52, 27, 44}, ">", false});
        all.push_back({PARTY_NAME, 0, {5, 134, 113, 26}, "Name", false});
        all.push_back({PARTY_VOICE, -1, {5, 162, 27, 25}, "<", false});
        all.push_back({PARTY_VOICE, 1, {91, 162, 27, 25}, ">", false});
        for (int i = 0; i < 7; i++) {
            all.push_back({PARTY_ATTRIBUTE, i, {124, 29 + i * 25, 130, 25}, "", mm8Attribute == i});
            all.push_back({PARTY_LESS, i, {255, 30 + i * 25, 31, 23}, "-", false});
            all.push_back({PARTY_MORE, i, {287, 30 + i * 25, 31, 23}, "+", false});
        }
    } else {
        const std::vector<Skill> skills = mm8PickableSkills(c);
        for (int i = 0; i < int(skills.size()); i++) all.push_back({PARTY_SKILL, i, {3 + i % 2 * 158, 72 + i / 2 * 22, 156, 21}, characterSkillName(c, skills[i]), bool(c.pActiveSkills[skills[i]])});
    }
    all.push_back({PARTY_PAGE, 0, {1, 209, 98, 30}, "Character", partyPage == 0});
    all.push_back({PARTY_PAGE, 1, {100, 209, 98, 30}, "Skills", partyPage == 1});
    all.push_back({PARTY_CLEAR, 0, {199, 209, 58, 30}, "Clear", false});
    all.push_back({PARTY_OK, 0, {258, 209, 61, 30}, "OK", false});
    return all;
}

static std::vector<PartyButton> hallPartyButtons(); // See CtrHall.inl.
static std::vector<PartyButton> partyButtons() {
    if (!isMm6()) return hallPartyButtons();
    if (ctrSegue) return {{PARTY_CREATE, 0, {49, 112, 222, 44}, "", false}, {PARTY_QUICK, 0, {49, 172, 222, 44}, "", false}};
    std::vector<PartyButton> all;
    const int who = partyMember();
    Character &c = pParty->pCharacters[who];
    if (isMm6()) { // See CtrSix.inl.
        for (int i = 0; i < 4; i++) all.push_back({PARTY_WHO, i, {14 + i * 73, 6, 72, 26}, pParty->pCharacters[i].name, i == who});
        if (partyPage == 0) {
            all.push_back({PARTY_FACE, -1, {16, 66, 24, 44}, "<", false}); all.push_back({PARTY_FACE, 1, {104, 66, 24, 44}, ">", false});
            all.push_back({PARTY_NAME, 0, {22, 169, 100, 22}, "Name", false});
            for (int i = 0; i < 7; i++) {
                all.push_back({PARTY_ATTRIBUTE, i, {138, 41 + i * 22, 111, 22}, "", partyAttribute() == i});
                all.push_back({PARTY_LESS, i, {251, 41 + i * 22, 24, 21}, "-", false}); all.push_back({PARTY_MORE, i, {278, 41 + i * 22, 24, 21}, "+", false});
            }
        } else {
            const std::span<const Class> classes = classesToChoose();
            static constexpr int xs[] = {17, 64, 105, 165, 214, 262, 303}, columns[] = {16, 107, 204}, wide[] = {87, 93, 100};
            for (int i = 0; i < int(classes.size()); i++) all.push_back({PARTY_CLASS, i, {xs[i], 38, xs[i + 1] - xs[i], 60}, localization->className(classes[i]), c.classType == classes[i]});
            for (int i = 0; i < 9; i++) if (const Skill skill = c.GetSkillIdxByOrder(i + 4); skill != SKILL_INVALID)
                all.push_back({PARTY_SKILL, i, {columns[i / 3], 118 + i % 3 * 27, wide[i / 3], 24}, partySkillName(skill), bool(c.pActiveSkills[skill])});
        }
        all.push_back({PARTY_PAGE, 0, {16, 204, 84, 30}, "Attributes", partyPage == 0}); all.push_back({PARTY_PAGE, 1, {104, 204, 62, 30}, "Skills", partyPage == 1});
        all.push_back({PARTY_CLEAR, 0, {170, 204, 52, 30}, "Clear", false}); all.push_back({PARTY_OK, 0, {232, 199, 76, 40}, "", false});
        return all;
    }
    for (int i = 0; i < 4; i++) all.push_back({PARTY_WHO, i, {1 + i * 80, 1, 78, 25}, pParty->pCharacters[i].name, i == who});
    if (partyPage == 0) {
        all.push_back({PARTY_FACE, -1, isMm6() ? Recti(1, 58, 20, 40) : Recti(3, 52, 23, 40), "<", false});
        all.push_back({PARTY_FACE, 1, isMm6() ? Recti(101, 58, 20, 40) : Recti(97, 52, 23, 40), ">", false});
        all.push_back({PARTY_NAME, 0, isMm6() ? Recti(5, 131, 113, 23) : Recti(5, 136, 113, 24), "Name", false});
        if (!isMm6()) all.push_back({PARTY_VOICE, 1, {5, 162, 113, 24}, "Voice", false});
        for (int i = 0; i < 7; i++) {
            all.push_back({PARTY_ATTRIBUTE, i, {124, 29 + i * 25, 130, 25}, "", partyAttribute() == i});
            all.push_back({PARTY_LESS, i, {255, 30 + i * 25, 31, 23}, "-", false});
            all.push_back({PARTY_MORE, i, {287, 30 + i * 25, 31, 23}, "+", false});
        }
    } else {
        const std::span<const Class> classes = classesToChoose();
        for (int i = 0; i < int(classes.size()); i++) all.push_back({PARTY_CLASS, i, {3 + i % 3 * 105, (isMm6() ? 52 : 45) + i / 3 * (isMm6() ? 28 : 24), 104, 23}, localization->className(classes[i]), c.classType == classes[i]});
        for (int i = 0; i < 9; i++) if (const Skill skill = c.GetSkillIdxByOrder(i + 4); skill != SKILL_INVALID)
            all.push_back({PARTY_SKILL, i, {3 + i / 3 * 105, 134 + i % 3 * 24, 104, 23}, partySkillName(skill), bool(c.pActiveSkills[skill])});
    }
    all.push_back({PARTY_PAGE, 0, {1, 209, 92, 30}, "Attributes", partyPage == 0});
    all.push_back({PARTY_PAGE, 1, {94, 209, 104, 30}, "Class & Skills", partyPage == 1});
    all.push_back({PARTY_CLEAR, 0, {199, 209, 58, 30}, "Clear", false});
    all.push_back({PARTY_OK, 0, {258, 209, 61, 30}, "OK", false});
    return all;
}

// Fifty points and two more skills each, as a sensible party would have them.
static void quickStart() {
    static constexpr std::pair<int, Attribute> wishes[] = {{0, ATTRIBUTE_MIGHT}, {1, ATTRIBUTE_ACCURACY}, {2, ATTRIBUTE_PERSONALITY}, {3, ATTRIBUTE_INTELLIGENCE}, {0, ATTRIBUTE_ENDURANCE}, {1, ATTRIBUTE_SPEED}, {2, ATTRIBUTE_ENDURANCE}, {3, ATTRIBUTE_SPEED}};
    for (int round = 0; round < 60 && CharacterCreation_GetUnspentAttributePointCount() > 0; round++)
        for (const auto &[who, attribute] : wishes) if (CharacterCreation_GetUnspentAttributePointCount() > 0) pParty->pCharacters[who].IncreaseAttribute(attribute);
    for (int who = 0; who < 4 && CharacterCreation_GetUnspentAttributePointCount() > 0; who++)
        for (int i = 0; i < 7; i++) for (int k = 0; k < 20 && CharacterCreation_GetUnspentAttributePointCount() > 0; k++) pParty->pCharacters[who].IncreaseAttribute(static_cast<Attribute>(i));
    static constexpr Skill better[] = {SKILL_BODY, SKILL_SPIRIT, SKILL_AIR, SKILL_FIRE, SKILL_CHAIN, SKILL_LEATHER, SKILL_SHIELD, SKILL_BOW, SKILL_MEDITATION};
    for (int who = 0; who < 4; who++) {
        Character &c = pParty->pCharacters[who];
        auto take = [&](Skill wanted) {
            for (int i = 0; i < 9 && c.GetSkillIdxByOrder(3) == SKILL_INVALID; i++) if (const Skill skill = c.GetSkillIdxByOrder(i + 4); skill != SKILL_INVALID && !c.pActiveSkills[skill] && (wanted == SKILL_INVALID || skill == wanted)) { c.pActiveSkills[skill] = CombinedSkillValue::novice(); return; }
        };
        for (Skill skill : better) take(skill);
        take(SKILL_INVALID); take(SKILL_INVALID);
    }
}

void CtrPanel::partyTouch(Pointi at, bool again) {
    for (const PartyButton &button : partyButtons()) {
        if (!button.screen.contains(at)) continue;
        if (again && button.action != PARTY_LESS && button.action != PARTY_MORE) return;
        const int who = partyMember();
        auto send = [&](UIMessageType message, int value) { engine->_messageQueue->addMessageCurrentFrame(message, value, 0); };
        Character &c = pParty->pCharacters[who];
        partyError.clear();
        partyHintOf = button.action; partyHintValue = button.value;
        switch (button.action) {
        case PARTY_CREATE: ctrSegue = false; ctrEndSegue(); partyPage = 0; partyHintOf = PARTY_NOTHING; chosen = -1; pAudioPlayer->playUISound(SOUND_StartMainChoice02); break;
        case PARTY_QUICK: ctrEndSegue(); quickStart(); pAudioPlayer->playUISound(SOUND_StartMainChoice02); send(UIMSG_PlayerCreationClickOK, 0); break;
        case PARTY_WHO: send(UIMSG_PlayerCreation_SelectAttribute, button.value); break;
        case PARTY_PAGE: partyPage = button.value; chosen = -1; pAudioPlayer->playUISound(SOUND_StartMainChoice02); break;
        case PARTY_CLEAR: send(UIMSG_PlayerCreationClickReset, 0); break;
        case PARTY_FACE: send(button.value < 0 ? UIMSG_PlayerCreation_FacePrev : UIMSG_PlayerCreation_FaceNext, who); break;
        case PARTY_VOICE: send(button.value < 0 ? UIMSG_PlayerCreation_VoicePrev : UIMSG_PlayerCreation_VoiceNext, who); break;
        case PARTY_NAME: send(UIMSG_PlayerCreationChangeName, who); break;
        case PARTY_ATTRIBUTE: partySelect(who, button.value); break;
        case PARTY_LESS: case PARTY_MORE: partySelect(who, button.value); if (isMm8()) { send(button.action == PARTY_LESS ? UIMSG_Mm8CreationStatMinus : UIMSG_Mm8CreationStatPlus, button.value); break; } send(button.action == PARTY_LESS ? UIMSG_PlayerCreationClickMinus : UIMSG_PlayerCreationClickPlus, button.action == PARTY_MORE); break;
        case PARTY_CLASS: send(UIMSG_PlayerCreationSelectClass, std::to_underlying(classesToChoose()[button.value])); break;
        case PARTY_SKILL: {
            if (isMm8()) {
                const Skill wanted = mm8PickableSkills(c)[button.value];
                if (!c.pActiveSkills[wanted] && mm8ChosenSkills(c).size() >= 2) partyError = "Two skills are chosen already. Tap one of them to take it back.";
                send(UIMSG_PlayerCreationSelectActiveSkill, button.value);
                break;
            }
            const Skill skill = c.GetSkillIdxByOrder(button.value + 4);
            if (!c.pActiveSkills[skill]) {
                if (c.GetSkillIdxByOrder(3) != SKILL_INVALID) partyError = "Two skills are chosen already. Tap one of them to take it back.";
                send(UIMSG_PlayerCreationSelectActiveSkill, button.value);
            } else send(c.GetSkillIdxByOrder(2) == skill ? UIMSG_PlayerCreationRemoveUpSkill : UIMSG_PlayerCreationRemoveDownSkill, who);
            break;
        }
        case PARTY_OK: {
            extern bool PlayerCreation_Choose4Skills();
            const int points = CharacterCreation_GetUnspentAttributePointCount();
            if (points || (isMm8() ? mm8ChosenSkills(c).size() != 2 : !PlayerCreation_Choose4Skills())) partyError = localization->str(points < 0 ? LSTR_YOU_CANT_SPEND_MORE_THAN_50_POINTS : LSTR_CREATE_PARTY_CANNOT_BE_COMPLETED_UNLESS);
            send(UIMSG_PlayerCreationClickOK, 0);
            break;
        }
        default: break;
        }
        return;
    }
}

void CtrRenderer::drawMm8Party(bool top) {
    GraphicsImage *paper = assets->getIcon("makeme.pcx");
    GUIFont *font = &*assets->pFontCreate, *small = &*assets->pFontSmallnum;
    static constexpr Color GOLD(235, 200, 110), CHOSEN(0, 203, 255), START(255, 255, 0);
    auto tiled = [&](const Recti &from, const Recti &to, Color color = WHITE) {
        for (int y = 0; y < to.h; y += from.h) for (int x = 0; x < to.w; x += from.w) {
            const int w = std::min(from.w, to.w - x), h = std::min(from.h, to.h - y);
            DrawQuad2D(paper, Recti(from.x, from.y, w, h), Recti(to.x + x, to.y + y, w, h), color);
        }
    };
    const Recti dark(228, 222, 200, 186), light(206, 60, 16, 370);
    Character &c = pParty->pCharacters[0];
    auto face = [&](int x, int y) {
        picture(assets->getImage_ColorKey(fmt::format("pc{:02}-01", c.uCurrentFace + 1)), {0, 0, 59, 79}, {x, y, 59, 79}, WHITE);
        GraphicsImage *ring = assets->getImage_ColorKey("selring");
        picture(ring, Recti({}, ring->size()), {x, y, 61, 80}, WHITE);
    };
    const std::vector<Skill> start = mm8StartingSkills(c), chosen = mm8ChosenSkills(c);
    if (top) {
        tiled(dark, {0, 0, 286, 240});
        // The figure, as large as the screen allows. In the game it's 174 x 378.
        box({286, 0, 114, 240}, Color(0, 0, 0));
        for (const Mm8DollPiece &piece : mm8PaperdollPieces(c, {0, 0})) {
            const Sizei size = piece.image->size();
            if (CtrTexture *t = textureOf(piece.image)) C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
            picture(piece.image, Recti({}, size), {288 + piece.position.x * 240 / 378, piece.position.y * 240 / 378, int(size.w) * 240 / 378, int(size.h) * 240 / 378}, WHITE);
        }
        box({286, 0, 1, 240}, Color(120, 128, 122)); box({287, 0, 1, 240}, Color(10, 14, 12));
        write(&*assets->pFontArrus, c.name, 12, 8, GOLD);
        write(&*assets->pFontArrus, localization->className(c.classType), 274, 8, WHITE, 2);
        box({8, 28, 270, 1}, LINE);
        for (int i = 0; i < 2; i++) {
            if (i < int(start.size())) write(font, characterSkillName(c, start[i]), 74 + i * 136, 34, START, 1);
            write(font, i < int(chosen.size()) ? characterSkillName(c, chosen[i]) : localization->str(LSTR_NONE), 74 + i * 136, 52, CHOSEN, 1);
        }
        box({8, 72, 270, 1}, LINE);
        std::string title, text;
        if (!partyError.empty()) text = partyError;
        else if (partyPage == 1 && partyHintOf == PARTY_SKILL) { const std::vector<Skill> all = mm8PickableSkills(c); if (partyHintValue < int(all.size())) { title = characterSkillName(c, all[partyHintValue]); text = localization->skillDescription(all[partyHintValue]); } }
        else if (partyHintOf == PARTY_ATTRIBUTE || partyHintOf == PARTY_LESS || partyHintOf == PARTY_MORE) { const Attribute attribute = static_cast<Attribute>(mm8Attribute); title = localization->attributeName(attribute); text = localization->attributeDescription(attribute); }
        else { title = localization->className(c.classType); text = localization->classDescription(c.classType); }
        write(font, title, 12, 79, HEADER);
        GUIWindow::DrawText(small, {0, 0}, partyError.empty() ? WHITE : Color(255, 120, 100), text, Recti(partyError.empty() ? 0 : 0, 97, 276, 142));
        return;
    }
    picture(assets->getIcon("leather"), {60, 50, 320, 240}, BOTTOM, WHITE);
    if (CtrTexture *t = textureOf(paper)) C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
    for (int x : {0, 260}) picture(paper, {530, 6, 84, 38}, {x, 0, 60, 27}, WHITE);
    picture(paper, {240, 6, 280, 38}, {60, 0, 200, 27}, WHITE);
    if (partyPage == 0) {
        tiled(light, {3, 28, 117, 179});
        outline({3, 28, 117, 179}, Color(20, 28, 26));
        face(31, 32);
        write(font, localization->className(c.classType), 61, 116, WHITE, 1);
        write(font, "Voice", 61, 167, WHITE, 1);
        write(font, fmt::format("{}: {}", localization->str(LSTR_BONUS_1), CharacterCreation_GetUnspentAttributePointCount()), 61, 189, HEADER, 1);
        tiled(dark, {124, 28, 130, 179});
        for (int i = 0; i < 7; i++) {
            const Attribute attribute = static_cast<Attribute>(i);
            write(font, localization->attributeName(attribute), 130, 34 + i * 25, WHITE);
            write(font, fmt::format("{}", c._stats[attribute]), 248, 34 + i * 25, c.GetStatColor(attribute), 2);
        }
    } else {
        std::string line;
        for (Skill skill : start) line += (line.empty() ? "" : ", ") + characterSkillName(c, skill);
        write(font, line, 160, 31, START, 1);
        write(font, "Choose two more", 160, 50, WHITE, 1);
    }
}

// A face in its frame, without the marble around it.
CtrTexture *CtrRenderer::mm6Portrait(int face) {
    static std::map<int, CtrTexture *> all;
    if (const auto known = all.find(face); known != all.end()) { known->second->lastUse = _frame; return known->second; }
    extern std::array<GraphicsImage *, 22> ui_partycreation_portraits;
    GraphicsImage *paper = assets->getIcon("makeme.pcx"), *picture = face >= 0 && face < int(ui_partycreation_portraits.size()) ? ui_partycreation_portraits[face] : nullptr;
    if (!paper || !picture) return nullptr;
    static constexpr int X = 9, Y = 5, W = 78, H = 100, FACE_X = 19 - X, FACE_Y = 12 - Y;
    static constexpr float CX = 47.7f - X, CY = 54.5f - Y, RX = 37.2f, RY = 48.2f;
    try {
        static std::vector<Color> ring;
        if (ring.empty()) { const RgbaImage &from = paper->rgba(); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) ring.push_back(from[Y + y][X + x]); }
        const RgbaImage &from = picture->rgba();
        RgbaImage image = RgbaImage::solid(Color(0, 0, 0, 0), W, H);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            const float dx = (x + 0.5f - CX) / RX, dy = (y + 0.5f - CY) / RY, d = std::sqrt(dx * dx + dy * dy);
            if (d > 1.06f) continue;
            Color c = ring[y * W + x];
            // The oval inside of the frame is where the face goes.
            const float ix = (x + 0.5f - CX) / 32.0f, iy = (y + 0.5f - CY) / 43.0f;
            if (const int fx = x - FACE_X, fy = y - FACE_Y; ix * ix + iy * iy < 1 && fx >= 0 && fy >= 0 && fx < int(from.width()) && fy < int(from.height()) && from[fy][fx].a) c = from[fy][fx];
            c.a = std::clamp((1 - d) * 40 + 0.5f, 0.0f, 1.0f) * 255;
            image[y][x] = c;
        }
        CtrTexture *t = CtrTexture::create(image);
        if (t) { t->lastUse = _frame; all[face] = t; }
        return t;
    } catch (const std::bad_alloc &) { return nullptr; }
}

// As in MM6.exe 0x452C3F: a view from the sky down to the gate, with the beginning of the story on it.
void CtrRenderer::drawSegue(bool top) {
    GraphicsImage *paper = assets->getIcon("makeme.pcx");
    static CtrTexture *sky = nullptr;
    static std::vector<std::string> lines;
    static int length = 0;
    static std::unique_ptr<GUIFont> font;
    if (!segueStart) { segueStart = svcGetSystemTick(); pAudioPlayer->MusicPlayTrack(static_cast<MusicId>(10)); ctrMusicShare(0.5f); pAudioPlayer->playDataSound(static_cast<SoundId>(999), SOUND_MODE_UI); } // The narrator.
    if (top) {
        if (!sky) {
            sky = reduced("seg_scrl.pcx", {56, 0, 400, 900}, 400, 900);
            font = GUIFont::LoadFont("quick.fnt");
            lines.clear();
            Blob text = pIcons_LOD->LoadCompressedTexture("intro.str");
            std::string line, word;
            auto finishWord = [&] { if (word.empty()) return; if (!line.empty() && width(&*font, line + " " + word) > 372) { lines.push_back(line); line.clear(); } line += (line.empty() ? "" : " ") + word; word.clear(); };
            for (char c : text.str()) if (!c || c == '\n') { finishWord(); lines.push_back(line); line.clear(); } else if (c == ' ') finishWord(); else if (c != '\r') word += c;
            finishWord(); lines.push_back(line);
            while (!lines.empty() && lines.back().empty()) lines.pop_back();
            length = 6; for (const std::string &l : lines) length += l.empty() ? (font->GetHeight() - 3) / 2 : font->GetHeight() - 3;
        }
        if (!sky) return;
        sky->lastUse = _frame;
        const float seconds = (svcGetSystemTick() - segueStart) / float(SYSCLOCK_ARM11);
        constexpr float SPOKEN = 77; // Seconds. What is being read stays around the middle of the screen.
        const int most = 900 - 240, y = std::clamp(int(seconds < SPOKEN ? length * seconds / SPOKEN - 105 : length - 105 + (seconds - SPOKEN) * 18), 0, most);
        drawTexture(sky, {0, -y, 400, 900});
        const int height = font->GetHeight() - 3;
        for (int i = 0, at = 6 - y; i < int(lines.size()); i++, at += lines[i - 1].empty() ? height / 2 : height)
            if (at > -30 && at < 240 && !lines[i].empty()) font->DrawTextLine(lines[i], Color(236, 230, 156), colorTable.Black, {14, at});
        return;
    }
    for (int x = 0; x < 320; x += 140) DrawQuad2D(paper, Recti(12 + 158 * (x / 140), 126, std::min(140, 320 - x), 220), Recti(x, 0, std::min(140, 320 - x), 220), WHITE);
    for (int x = 0; x < 320; x += 140) DrawQuad2D(paper, Recti(12 + 158 * (x / 140), 326, std::min(140, 320 - x), 20), Recti(x, 220, std::min(140, 320 - x), 20), WHITE);
    drawLogo({8, 16, 304, 72});
    GraphicsImage *buttons = assets->getIcon("segue_bg.pcx");
    const bool held = CtrPanel::touched;
    for (const PartyButton &button : partyButtons()) {
        const bool quick = button.action == PARTY_QUICK, pressed = held && button.screen.contains(CtrPanel::stylus);
        DrawQuad2D(buttons, Recti(quick ? 346 : 71, 431, 222, 44), button.screen, pressed ? Color(170, 165, 150) : WHITE);
    }
}

void CtrRenderer::drawMm6Party(bool top) {
    GraphicsImage *paper = assets->getIcon("makeme.pcx");
    extern std::array<GraphicsImage *, 9> ui_partycreation_class_icons;
    GUIFont *font = &*assets->pFontCreate, *small = &*assets->pFontSmallnum;
    static constexpr Color GOLD(235, 200, 110), GREEN(0, 255, 0), POST(150, 146, 136);
    const int who = partyMember();
    Character &c = pParty->pCharacters[who];
    // Green marble: four different pieces of 140 x 220.
    auto green = [&](int piece, int u, int v, const Recti &to) { DrawQuad2D(paper, Recti(12 + 158 * piece + u, 126 + v, to.w, to.h), to, WHITE); };
    if (!top) {
        green(0, 0, 0, {0, 0, 122, 220}); green(0, 0, 100, {0, 220, 122, 20});
        green(1, 0, 0, {122, 0, 140, 220}); green(1, 0, 100, {122, 220, 140, 20});
        green(3, 40, 0, {262, 0, 58, 220}); green(3, 40, 100, {262, 220, 58, 20});
        if (partyPage == 0) {
            box({122, 28, 1, 179}, POST);
            if (CtrTexture *t = mm6Portrait(c.uCurrentFace)) drawTexture(t, {22, 29, t->size.w, t->size.h});
            if (GraphicsImage *icon = ui_partycreation_class_icons[std::to_underlying(c.classType) / 4]) DrawQuad2D(icon, {24 - int(icon->width()) / 2 + 2, 181 - int(icon->height()) / 2});
            write(font, localization->className(c.classType), 84, 160, WHITE, 1);
            write(font, localization->str(LSTR_BONUS_1), 84, 176, HEADER, 1);
            write(font, fmt::format("{}", CharacterCreation_GetUnspentAttributePointCount()), 84, 191, HEADER, 1);
            const int values[] = {c.GetActualMight(), c.GetActualIntelligence(), c.GetActualPersonality(), c.GetActualEndurance(), c.GetActualAccuracy(), c.GetActualSpeed(), c.GetActualLuck()};
            for (int i = 0; i < 7; i++) {
                const Attribute attribute = static_cast<Attribute>(i);
                write(font, localization->attributeName(attribute), 130, 34 + i * 25, c.GetStatColor(attribute));
                write(font, fmt::format("{}", values[i]), 248, 34 + i * 25, c.GetStatColor(attribute), 2);
            }
        } else {
            write(font, localization->str(LSTR_CLASS), 160, 31, HEADER, 1);
            write(font, fmt::format("{}: {}, {} + 2", localization->str(LSTR_SKILLS), partySkillName(c.GetSkillIdxByOrder(0)), partySkillName(c.GetSkillIdxByOrder(1))), 160, 113, HEADER, 1);
        }
        return;
    }
    std::string title, text;
    if (!partyError.empty()) text = partyError;
    else if (partyHintOf == PARTY_CLASS) { title = localization->className(c.classType); text = localization->classDescription(c.classType); }
    else if (partyHintOf == PARTY_SKILL) { if (const Skill skill = c.GetSkillIdxByOrder(partyHintValue + 4); skill != SKILL_INVALID) { title = localization->skillName(skill); text = localization->skillDescription(skill); } }
    else { const Attribute attribute = static_cast<Attribute>(partyAttribute()); title = localization->attributeName(attribute); text = localization->attributeDescription(attribute); }
    auto wrap = [&](int most) {
        std::vector<std::string> lines(1);
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find_first_of(" \n", at), text.size());
            const std::string word = text.substr(at, end - at);
            if (!word.empty()) { if (!lines.back().empty() && width(small, lines.back() + " " + word) > most) lines.emplace_back(); lines.back() += (lines.back().empty() ? "" : " ") + word; }
            at = end + 1;
        }
        return lines;
    };
    const Color ink = partyError.empty() ? WHITE : Color(255, 120, 100);
    static constexpr Color DARK(20, 24, 22);
    // The flames, each of them has 30 pictures. Only what's inside of their frames, as the rest is the edge of a larger panel.
    const int frame = svcGetSystemTick() / (SYSCLOCK_ARM11 / 15) % 30 + 1;
    auto flames = [&](int y) {
        const Recti left(8, y, 24, 63), right(368, y, 24, 63);
        DrawQuad2D(assets->getIcon(fmt::format("fl{}", frame)), Recti(2, 15, 24, 63), left, WHITE);
        DrawQuad2D(assets->getIcon(fmt::format("fr{}", frame)), Recti(9, 16, 24, 63), right, WHITE);
        for (const Recti &r : {left, right}) { outline({r.x - 1, r.y - 1, r.w + 2, r.h + 2}, DARK); outline({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, POST); }
    };

    if (const std::vector<std::string> lines = wrap(278); wrap(316).size() > 6) { // Too much for the space below the others, so it's only about this one.
        for (int i = 0; i < 3; i++) { green(i, 0, 0, {i * 140, 0, std::min(140, 400 - i * 140), 220}); green(i, 0, 100, {i * 140, 220, std::min(140, 400 - i * 140), 20}); }
        if (CtrTexture *t = mm6Portrait(c.uCurrentFace)) drawTexture(t, {11, 6, t->size.w, t->size.h});
        marble({4, 107, 94, 19}, WHITE);
        write(font, c.name, 51, 109, GOLD, 1);
        write(font, localization->className(c.classType), 51, 128, HEADER, 1);
        DrawQuad2D(assets->getIcon(fmt::format("fl{}", frame)), Recti(2, 15, 24, 63), Recti(16, 160, 24, 63), WHITE);
        DrawQuad2D(assets->getIcon(fmt::format("fr{}", frame)), Recti(9, 16, 24, 63), Recti(62, 160, 24, 63), WHITE);
        for (const int x : {16, 62}) { outline({x - 1, 159, 26, 65}, DARK); outline({x - 2, 158, 28, 67}, POST); }
        box({102, 0, 1, 240}, DARK); box({103, 0, 1, 240}, POST);
        write(font, title, 112, 8, HEADER);
        const int step = std::min(14, 206 / std::max(1, int(lines.size())));
        for (int i = 0; i < int(lines.size()); i++) write(small, lines[i], 112, 28 + i * step, ink);
        return;
    }

    static constexpr int ROW = 139; // Below it, the flames with the explanation between them.
    for (int i = 0; i < 4; i++) {
        Character &one = pParty->pCharacters[i];
        const int x = i * 100, middle = x + 50;
        green(i, 20, 0, {x, 0, 100, ROW});
        if (i == who) box({x, 0, 100, ROW}, Color(235, 200, 110, 26));
        if (CtrTexture *t = mm6Portrait(one.uCurrentFace)) drawTexture(t, {middle - 39, 1, t->size.w, t->size.h});
        marble({x + 3, 101, 94, 19}, i == who ? Color(255, 255, 255) : Color(200, 200, 200));
        write(font, one.name, middle, 103, i == who ? GOLD : WHITE, 1);
        write(font, localization->className(one.classType), middle, 121, HEADER, 1);
    }
    for (int i = 1; i < 4; i++) { box({i * 100 - 1, 0, 1, ROW}, DARK); box({i * 100, 0, 1, ROW}, POST); }
    outline({who * 100 + 1, 0, 99, ROW}, GOLD);
    for (int i = 0; i < 3; i++) green(i, 0, 100, {i * 140, ROW, std::min(140, 400 - i * 140), 240 - ROW});
    box({0, ROW, 400, 1}, POST); box({0, ROW + 1, 400, 1}, DARK);
    flames(ROW + 20);
    const std::vector<std::string> lines = wrap(316);
    int y = title.empty() ? ROW + 12 : ROW + 6;
    if (!title.empty()) { write(font, title, 42, y, HEADER); y += 18; }
    for (const std::string &line : lines) { write(small, line, 42, y, ink); y += 12; }
}

void CtrRenderer::drawParty(bool top) {
    static u64 touchedAt = 0;
    if (!CtrPanel::touched) touchedAt = 0; else if (!touchedAt) touchedAt = svcGetSystemTick();
    partyHeld = touchedAt && svcGetSystemTick() - touchedAt > 350 * CPU_TICKS_PER_MSEC;
    extern std::array<GraphicsImage *, 22> ui_partycreation_portraits;
    extern std::array<GraphicsImage *, 9> ui_partycreation_class_icons;
    GraphicsImage *paper = assets->getIcon("makeme.pcx"); // The original window.
    if (!paper) return;
    if (isMm8()) { drawMm8Party(top); if (!top) drawPartyButtons(); return; }
    if (isMm6() && ctrSegue) { drawSegue(top); return; }
    if (isMm6()) { drawMm6Party(top); if (!top) drawPartyButtons(); return; }
    GUIFont *font = &*assets->pFontCreate;
    static constexpr Color GOLD(235, 200, 110), GREEN(0, 255, 0), AQUA(0, 247, 247);
    auto tiled = [&](const Recti &from, const Recti &to) {
        for (int y = 0; y < to.h; y += from.h) for (int x = 0; x < to.w; x += from.w) {
            const int w = std::min(from.w, to.w - x), h = std::min(from.h, to.h - y);
            DrawQuad2D(paper, Recti(from.x, from.y, w, h), Recti(to.x + x, to.y + y, w, h), WHITE);
        }
    };
    auto face = [&](Character &c, int x, int y) {
        if (isMm6()) {
            DrawQuad2D(paper, Recti(9, 5, 69, 92), Recti(x + 1, y, 69, 92), WHITE);
            DrawQuad2D(ui_partycreation_portraits[c.uCurrentFace], {x + 11, y + 7});
            return;
        }
        DrawQuad2D(paper, Recti(20, 31, 53, 87), Recti(x + 9, y + 2, 53, 87), WHITE); // The oval, without the arrows next to it.
        DrawQuad2D(paper, Recti(12, 47, 70, 54), Recti(x + 1, y + 18, 70, 54), WHITE);
        DrawQuad2D(ui_partycreation_portraits[c.uCurrentFace], {x + 6, y + 6});
    };
    const Recti dark = isMm6() ? Recti(12, 126, 140, 220) : Recti(12, 150, 140, 140), light = isMm6() ? Recti(88, 30, 58, 62) : Recti(92, 36, 56, 70);
    const int who = partyMember();
    if (top) {
        tiled(dark, TOP);
        for (int i = 0; i < 4; i++) {
            Character &c = pParty->pCharacters[i];
            const int x = i * 100;
            tiled(light, {x + 1, 1, 98, 92});
            face(c, x + 1, 1);
            GraphicsImage *icon = ui_partycreation_class_icons[std::to_underlying(c.classType) / 4];
            if (icon) picture(icon, Recti({}, icon->size()), {x + 67, 30, 31, 34}, WHITE);
            marble({x + 1, 93, 98, 20}, i == who ? Color(140, 140, 140) : Color(200, 200, 200));
            if (i) { box({x - 1, 0, 1, 196}, Color(150, 146, 136)); box({x, 0, 1, 196}, Color(24, 24, 24)); }
        }
        for (int i = 0; i < 4; i++) {
            Character &c = pParty->pCharacters[i];
            const int middle = i * 100 + 50;
            write(font, c.name, middle, 95, i == who ? GOLD : WHITE, 1);
            if (!isMm6()) write(font, c.GetRaceName(), middle, 114, HEADER, 1);
            write(font, localization->className(c.classType), middle, isMm6() ? 121 : 127, HEADER, 1);
            for (int k = 0; k < 4; k++) {
                const Skill skill = c.GetSkillIdxByOrder(k);
                write(font, skill == SKILL_INVALID ? "- - -" : partySkillName(skill), middle, 142 + k * 13, skill == SKILL_INVALID ? AQUA : k < 2 ? WHITE : GREEN, 1);
            }
        }
        outline({who * 100 + 1, 0, 98, 196}, GOLD);
        box({0, 196, 400, 1}, Color(150, 146, 136));
        std::string title, text;
        Character &c = pParty->pCharacters[who];
        if (!partyError.empty()) text = partyError;
        else if (partyHintOf == PARTY_CLASS) { title = localization->className(c.classType); text = localization->classDescription(c.classType); }
        else if (partyHintOf == PARTY_SKILL) { if (const Skill skill = c.GetSkillIdxByOrder(partyHintValue + 4); skill != SKILL_INVALID) { title = localization->skillName(skill); text = localization->skillDescription(skill); } }
        else { const Attribute attribute = static_cast<Attribute>(partyAttribute()); title = localization->attributeName(attribute); text = localization->attributeDescription(attribute); }
        GUIFont *small = &*assets->pFontSmallnum;
        const bool reading = partyError.empty() && partyHeld && (partyHintOf == PARTY_CLASS || partyHintOf == PARTY_SKILL || partyHintOf == PARTY_ATTRIBUTE);
        if (reading) { // All of it, for as long as it's touched.
            tiled(dark, {0, 114, 400, 126});
            write(font, title, 8, 117, HEADER);
            GUIWindow::DrawText(small, {0, 0}, WHITE, text, Recti(8, 133, 386, 107));
            return;
        }
        if (!partyError.empty()) { GUIWindow::DrawText(small, {0, 0}, Color(255, 120, 100), text, Recti(6, 200, 390, 40)); return; }
        write(font, title, 6, 199, HEADER);
        write(small, "Hold the stylus on it to read all of it.", 394, 200, LINE, 2);
        // As many words as fit into two lines.
        int lines = 0; std::string line;
        for (size_t at = 0; at < text.size() && lines < 2;) {
            const size_t end = std::min(text.find(' ', at), text.size());
            const std::string word = text.substr(at, end - at);
            if (width(small, line + " " + word + "...") > 386) { if (++lines == 2) { line += "..."; write(small, line, 6, 226, WHITE); line.clear(); break; } write(small, line, 6, 213, WHITE); line.clear(); }
            if (!word.empty()) line += (line.empty() ? "" : " ") + word;
            at = end + 1;
        }
        if (!line.empty()) write(small, line, 6, 213 + 13 * lines, WHITE);
        return;
    }
    tiled(dark, BOTTOM);
    Character &c = pParty->pCharacters[who];
    if (partyPage == 0) {
        tiled(light, {3, 28, 117, 179});
        face(c, 26, 27);
        write(font, isMm6() ? std::string(localization->className(c.classType)) : fmt::format("{} {}", c.GetRaceName(), localization->className(c.classType)), 61, 119, WHITE, 1);
        write(font, fmt::format("{}: {}", localization->str(LSTR_BONUS_1), CharacterCreation_GetUnspentAttributePointCount()), 61, isMm6() ? 176 : 189, HEADER, 1);
        const int values[] = {c.GetActualMight(), c.GetActualIntelligence(), c.GetActualPersonality(), c.GetActualEndurance(), c.GetActualAccuracy(), c.GetActualSpeed(), c.GetActualLuck()};
        for (int i = 0; i < 7; i++) {
            const Attribute attribute = static_cast<Attribute>(i);
            write(font, localization->attributeName(attribute), 130, 34 + i * 25, c.GetStatColor(attribute));
            write(font, fmt::format("{}", values[i]), 248, 34 + i * 25, c.GetStatColor(attribute), 2);
        }
    } else {
        write(font, localization->str(LSTR_CLASS), 160, 28, HEADER, 1);
        write(font, fmt::format("{}: {}, {} + 2", localization->str(LSTR_SKILLS), partySkillName(c.GetSkillIdxByOrder(0)), partySkillName(c.GetSkillIdxByOrder(1))), 160, 117, HEADER, 1);
    }
    drawPartyButtons();
}

void CtrRenderer::drawPartyButtons() {
    GUIFont *font = &*assets->pFontCreate;
    static constexpr Color GOLD(235, 200, 110), GREEN(0, 255, 0), AQUA(0, 247, 247);
    const bool held = CtrPanel::touched;
    const std::vector<PartyButton> all = partyButtons();
    for (int pass = 0; pass < 2; pass++) for (const PartyButton &button : all) { // Text afterwards, as every change of the texture takes time.
        const Recti &r = button.screen;
        if (button.action == PARTY_ATTRIBUTE) { if (button.active) outline(r, GOLD); continue; }
        const bool pressed = held && r.contains(CtrPanel::stylus);
        if (!pass) { marble(r, pressed ? Color(120, 108, 80) : button.active ? Color(140, 140, 140) : Color(200, 200, 200)); continue; }
        write(font, button.label, r.x + r.w / 2, r.y + (r.h - 14) / 2 - 1 + pressed, !button.active ? WHITE : button.action == PARTY_CLASS ? AQUA : button.action == PARTY_SKILL ? GREEN : GOLD, 1);
    }
}

#include "CtrSix.inl"
#include "CtrHall.inl"

std::vector<CtrSideText> ctrSideTexts;
bool ctrSideInput = false;
static std::vector<PartyButton> hallPartyButtons() { return CtrRenderer::Hall::partyChoices(); }

void CtrRenderer::drawSixTalk() { // While somebody outside says something.
    Six six{*this};
    const CtrPanelButton &go = CtrPanel::buttons()[0];
    six.inset({150, 10, 154, 60}, Six::STONE, true);
    const std::string place = pMapTable->pInfos[engine->_currentLoadedMapId].name;
    const CivilTime time = pParty->GetPlayingTime().toCivilTime();
    GUIFont *font = six.fitting(place, 146, {&*assets->pFontArrus, &*assets->pFontCreate, &*assets->pFontSmallnum});
    write(font, place, 227, 18, SIX_GOLD, 1);
    write(&*assets->pFontCreate, fmt::format("{} {}:{:02} {}", std::string(localization->dayName(time.dayOfWeek - 1)).substr(0, 3), time.hourAmPm, time.minute, localization->amPm(time.isPm)), 227, 41, WHITE, 1);
    six.plate(go.screen, go.label);
    drawMm6Supplies();
}

void CtrRenderer::drawSixGuide() { Six{*this}.guide(); }
void CtrRenderer::drawSixSpell(SpellId spell) { Six{*this}.spell(spell); }
void CtrRenderer::drawSixLoading(std::string_view tip) { Six{*this}.loading(tip); }
std::vector<CtrPanelPart> CtrRenderer::sixParts(int layout) { return Six::parts(CtrPanelLayout(layout)); }

std::span<const CtrPanelPart> CtrPanel::pageParts() {
    {
        static std::vector<CtrPanelPart> parts;
        parts = isMm6() ? CtrRenderer::sixParts(layout()) : CtrRenderer::hallParts(layout());
        if (!parts.empty()) return parts;
    }
    switch (layout()) {
    case LAYOUT_SAVES: return savesParts();
    case LAYOUT_STATS: return statsParts();
    case LAYOUT_SKILLS: return skillParts();
    case LAYOUT_INVENTORY: return inventoryParts();
    case LAYOUT_TITLE: if (isMm6() || isMm8()) return paintedTitleParts(); return titleParts;
    case LAYOUT_PARTY: {
        static std::vector<CtrPanelPart> parts;
        parts.clear();
        for (const PartyButton &button : partyButtons()) if (button.action != PARTY_ATTRIBUTE) parts.push_back({{0, 0, 1, 1}, button.screen}); // See `partyTouch`.
        return parts;
    }
    case LAYOUT_CHEST: case LAYOUT_SHOP: case LAYOUT_BOOKS: case LAYOUT_AWARDS: case LAYOUT_REST: case LAYOUT_QUICK: case LAYOUT_OPTIONS: case LAYOUT_CREDITS: {
        static std::vector<CtrPanelPart> parts;
        parts.clear();
        if (layout() == LAYOUT_OPTIONS) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) // The sliders themselves.
            if ((button->msg == UIMSG_ChangeSoundVolume || button->msg == UIMSG_ChangeMusicVolume || button->msg == UIMSG_ChangeVoiceVolume || button->msg == UIMSG_ChangeGammaLevel) && !button->msg_param)
                parts.push_back({{button->rect.x, button->rect.y, 172, 17}, {113, sliderY(button->msg), 172, 24}});
        const CtrPanelLayout l = layout();
        if (l == LAYOUT_CHEST || l == LAYOUT_SHOP) {
            for (int i = 0, n = ctrHeroes(), h = 204 / std::max(n, 4); i < n; i++) parts.push_back({ctrPortrait(i), {297 - h * 2 / 5, i * h, h * 4 / 5, h - 1}});
            parts.push_back(goods());
        } else if (l == LAYOUT_AWARDS || l == LAYOUT_QUICK) {
            for (int i = 0, n = ctrHeroes(), w = 320 / std::max(n, 4); i < n; i++) { const Recti p = ctrPortrait(i); const int pw = std::min(p.w, w - 4); parts.push_back({p, {i * w + (w - pw) / 2, 8, pw, p.h * pw / p.w}}); }
            if (l == LAYOUT_AWARDS) for (const CtrPanelPart &tab : tabParts()) parts.push_back(tab);
        }
        for (const CtrRenderer::Slab &slab : CtrRenderer::slabs()) { // A tap near the edge is still inside.
            const Recti &r = slab.canvas;
            parts.push_back({{r.x + r.w / 4, r.y + r.h / 4, std::max(1, r.w / 2), std::max(1, r.h / 2)}, slab.screen});
        }
        return parts;
    }
    default: return {};
    }
}

bool CtrRenderer::drawPage() {
    if (CtrPanel::layout() == LAYOUT_OPTIONS && !_menuTop) _menuTop = reduced("mm6title.pcx", isMm6() ? MM6_TOP : Recti(0, 0, 640, 384), 400, 240);
    const CtrPanelLayout layout = CtrPanel::layout();
    if (layout < LAYOUT_SAVES || !assets) { ctrSideText = nullptr; return false; }
    if (layout == LAYOUT_SAVES && !isMm6() && !isMm8() && !_title) _title = reduced("title.pcx", {0, 0, 492, 369}, 400, 300);
    if (_title) { _title->lastUse = _frame; C3D_TexSetFilter(&_title->tex, GPU_LINEAR, GPU_LINEAR); }
    ctrSideText = nullptr;
    auto drawChosen = [&] {
        if (CtrPanel::chosen >= 0) if (const std::vector<Recti> choices = CtrPanel::choices(); CtrPanel::chosen < int(choices.size())) onScreen(_bottom, false, [&] {
            Recti r = choices[CtrPanel::chosen];
            if (layout == LAYOUT_TITLE && (isMm6() || isMm8())) return; // Has been drawn already.
            if (layout == LAYOUT_TITLE && CtrPanel::chosen >= 2) { // The game has pictures for that.
                static constexpr const char *lit[] = {"title_new", "title_load", "title_cred", "title_exit"};
                DrawQuad2D(assets->getIcon(lit[CtrPanel::chosen - 2]), {495 - 374, 172 + (CtrPanel::chosen - 2) * 55 - 144});
                return;
            }
            if (layout == LAYOUT_OPTIONS && pGUIWindow_CurrentMenu->eWindowType == WindowType::WINDOW_GameMenu) return;
            if (isMm6() && Six::isOval(r)) { ring(Rectf(r.x + r.w / 2 - 31, r.y + r.h / 2 - 15, 62, 30), 2.2f, Color(255, 245, 200)); return; }
            for (int i = 0; i < 2; i++) outline({r.x + i, r.y + i, r.w - 2 * i, r.h - 2 * i}, i ? Color(255, 235, 170) : Color(120, 90, 40));
        });
    };
    for (bool top : {false, true}) {
        if (top) drawChosen(); // Before the other screen's turn.
        if (isMm6() ? Six{*this}.page(layout, top) : Hall{*this}.page(layout, top)) continue;
        onScreen(top ? _top : _bottom, true, [&] {
            switch (layout) {
            case LAYOUT_SAVES: drawSaves(top); break;
            case LAYOUT_STATS: drawStats(top); break;
            case LAYOUT_SKILLS: drawSkills(top); break;
            case LAYOUT_INVENTORY: drawInventory(top); break;
            case LAYOUT_TITLE: drawTitleMenu(top); break;
            case LAYOUT_CHEST: case LAYOUT_SHOP: drawGoods(top); break;
            case LAYOUT_BOOKS: drawBooks(top); break;
            case LAYOUT_AWARDS: drawAwards(top); break;
            case LAYOUT_REST: drawRest(top); break;
            case LAYOUT_PARTY: drawParty(top); break;
            case LAYOUT_QUICK: drawQuickReference(top); break;
            case LAYOUT_OPTIONS: drawOptions(top); break;
            case LAYOUT_CREDITS: drawCredits(top); break;
            default: break;
            }
        });
        const std::span<const CtrPanelPart> all = CtrPanel::pageParts();
        if (top) {
            const bool map = layout == LAYOUT_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WindowType::WINDOW_MapsBook;
            const CtrPanelPart part = layout == LAYOUT_BOOKS && isMm8() ? map ? CtrPanelPart{{84, 12, 400, 384}, {75, 0, 250, 240}} : CtrPanelPart{{76, 56, 400, 240}, TOP}
                : layout == LAYOUT_BOOKS ? map ? isMm6() ? CtrPanelPart{{8, 8, 400, 324}, {52, 0, 296, 240}} : CtrPanelPart{{8, 8, 400, 344}, {60, 0, 280, 240}} : CtrPanelPart{{6, 8, 400, 240}, TOP}
                : layout == LAYOUT_AWARDS ? isMm8() ? CtrPanelPart{{8, 34, 400, 240}, TOP} : CtrPanelPart{{12, 13, 400, 240}, TOP} : isMm8() ? CtrPanelPart{{378, 156, 187, 128}, {106, 109, 187, 128}} : isMm6() ? CtrPanelPart{{271, 163, 177, 118}, {111, 114, 177, 118}} : CtrPanelPart{{256, 154, 190, 128}, {105, 109, 190, 128}};
            if (layout == LAYOUT_AWARDS && (isMm6() || isMm8())) { // Its two fields, each of them with all of its frame.
                static constexpr CtrPanelPart fields[] = {{{19, 16, 392, 17}, {4, 5, 392, 17}}, {{19, 43, 392, 206}, {4, 30, 392, 206}}};
                static constexpr CtrPanelPart fields8[] = {{{17, 35, 392, 17}, {4, 5, 392, 17}}, {{17, 65, 392, 206}, {4, 30, 392, 206}}};
                fromCanvas(isMm8() ? fields8 : fields, WHITE);
                onScreen(_top, false, [&] { for (const CtrPanelPart &field : fields) { const Recti &r = field.screen; outline({r.x - 1, r.y - 1, r.w + 2, r.h + 2}, Color(16, 16, 16)); outline({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, Color(150, 146, 136)); } });
                continue;
            }
            if (layout == LAYOUT_BOOKS && isMm8()) { drawMm8Page(map); continue; }
            if (layout == LAYOUT_BOOKS && isMm6()) { if (map) drawMm6Map(); else drawMm6Page(); continue; }
            if (layout == LAYOUT_BOOKS || layout == LAYOUT_AWARDS || layout == LAYOUT_REST) fromCanvas({&part, 1}, WHITE);
            if (layout == LAYOUT_REST && isMm6()) onScreen(_top, false, [&] { const Recti &r = part.screen; outline({r.x - 1, r.y - 1, r.w + 2, r.h + 2}, Color(16, 16, 16)); outline({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, Color(150, 146, 136)); });
            // Paper instead of the lower ends of ornaments, most of which are further up.
            static constexpr CtrPanelPart quests[] = {{{404, 56, 32, 24}, {14, 0, 32, 24}}}, notes[] = {{{404, 56, 66, 10}, {30, 0, 66, 10}}}, story[] = {{{428, 56, 34, 10}, {14, 0, 34, 10}}, {{440, 56, 13, 10}, {48, 0, 13, 10}}, {{440, 56, 11, 4}, {61, 0, 11, 4}}};
            if (layout == LAYOUT_BOOKS && isMm8() && !map) {
                const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
                fromCanvas(type == WindowType::WINDOW_AutonotesBook ? std::span<const CtrPanelPart>(notes) : type == WindowType::WINDOW_JournalBook ? std::span<const CtrPanelPart>(story) : std::span<const CtrPanelPart>(quests), WHITE);
            }
            continue;
        }
        if (layout == LAYOUT_CHEST || layout == LAYOUT_SHOP) fromCanvas(all.first(std::min<size_t>(all.size(), ctrHeroes() + 1)), WHITE);
        if (layout == LAYOUT_AWARDS || layout == LAYOUT_QUICK) fromCanvas(all.first(std::min<size_t>(all.size(), ctrHeroes())), WHITE);
        if (layout == LAYOUT_CHEST && pParty->pPickedItem.itemId != ITEM_NULL) onScreen(_bottom, false, [&] {
            const Item &held = pParty->pPickedItem;
            GraphicsImage * icon = assets->getIcon(held.GetIconName());
            const Pointi at = CtrPanel::stylus.x < 0 ? Pointi(130, 100) : CtrPanel::stylus, offset = mouse->pickedItemOffset;
            picture(icon, Recti({}, icon->size()), inSight({at.x + offset.x * 3 / 5, at.y + offset.y * 3 / 5, int(icon->width()) * 3 / 5, int(icon->height()) * 3 / 5}), held.IsBroken() ? Color(255, 0, 0) : !held.IsIdentified() ? Color(0, 255, 0) : WHITE);
        });
        if (layout != LAYOUT_INVENTORY) continue;
        std::span<const CtrPanelPart> parts = inventoryParts();
        fromCanvas(parts.subspan(current_screen_type == SCREEN_CASTING ? 0 : 4, ctrHeroes() + 2), WHITE); // Portraits, the grid, and the figure.
        const Item &item = pParty->pPickedItem;
        const bool rings = ringscreenactive();
        if (item.itemId == ITEM_NULL && !rings) continue;
        onScreen(_bottom, false, [&] {
            if (rings && ui_character_inventory_magnification_glass) DrawQuad2D(ui_character_inventory_magnification_glass, {288, 172});
            if (item.itemId == ITEM_NULL) return;
            GraphicsImage * icon = assets->getIcon(item.GetIconName()); // Under the stylus.
            const Pointi at = CtrPanel::stylus.x < 0 ? Pointi(112, 72) : CtrPanel::stylus, offset = mouse->pickedItemOffset;
            picture(icon, Recti({}, icon->size()), inSight({at.x + offset.x / 2, at.y + offset.y / 2, int(icon->width()) / 2, int(icon->height()) / 2}), item.IsBroken() ? Color(255, 0, 0) : !item.IsIdentified() ? Color(0, 255, 0) : WHITE);
        });
    }
    sideText.clear();
    ctrSideText = layout == LAYOUT_SHOP ? &sideText : nullptr; // For the next picture.
    return true;
}

std::string ctrTalkText;
int ctrTalkFrame = -10;

// What somebody says, over the picture. The circle pad scrolls if it's long.
void CtrRenderer::drawMm6Footer() { // The bar at the bottom of the game's own screen. What's in its middle is left out.
    GraphicsImage *bar = assets->getImage_Solid("footer");
    const int w = bar->width();
    DrawQuad2D(bar, Recti(0, 0, 200, 24), Recti(0, 216, 200, 24), WHITE); DrawQuad2D(bar, Recti(w - 200, 0, 200, 24), Recti(200, 216, 200, 24), WHITE);
    box({14, 219, 372, 17}, Color(0, 0, 0, 115));
}

void CtrRenderer::drawTalk() {
    GraphicsImage *talkStone = assets->getIcon("leather");
    if (CtrPanel::frame - ctrTalkFrame > 1 || ctrTalkText.empty() || !talkStone) return;
    static std::string shown, lines;
    static int height = 0, lastFrame = 0;
    static float at = 0;
    GUIFont *font = &*assets->pFontArrus;
    static constexpr int INDENT = 9, WIDTH = 392;
    if (shown != ctrTalkText || CtrPanel::frame - lastFrame > 2) {
        shown = ctrTalkText;
        lines = font->WrapText(shown, WIDTH, INDENT);
        height = font->CalcTextHeight(shown, WIDTH, INDENT) + 14;
        at = 0;
    }
    const float step = std::clamp(CtrPanel::frame - lastFrame, 0, 3) * 3;
    lastFrame = CtrPanel::frame;
    if ((current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG || !isMm6()) && lines.find('\n') == lines.npos && font->GetLineWidth(lines) < 356) return onScreen(_top, false, [&] { if (isMm6()) { drawMm6Footer(); write(font, shown, 22, 219, WHITE); } else { drawHallFooter(); write(font, shown, 12, 219, WHITE); } });
    if (hidKeysHeld() & KEY_CPAD_DOWN) at += step;
    if (hidKeysHeld() & KEY_CPAD_UP) at -= step;
    const int most = std::max(0, height - 236), top = std::max(4, 240 - height);
    at = std::clamp(at, 0.0f, float(most));
    onScreen(_top, false, [&] {
        const Sizei stone = talkStone->size();
        for (int y = top; y < 240; y += stone.h) for (int x = 0; x < 400; x += stone.w) {
            const int w = std::min(stone.w, 400 - x), h = std::min(stone.h, 240 - y);
            DrawQuad2D(talkStone, Recti(0, 0, w, h), Recti(x, y, w, h), WHITE);
        }
        font->DrawText(Recti(0, 0, WIDTH, 480), {INDENT, top + 5 - int(at)}, WHITE, lines, 0, Color(0, 0, 0));
        if (_591428_endcap) { // Both of its ends.
            const Sizei cap = _591428_endcap->size();
            DrawQuad2D(_591428_endcap, Recti(0, 0, 200, cap.h), Recti(0, top - 4, 200, cap.h), WHITE);
            DrawQuad2D(_591428_endcap, Recti(cap.w - 200, 0, 200, cap.h), Recti(200, top - 4, 200, cap.h), WHITE);
        }
        if (most - at > 2) { // An arrow says that there's more.
            const int down = _frame / 20 % 2 * 2;
            for (int edge = 1; edge >= 0; edge--) for (int row = 0; row < 8; row++) {
                const int half = 9 - row + edge;
                box(Recti(384 - half, 226 + down + row - edge, half * 2, 1 + 2 * edge), edge ? Color(30, 15, 5) : Color(255, 220, 130));
            }
        }
    });
}

// The status bar: messages everywhere, and what the pointer is at in the world.
static int _statusScreen = -1;
void CtrRenderer::drawStatus() {
    CTR_PROFILE("P-Status");
    const std::string text = engine->_statusBar->get();
    const bool world = current_screen_type == SCREEN_GAME && CtrPanel::layout() != LAYOUT_NONE;
    if (current_screen_type == SCREEN_MENU || current_screen_type == SCREEN_OPTIONS || current_screen_type == SCREEN_BOOKS) { if (_statusScreen != int(current_screen_type)) engine->_statusBar->clearEvent(); } // About what was before.
    _statusScreen = int(current_screen_type);
    engine->_statusBar->update();
    extern bool isHoldingMouseRightButton();
    if (CtrPanel::aiming()) return; // The line below says what the buttons do. What's under the cross is another matter.
    if (current_screen_type == SCREEN_GAME && isHoldingMouseRightButton()) return; // There's a window with information.
    if (text.empty() || !world && !engine->_statusBar->hasEvent() || current_screen_type == SCREEN_GAMEOVER_WINDOW) return;
    GraphicsImage *bar = isMm8() ? assets->getImage_Solid("basebar") : game_ui_statusbar; // MM8 has a line for it on top of the characters.
    if (!bar) return;
    GUIFont *font = &*assets->pFontLucida;
    const bool turns = turnBasedOverlay.isVisible() && CtrPanel::layout() == LAYOUT_GAME; // Its picture is in the lower right corner.
    const int wide = !turns ? 400 : isMm6() ? 306 : 342;
    std::string lines = font->GetLineWidth(text) > (wide - 12) ? font->WrapText(text, (wide - 12), 0) : text;
    const int count = 1 + std::ranges::count(lines, '\n'), step = font->GetHeight() - 1, h = 20 + (count - 1) * step;
    const bool talk = CtrPanel::frame - ctrTalkFrame < 2 && !ctrTalkText.empty(); // There's text at the bottom.
    int y = talk ? 0 : 240 - h;
    const int start = 0, top = isMm8() ? 3 : 5, bottom = isMm8() ? 3 : 2; // Of the lines of the picture.
    if (count == 1 && !turns && !talk) return onScreen(_top, false, [&] { if (isMm6()) drawMm6Footer(); else drawHallFooter(); write(font, text, 200, isMm6() ? 219 : 220, engine->_statusBar->hasEvent() ? colorTable.PaleCanary : colorTable.White, 1); });
    onScreen(_top, false, [&] {
        // The upper & the lower edge once, and as many lines from between them as it takes.
        auto strip = [&](int from, int rows, int to) { DrawQuad2D(bar, Recti(isMm8() ? 8 : 34, from, wide, rows), Recti(0, to, wide, rows), WHITE); };
        strip(start, top, y);
        for (int at = top; at < h - bottom; at += 20 - top - bottom) strip(start + top, std::min(20 - top - bottom, h - bottom - at), y + at);
        strip(start + 20 - bottom, bottom, y + h - bottom);
        y += 1;
        for (size_t from = 0; from <= lines.size();) {
            const size_t to = std::min(lines.find('\n', from), lines.size());
            const std::string line = lines.substr(from, to - from);
            font->DrawText(Recti(0, 0, 800, 480), {wide / 2 - int(font->GetLineWidth(line)) / 2, y}, isMm6() ? engine->_statusBar->hasEvent() ? colorTable.PaleCanary : colorTable.White : uGameUIFontMain, line, 0, isMm6() ? colorTable.Black : uGameUIFontShadow); // See MM6.exe 0x41F871.
            y += step; from = to + 1;
        }
    });
}

// Controls, video options and keys, the way the game has them, but in a size for this screen.
// What the game itself shows for a moment once a button has been clicked, here as long as it's touched.
void ctrDrawPressed() {
    if (!CtrPanel::touched || !pParty) return;
    const Pointi at = mouse->position();
    for (GUIWindow *window : lWindowList) for (GUIButton *button : window->vButtons) {
        if (!button || !button->rect.contains(at)) continue;
        if (!button->vTextures.empty() && button->vTextures[0]) render->DrawQuad2D(button->vTextures[0], button->rect.topLeft());
        return;
    }
}

// The menu of the game as it was, but made smaller carefully, so that everything stays sharp.
void CtrRenderer::drawGameMenu(bool top) {
    static std::map<std::string, CtrTexture *> all;
    auto small = [&](const std::string &name, const Recti &part, Sizei size) -> CtrTexture * {
        CtrTexture *&t = all[name];
        if (!t) t = reduced(name.c_str(), part, size.w, size.h);
        if (t) t->lastUse = _frame;
        return t;
    };
    if (top) { // Another picture of the game, the name is on the menu already.
        if (CtrTexture *t = isMm6() ? small("mm6title.pcx", {0, 113, 640, 367}, {400, 240}) : small("loading1.pcx", {0, 0, 640, 384}, {400, 240})) drawTexture(t, TOP);
        return;
    }
    const Recti page = isMm8() ? Recti(0, 0, 640, 480) : Recti(8, 8, 460, 344);
    if (CtrTexture *t = small("options", Recti({}, page.size()), {320, 240})) drawTexture(t, BOTTOM);
    auto place = [&](const Recti &r) { return Recti((r.x - page.x) * 320 / page.w, (r.y - page.y) * 240 / page.h, r.w * 320 / page.w, r.h * 240 / page.h); };
    int index = 0;
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
        if (button->vTextures.empty() || !button->vTextures[0]) continue;
        const Recti at = place(Recti(button->rect.topLeft(), button->vTextures[0]->size()));
        const bool pressed = CtrPanel::touched && at.contains(CtrPanel::stylus), chosen = CtrPanel::chosen == index++;
        std::string name(button->vTextures[0]->name());
        if (isMm8()) name.back() = pressed ? 'D' : chosen ? 'H' : 'U';
        else if (!pressed && !chosen) continue; // Part of the background.
        if (CtrTexture *t = small(name, Recti({}, button->vTextures[0]->size()), at.size())) drawTexture(t, at);
    }
}

void CtrRenderer::drawOptions(bool top) {
    if (pGUIWindow_CurrentMenu->eWindowType == WindowType::WINDOW_GameMenu) return drawGameMenu(top);
    if (top) { if (_menuTop) { _menuTop->lastUse = _frame; drawTexture(_menuTop, Recti(0, 0, 400, 240)); } return; }
    picture(assets->getIcon("leather"), {60, 50, 320, 240}, BOTTOM, WHITE);
    drawSlabs();
    GUIFont *font = &*assets->pFontCreate;
    const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
    if (type == WindowType::WINDOW_KeyMappingOptions) {
        GUIFont *small = &*assets->pFontSmallnum;
        for (int i = 0; i < 14; i++) {
            const InputAction action = static_cast<InputAction>(i + (KeyboardPageNum == 1 ? 0 : 14));
            const Recti r(i < 7 ? 88 : 246, 4 + i % 7 * 24, 68, 22);
            write(small, GetDisplayName(action), r.x - 82, r.y + 5, HEADER);
            if (currently_selected_action_for_binding == action || key_map_conflicted.contains(action)) for (int e = 0; e < 2; e++) outline({r.x + e, r.y + e, r.w - 2 * e, r.h - 2 * e}, GameMenuUI_GetKeyBindingColor(action));
        }
        return;
    }
    const auto &settings = engine->config->settings;
    auto slider = [&](UIMessageType message, std::string_view name, int value) {
        const int y = sliderY(message);
        write(font, name, 6, y + 4, HEADER);
        value = std::clamp(value, 0, 9);
        if (isMm6() || isMm8()) { // Their backgrounds are paintings.
            box({111, y + 3, 174, 19}, Color(20, 26, 24)); outline({111, y + 3, 174, 19}, Color(120, 128, 122));
            for (int i = 0; i < 10; i++) box({115 + 17 * i, y + 18 - 1 - i, 13, 2 + i}, i <= value ? Color(150, 158, 140) : Color(70, 76, 70));
            GraphicsImage *thumb = assets->getIcon(isMm6() ? "con_x" : "but_thum");
            picture(thumb, Recti({}, thumb->size()), {113 + 17 * value, y + 4, 17, 17}, WHITE);
            return;
        }
        picture(assets->getIcon("ControlBG"), {255, 30, 172, 17}, {111, y + 4, 172, 17}, WHITE);
        picture(assets->getIcon(fmt::format("convol{}0", (value + 1) % 10)), {0, 0, 17, 17}, {113 + 17 * value, y + 4, 17, 17}, WHITE);
    };
    if (type == WindowType::WINDOW_VideoOptions) {
        slider(UIMSG_ChangeGammaLevel, "Gamma", engine->config->graphics.Gamma.value());
        GUIWindow::DrawTitleText(&*assets->pFontSmallnum, 0, 0, WHITE, localization->str(LSTR_GAMMA_CONTROLS_THE_RELATIVE_BRIGHTNESS), 3, Recti(12, 40, 296, 60));
        return;
    }
    write(font, "Turn rate", 6, 45, HEADER);
    slider(UIMSG_ChangeSoundVolume, "Sound", settings.SoundLevel.value());
    slider(UIMSG_ChangeMusicVolume, "Music", settings.MusicLevel.value());
    slider(UIMSG_ChangeVoiceVolume, "Voices", settings.VoiceLevel.value());
}

void CtrRenderer::ring(const Rectf &to, float width, Color color) {
    use({_white});
    static constexpr int PARTS = 40;
    Vertex *v = allocate(PARTS * 6);
    if (!v) return;
    const float x = to.x + to.w / 2, y = to.y + to.h / 2;
    auto at = [&](int i, float out) { const float a = 2 * float(M_PI) * i / PARTS; return Vertex{x + std::cos(a) * (to.w / 2 + out), y + std::sin(a) * (to.h / 2 + out), 0, 0.5f, 0.5f, color}; };
    for (int i = 0; i < PARTS; i++, v += 6) { v[0] = at(i, 0); v[1] = at(i, width); v[2] = at(i + 1, width); v[3] = v[0]; v[4] = v[2]; v[5] = at(i + 1, 0); }
}

// Who would get the spell.
void CtrRenderer::drawAimedHeroes() {
    const bool heroes = CtrPanel::aimsAtHeroes(), actors = CtrPanel::aimsAtActors(), held = CtrPanel::aimAt.x >= 0;
    int i = 0;
    if (heroes) for (const CtrPanelPart &part : CtrPanel::parts()) {
        const Recti &r = part.canvas;
        if (r.y < 370 || r.w < 50 || r.h < 60 || r.x > 480) continue; // The portraits.
        const float grow = part.screen.w / float(r.w);
        Rectf face(part.screen.x, part.screen.y, part.screen.w, part.screen.h);
        if (isMm8()) face = Rectf(part.screen.x + 7 * grow, part.screen.y + grow, 59 * grow, 79 * grow);
        const bool chosen = i++ == (held ? CtrPanel::over : CtrPanel::hero);
        ring(face, chosen ? 2.5f : 1, chosen ? Color(255, 215, 90) : Color(255, 215, 90, 110));
    }
    if (!heroes && !actors) return;
    // The game's cross, to be dragged onto whoever gets it. As long as nobody does, it waits on the map, where the target is in the picture above.
    CtrTexture *cross = cursor(true);
    if (!cross) return;
    Pointi at = held ? CtrPanel::aimAt : ctrPad.center();
    if (!held && actors && CtrPanel::hero < 0 && CtrPanel::target >= 0) at = {ctrPad.x + 8 + (_aimAt.x - ctrWideView.x) * (ctrPad.w - 16) / ctrWideView.w, ctrPad.y + 8 + (_aimAt.y - ctrWideView.y) * (ctrPad.h - 16) / ctrWideView.h};
    const int grow = isMm6() ? 2 : 1; // That one is tiny.
    drawTexture(cross, Recti(at - Pointi(cross->size.w * grow / 2, cross->size.h * grow / 2), Sizei(cross->size.w * grow, cross->size.h * grow)));
}

// Over the world: who gets attacked, and the spells that are active.
void CtrRenderer::drawHud() {
    CTR_PROFILE("P-Hud");
    onScreen(_top, false, [&] {
        extern void ctrDrawActiveSpells(int right, int top);
        ctrDrawActiveSpells(395, 3);
        extern bool isHoldingMouseRightButton();
        if (!isHoldingMouseRightButton()) turnBasedOverlay.drawOnTop(); // Not over what is shown then.
        if (CtrPanel::aiming()) { // What the buttons do right now.
            const SpellId spell = pGUIWindow_CastTargetedSpell->spellInfo()->uSpellID;
            GUIFont *font = &*assets->pFontCreate;
            const int at = isMm6() ? 20 : 12, y = isMm6() ? 220 : 221;
            if (isMm6()) { drawMm6Footer(); GUIFont *large = &*assets->pFontArrus; const std::string &name = pSpellStats->pInfos[spell].name; const bool fits = width(large, name) < 132; write(fits ? large : font, name, at, fits ? 219 : y, Color(236, 210, 120)); }
            else { drawHallFooter(); GUIFont *large = &*assets->pFontArrus; const std::string &name = pSpellStats->pInfos[spell].name; const bool fits = width(large, name) < 150; write(fits ? large : font, name, 12, fits ? 219 : 221, Color(236, 210, 120)); }
            const bool pointer = CtrPanel::pointerVisible(), any = CtrPanel::aimsAtHeroes() || CtrPanel::target >= 0;
            const bool held = CtrPanel::aimAt.x >= 0, somebody = held ? CtrPanel::over >= 0 || CtrPanel::aimsAtActors() && pointer && CtrPanel::target >= 0 : any;
            const bool things = !CtrPanel::aimsAtHeroes() && !CtrPanel::aimsAtActors();
            write(font, held ? somebody ? "Let go to cast" : "Nobody there" : somebody || things ? "A Cast   B Cancel" : "Nobody in sight   B Cancel", 400 - at, y, WHITE, 2);
            if (!pointer && any && !held) write(font, "< >  Choose", 200, y, WHITE, 1);
        }
        if (CtrPanel::aimsAtHeroes() && CtrPanel::aimAt.x >= 0 && (CtrPanel::over >= 0 || !CtrPanel::pointerVisible())) {
            const bool self = CtrPanel::over == pGUIWindow_CastTargetedSpell->spellInfo()->casterCharacterIndex;
            write(&*assets->pFontArrus, CtrPanel::over < 0 || CtrPanel::over >= int(pParty->pCharacters.size()) ? "Drag the cross onto somebody" : (self ? "Cast on yourself: " : "Cast on ") + pParty->pCharacters[CtrPanel::over].name, 200, 2, WHITE, 1);
            return;
        }
        // A spell for one of the party says who gets it. Somebody in the world only gets it if the pointer is there.
        if (CtrPanel::aimsAtHeroes() && CtrPanel::hero >= 0 && CtrPanel::hero < int(pParty->pCharacters.size()) && (!CtrPanel::pointerVisible() || CtrPanel::target < 0)) {
            const bool self = CtrPanel::hero == pGUIWindow_CastTargetedSpell->spellInfo()->casterCharacterIndex;
            write(&*assets->pFontArrus, (self ? "Cast on yourself: " : "Cast on ") + pParty->pCharacters[CtrPanel::hero].name, 200, 2, WHITE, 1);
            return;
        }
        const int id = CtrPanel::target;
        extern bool isHoldingMouseRightButton();
        if (isHoldingMouseRightButton() || CtrPanel::layout() != LAYOUT_GAME || id < 0 || id >= int(pActors.size())) return;
        Actor &actor = pActors[id];
        write(&*assets->pFontArrus, actor.GetDisplayName(), 200, 2, WHITE, 1);
        Actor::DrawHealthBar(&actor, Recti(0, -10, 400, 40));
    });
}

void ctrBeginSegue() { extern bool ctrAnyParty; ctrSegue = !ctrAnyParty; segueStart = 0; partyPage = 0; partyError.clear(); }
