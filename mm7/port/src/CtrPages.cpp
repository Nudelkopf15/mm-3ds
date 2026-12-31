#include "CtrDisk.h"
#include <sys/stat.h>
#include <map>
#include "Engine/Graphics/TurnBasedOverlay.h"
#include "Engine/Resources/ResourceManager.h"
#include "Library/Image/Pcx.h"
// Windows that are made for two screens: what can be touched is on the bottom one, titles and explanations are on the top one.
// Everything is drawn at the size of the screens' own pixels, with the game's pictures and fonts. Touches still go to the
// game's own buttons, see `CtrPanel::parts`.
#include "CtrRenderer.h"
#include "CtrGuide.h"
#include "CtrHallShim.h"
#include "CtrItemText.h"
#include "CtrSide.h"
#include "CtrSlate.h"
#include "Engine/Objects/NPC.h"
#include "GUI/UI/Books/LloydsBook.h"
#include "GUI/UI/UIDialogue.h"
#include "CtrPanel.h"
#include "GUI/UI/UICredits.h"
#include <3ds.h>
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
extern std::shared_ptr<GraphicsImage> ui_character_inventory_magnification_glass;

static constexpr int ctrHeroCount = 4;
static int width(GUIFont *font, std::string_view text) { return font->GetLineWidth(text); }

void CtrRenderer::write(GUIFont *font, std::string_view text, int x, int y, Color color, int align) {
    if (align) x -= align == 1 ? width(font, text) / 2 : width(font, text);
    font->DrawTextLine(text, color, color, {x, y});
}

void CtrRenderer::picture(const std::shared_ptr<GraphicsImage> &image, const Recti &from, const Recti &to, Color color) {
    if (!image) return;
    if (from.w != to.w || from.h != to.h) if (CtrTexture *t = textureOf(&*image)) C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
    DrawQuad2D(image, from, to, color);
}

// Stretches the middle and keeps the border.
void CtrRenderer::slab(const std::shared_ptr<GraphicsImage> &image, const Recti &from, const Recti &to, int border, Color color) {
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
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
    C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_Both, GPU_MODULATE);
    C3D_TexBind(0, &_canvasTexture);
    int first = _used;
    for (const auto &[from, to] : parts) // A negative width mirrors it.
        quad(to.x, to.y, to.x + to.w, to.y + to.h, float(from.x) / CANVAS_W, 1 - float(from.y) / CANVAS_H, float(from.x + from.w) / CANVAS_W, 1 - float(from.y + from.h) / CANVAS_H, color);
    if (_used > first && !CtrWorld::draft) C3D_DrawArrays(GPU_TRIANGLES, first, _used - first);
    _batchStart = _used;
    _batch = {};
}

// A small copy of a part of some picture, as the whole one takes much more memory.
// Where a finished picture is, and what it was made from.
static std::pair<std::string, std::string> placeOf(const std::string &name) {
    static const std::string folder = [] { std::string result = std::string("/3ds/mm7/bilder"); mkdir(result.c_str(), 0777); return result; }();
    static constexpr int VERSION = 1; // To be raised whenever one of them gets another look.
    return {folder + "/" + name + ".bld", fmt::format("{} {} {}", name, VERSION, engine->resources()->iconsSize())};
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
            if (!pcx::decodeLines(engine->resources()->iconBlob(name), add)) return nullptr;
        } else {
            std::shared_ptr<GraphicsImage> source = assets->getIcon(name);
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
    if (!_logo) _logo = reduced("loadsave", {16, 14, 430, 112}, 300, 78);
    if (!_logo) return;
    C3D_TexSetFilter(&_logo->tex, GPU_LINEAR, GPU_LINEAR);
    _logo->lastUse = _frame;
    outline({to.x - 2, to.y - 2, to.w + 4, to.h + 4}, Color(150, 158, 140));
    outline({to.x - 1, to.y - 1, to.w + 2, to.h + 2}, Color(40, 46, 38));
    drawTexture(_logo, to);
}

static constexpr const char *ctrTips[] = {
    "Hold L and touch something\nto find out more about it.",
    "Tap a portrait to choose\na character, and once more\nto open the inventory.",
    "Drag the stylus over the map\nto point at something\non the top screen.",
    "Drag an item onto a portrait\nto give it to somebody.",
    "Temples heal the party,\nand resting takes food.",
    "Save often, and not always\nin the same place.",
    "Training halls raise your level\nfor experience and gold.",
    "Teachers all over Erathia\nturn skills into masteries.",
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
            picture(assets->getIcon("leather"), {60, 50, 320, 240}, BOTTOM, WHITE);
            drawLogo({22, 24, 276, 72});
            static unsigned number = svcGetSystemTick() / 1000;
            std::string_view tip = ctrTips[number++ % std::size(ctrTips)];
            drawHallLoading(tip);
        });
    }
}

// -------------------------------------------- Loading & saving --------------------------------------------

static constexpr int ROWS = 7, ROW_H = 26; // The game shows as many.

static std::span<const CtrPanelPart> savesParts() {
    static std::vector<CtrPanelPart> parts;
    parts.clear();
    if (!pGUIWindow_CurrentMenu) return parts;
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

void CtrRenderer::drawSaves(bool top) {
    const bool saving = current_screen_type == SCREEN_SAVEGAME;
    GUIWindow_SaveLoad *menu = saveLoadMenu();
    std::shared_ptr<GraphicsImage> frame = assets->getIcon("loadsave"), leather = assets->getIcon("leather");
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
            std::shared_ptr<GraphicsImage> stop = assets->getIcon("con_x");
            picture(stop, {0, 0, 16, 16}, {283, 40 + std::min(menu->scrollPosition(), more) * 92 / more, 24, 24}, WHITE);
        }
        DrawQuad2D(assets->getIcon(saving ? "LS_saveU" : "LS_loadU"), {40, 194});
        DrawQuad2D(assets->getIcon("x_u"), {175, 194});
        return;
    }
    drawTexture(_title, {0, -60, 400, 300}, Color(75, 75, 75));
    drawLogo({77, 6, 246, 64});
    std::shared_ptr<GraphicsImage> plate = assets->getIcon(saving ? "save_up" : "load_up");
    picture(plate, {0, 0, 217, 43}, {224, 190, 166, 33}, WHITE);
    const Recti view(14, 77, 196, 146);
    for (int i = 2; i; i--) box({view.x - i, view.y - i, view.w + 2 * i, view.h + 2 * i}, i == 2 ? Color(150, 158, 140) : Color(40, 46, 38));
    if (!menu->hasSelectedSlot() || menu->selectedSlot().fileName.empty()) { box(view, Color(10, 10, 10)); return; }
    const SavegameSlot &slot = menu->selectedSlot();
    if (slot.thumbnail) {
        if (CtrTexture *t = textureOf(&*slot.thumbnail)) C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
        DrawQuad2D(slot.thumbnail, Recti({}, slot.thumbnail->size()), view, WHITE);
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

static constexpr CtrPanelPart tabs[] = {{{20, 316, 75, 33}, {0, 204, 80, 36}}, {{110, 316, 75, 33}, {80, 204, 80, 36}}, {{200, 316, 75, 33}, {160, 204, 80, 36}}, {{290, 316, 75, 33}, {240, 204, 80, 36}}};

void CtrRenderer::drawTabs(int active) {
    static constexpr const char *pressed[] = {"ib-cd1-d", "ib-cd2-d", "ib-cd3-d", "ib-cd4-d"};
    static constexpr int xs[] = {12, 102, 192, 282};
    const std::shared_ptr<GraphicsImage> &from = ui_character_stats_background;
    for (int i = 0; i < 4; i++) {
        DrawQuad2D(from, Recti(xs[i], 306, 80, 36), Recti(i * 80, 204, 80, 36), WHITE);
        if (i == active || CtrPanel::touched && Recti(i * 80, 204, 80, 36).contains(CtrPanel::stylus)) DrawQuad2D(assets->getIcon(pressed[i]), {i * 80, 206});
    }
}

/** @return Whether something has an explanation where the game was touched the last time. */
static bool hint(std::string *title, std::string *text) {
    title->clear(); text->clear();
    if (Pointi at = mouse->position(); at.y < 40 || at.y > 312 || at.x > 462) return false;
    ctrHintTitle = title; ctrHintText = text;
    current_character_screen_window == WINDOW_CHARACTER_SKILLS ? CharacterUI_SkillsTab_ShowHint() : CharacterUI_StatsTab_ShowHint();
    ctrHintTitle = ctrHintText = nullptr;
    return !title->empty();
}

static std::span<const CtrPanelPart> statsParts() { // The lines of the game, see `stat_string_coord`.
    static const std::vector<CtrPanelPart> parts = [] {
        static constexpr int left[] = {0x39, 0x4A, 0x5B, 0x6C, 0x7D, 0x8E, 0x9F}, right[] = {0x7E, 0x8F, 0xA0, 0xB1, 0xCA, 0xDD, 0xF0, 0x103, 0x116, 0x129};
        std::vector<CtrPanelPart> result(std::begin(tabs), std::end(tabs));
        for (int i = 0; i < 7; i++) result.push_back({{0x1A, left[i] + 4, 0xDC, 10}, {0, 1 + i * 29, 168, 29}});
        for (int i = 0; i < 10; i++) result.push_back({{0x111, right[i] + 4, 0xBA, 10}, {169, 1 + i * 19 + (i > 3 ? 9 : 0), 151, 19}});
        return result;
    }();
    return parts;
}

void CtrRenderer::drawStats(bool top) {
    Character &c = pParty->activeCharacter();
    std::shared_ptr<GraphicsImage> leather = assets->getIcon("leather");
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
        const std::pair<LstrId, DamageType> resistances[] = {{LSTR_FIRE, DAMAGE_FIRE}, {LSTR_AIR, DAMAGE_AIR}, {LSTR_WATER, DAMAGE_WATER}, {LSTR_EARTH, DAMAGE_EARTH}, {LSTR_MIND, DAMAGE_MIND}, {LSTR_BODY, DAMAGE_BODY}};
        for (int i = 0; i < 6; i++) {
            Attribute resistance = *resistanceForDamageType(resistances[i].second);
            line(str(resistances[i].first), c.GetActualResistance(resistance), c.GetBaseResistance(resistance), 175, 315, 88 + i * 19, c.isImmuneTo(resistances[i].second));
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
        const int count = rows.size() - start, h = std::min(17, 186 / count);
        int y = 8;
        for (size_t i = start; i < rows.size(); i++) {
            if (i > start && rows[i].header) y += std::clamp(184 - count * h, 0, 5);
            rows[i].screen = {x == 1 ? 8 : 166, y, 146, h};
            y += h;
        }
    };
    column(1, allWeaponSkills(), LSTR_WEAPONS, allMagicSkills(), LSTR_MAGIC);
    column(161, allArmorSkills(), LSTR_ARMOR, allMiscSkills(), LSTR_MISC);
    return rows;
}

static std::span<const CtrPanelPart> skillParts() {
    static std::vector<CtrPanelPart> parts;
    parts.assign(std::begin(tabs), std::end(tabs));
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
    std::shared_ptr<GraphicsImage> leather = assets->getIcon("leather");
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
            write(font, localization->skillName(row.skill), r.x + 6, y, color);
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
        write(font, localization->skillName(row.skill), 16, 4, HEADER);
        write(&*assets->pFontLucida, value.mastery() == MASTERY_NONE || value.mastery() == MASTERY_NOVICE ? fmt::format("{} {}", localization->str(LSTR_LEVEL), value.level()) : fmt::format("{} {}, {}", localization->str(LSTR_LEVEL), value.level(), localization->masteryName(value.mastery())), 16, 26, WHITE);
        std::string title, text;
        hint(&title, &text);
        GUIWindow::DrawText(&*assets->pFontSmallnum, {0, 0}, WHITE, text, Recti(16, 50, 372, 168));
        if (canRaise(row.skill)) write(font, fmt::format("Tap again to raise it to {}", value.level() + 1), 16, 218, BLUE);
        else if (skills_max_level[row.skill] > value.level() && skills_max_level[row.skill] != 1) write(font, fmt::format("The next level takes {} points", value.level() + 1), 16, 218, WHITE);
        return;
    }
    write(font, c.name, 16, 4, HEADER);
    GUIWindow::DrawText(&*assets->pFontSmallnum, {0, 0}, WHITE, localization->skillPointsDescription(), Recti(16, 50, 372, 180));
}

// The inventory: everything that can be done with an item is on the bottom screen.
static std::span<const CtrPanelPart> inventoryParts() {
    static std::vector<CtrPanelPart> parts;
    const bool casting = current_screen_type == SCREEN_CASTING; // A spell for an item. There are no tabs then.
    if (casting) parts.clear();
    else parts.assign(std::begin(tabs), std::end(tabs));
    static constexpr int xs[] = {26, 141, 254, 369};
    for (int i = 0; i < 4; i++) parts.push_back({{xs[i], 381, 73, 92}, {5 + i * 56, 146, 46, 58}});
    parts.push_back({{14, 17, 448, 288}, {0, 0, 224, 144}});
    parts.push_back({{477, 8, 156, 342}, {227, 0, 93, 204}});
    if (ringscreenactive()) parts.push_back({{475, 449, 20, 10}, {288, 172, 32, 32}}); // Back to the figure.
    if (casting && pBtn_ExitCancel) { const Recti &r = pBtn_ExitCancel->rect; parts.push_back({{r.x + 8, r.y + 8, r.w - 16, r.h - 16}, {100, 206, 120, 34}}); }
    return parts;
}

void CtrRenderer::drawInventory(bool top) {
    extern Item **ctrHintItem; extern bool ctrItemPage;
    Item *item = pParty->pPickedItem.itemId != ITEM_NULL ? &pParty->pPickedItem : nullptr;
    std::shared_ptr<GraphicsImage> leather = assets->getIcon("leather");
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
static constexpr int TITLE_X = 106, TITLE_Y = 5, TITLE_STEP = 59; // The buttons, without anything between them.
static constexpr CtrPanelPart titleParts[] = {{{497, 176, 80, 30}, {106, 4, 108, 56}}, {{497, 231, 80, 30}, {106, 63, 108, 56}}, {{497, 286, 80, 30}, {106, 122, 108, 56}}, {{497, 341, 80, 30}, {106, 181, 108, 56}}};

void CtrRenderer::drawTitleMenu(bool top) {
    static constexpr int BUTTON_W = 108, BUTTON_H = 53, SMALL_H = 37;
    if (!_menuTop) _menuTop = reduced("mm6title.pcx", {0, 2, 640, 410}, 400, 240); // Everyone from head to foot.
    if (top) { drawTexture(_menuTop, TOP); if (_menuTop) _menuTop->lastUse = _frame; return; }
    static CtrTexture *mountain = nullptr;
    if (!mountain) mountain = reduced("mm6title.pcx", {372, 130, 268, 201}, 268, 201); // A part without anybody who'd be cut off.
    if (!_menu) {
        // The buttons of the sword without the sword: each has the same frame, taken from where nothing covers it.
        _menu = kept("knoepfe", [&]() -> CtrTexture * {
        std::shared_ptr<GraphicsImage> with = assets->getIcon("title.pcx");
        const RgbaImage &a = with->rgba();
        if (a.width() < 640 || a.height() < 480) return nullptr;
        RgbaImage image = RgbaImage::solid(Color(0, 0, 0, 0), BUTTON_W, BUTTON_H * 4 + SMALL_H);
        for (int i = 0; i < 4; i++) {
            const int top = i * BUTTON_H;
            for (int y = 0; y < 35; y++) for (int x = 0; x < 90; x++) {
                const int dx = std::min(x, 89 - x), dy = std::min(y, 34 - y);
                Color c = dy < 3 && dy <= dx ? a[224 + dy][522] : dx < 3 ? a[236][492 + dx] : a[169 + 55 * i + y][492 + x];
                c.a = 255;
                image[top + 9 + y][9 + x] = c;
            }
            for (int y = 0; y < 11; y++) for (int x = 0; x < 11; x++) if (std::min({x, y, 10 - x, 10 - y}) < 2) {
                Color c = a[215 + y][483 + x];
                c.a = 255;
                image[top + y][x] = image[top + y][BUTTON_W - 1 - x] = image[top + BUTTON_H - 1 - y][x] = image[top + BUTTON_H - 1 - y][BUTTON_W - 1 - x] = c;
            }
        }
        // Two more buttons, from the ends of an empty one: swap the screens, and explain the controls.
        for (int side = 0; side < 2; side++) {
            const int left = side ? 54 : 0, top = BUTTON_H * 4;
            for (int y = 0; y < 35; y++) for (int x = 0; x < 44; x++) {
                const int dx = std::min(x, 43 - x), dy = std::min(y, 34 - y);
                Color c = dy < 3 && dy <= dx ? a[224 + dy][522] : dx < 3 ? a[236][492 + dx] : a[224 + y][495 + x * 7 % 5 + (y * 3 + x / 5) % 2];
                c.a = 255;
                image[top + 1 + y][left + x] = c;
            }
            if (side) for (int y = 0; y < 17; y++) for (int x = 0; x < 9; x++) { // The I of EXIT.
                const int bright = std::clamp((int(a[344 + y][540 + x].r) - 70) * 2, 0, 255);
                if (bright > 100) image[top + 10 + y][left + 18 + x] = Color(bright, bright, 255, 255);
            } else {
                auto dot = [&](int x, int y) { image[top + y][x] = Color(255, 255, 255, 255); };
                for (int x = 11; x < 33; x++) for (int k = 0; k < 2; k++) { dot(x, 13 + k); dot(x, 23 + k); }
                for (int k = 0; k < 6; k++) for (int d = -k; d <= k; d++) { dot(34 - k, 13 + d + (d > 0)); dot(10 + k, 23 + d + (d > 0)); }
            }
        }
        with->dropPixels();
        return CtrTexture::create(image);
        });
    }
    if (!_menu || !mountain) return;
    _menu->lastUse = mountain->lastUse = _frame;
    C3D_TexSetFilter(&mountain->tex, GPU_LINEAR, GPU_LINEAR);
    drawTexture(mountain, BOTTOM, Color(185, 185, 185));
    use({_menu});
    auto part = [&](int x, int y, int w, int h, int toX, int toY) { quad(toX, toY, toX + w, toY + h, _menu->u(x), _menu->v(y), _menu->u(x + w), _menu->v(y + h), WHITE); };
    for (int i = 0; i < 4; i++) part(0, i * BUTTON_H, BUTTON_W, BUTTON_H, TITLE_X, TITLE_Y + i * TITLE_STEP);
    part(0, BUTTON_H * 4, 44, SMALL_H, 6, 197);
    part(54, BUTTON_H * 4, 44, SMALL_H, 270, 197);
    if (CtrPanel::touched) {
        for (int i = 0; i < 4; i++) if (titleParts[i].screen.contains(CtrPanel::stylus)) drawTitleLit(i);
        if (CtrPanel::pressed >= 0 && CtrPanel::pressed < 2) outline(ctrTitleButtons[CtrPanel::pressed].screen, WHITE);
    }
    write(&*assets->pFontSmallnum, "World", 7, 170, WHITE); // Two lines, as the buttons begin right of it.
    write(&*assets->pFontSmallnum, CtrPanel::mode ? "below" : "on top", 7, 182, WHITE);
}

// The game has pictures for a chosen button.
void CtrRenderer::drawTitleLit(int i) {
    static constexpr const char *lit[] = {"title_new", "title_load", "title_cred", "title_exit"};
    DrawQuad2D(assets->getIcon(lit[i]), {TITLE_X + 9 + 3, TITLE_Y + 9 + 3 + i * TITLE_STEP});
}

// -------------------------------------------- Chests & shops --------------------------------------------

std::string *ctrSideText = nullptr, ctrStatusText;
static std::string sideText;
static constexpr CtrPanelPart GOODS = {{8, 8, 460, 344}, {0, 0, 272, 204}};
static constexpr int PORTRAIT_X[] = {26, 141, 254, 369};

/** @return What's under the stylus, or was the last time. */
static Item *touchedItem() {
    extern Item **ctrHintItem; extern void ShowPopupShopItem();
    const Pointi at = mouse->position();
    if (!GOODS.canvas.contains(at)) return nullptr;
    Item *item = nullptr;
    if (current_screen_type == SCREEN_CHEST) {
        if (InventoryEntry entry = Chest::entryAt(at)) item = entry.get();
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
    std::shared_ptr<GraphicsImage> leather = assets->getIcon("leather");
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

static bool hallSlabs(std::vector<CtrRenderer::Slab> *all); // See CtrHall.inl.

std::vector<CtrRenderer::Slab> CtrRenderer::slabs() {
    std::vector<Slab> result;
    if (hallSlabs(&result)) return result;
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
        if (type == WINDOW_GAME_MENU) {
            const Recti page(8, 8, 460, 344);
            for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (!button->vTextures.empty()) add(button, {(button->rect.x - page.x) * 320 / page.w, (button->rect.y - page.y) * 240 / page.h, button->rect.w * 320 / page.w, button->rect.h * 240 / page.h}, "");
            break;
        }
        if (type == WINDOW_KEY_MAPPING_OPTIONS) {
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
            if (button->msg == UIMSG_ClickAwardsUpBtn) add(button, {8, 112, 148, 80}, "Up");
            if (button->msg == UIMSG_ClickAwardsDownBtn) add(button, {164, 112, 148, 80}, "Down");
        }
        break;
    }
    case LAYOUT_BOOKS: {
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        const std::tuple<GUIButton *, const char *, WindowType> books[] = {{pBtn_Quests, "Quests", WINDOW_QUEST_BOOK}, {pBtn_Autonotes, "Notes", WINDOW_AUTONOTES_BOOK}, {pBtn_Maps, "Map", WINDOW_MAPS_BOOK}, {pBtn_Calendar, "Time", WINDOW_CALENDAR_BOOK}, {pBtn_History, "Story", WINDOW_JOURNAL_BOOK}};
        for (int i = 0; i < 5; i++) add(std::get<0>(books[i]), {i * 64, 0, 64, 40}, std::get<1>(books[i]), std::get<2>(books[i]) == type);
        escape({90, 204, 140, 34}, str(LSTR_EXIT_DIALOGUE));
        const bool notes = type == WINDOW_AUTONOTES_BOOK;
        if (type == WINDOW_MAPS_BOOK) {
            add(bookButton(BOOK_SCROLL_UP), {110, 46, 100, 36}, "North"); add(bookButton(BOOK_SCROLL_LEFT), {6, 84, 100, 36}, "West");
            add(bookButton(BOOK_SCROLL_RIGHT), {214, 84, 100, 36}, "East"); add(bookButton(BOOK_SCROLL_DOWN), {110, 122, 100, 36}, "South");
            add(bookButton(BOOK_ZOOM_IN), {6, 163, 151, 36}, str(LSTR_ZOOM_IN)); add(bookButton(BOOK_ZOOM_OUT), {163, 163, 151, 36}, str(LSTR_ZOOM_OUT));
        } else if (type != WINDOW_CALENDAR_BOOK) {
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

void CtrRenderer::marble(const Recti &r, Color color) {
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
    if (!_marble) _marble = reduced("loadsave", {240, 296, 98, 36}, 98, 36);
    if (!_marble) return;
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
    if (pGUIWindow_CurrentMenu->eWindowType == WINDOW_CALENDAR_BOOK) drawLogo({37, 88, 246, 64});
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
    extern std::shared_ptr<GraphicsImage> rest_ui_sky_frame_current;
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
        const std::string name = str(LSTR_REPUTATION) + ": ", value = GetReputationString(reputation);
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
    for (int n = 0; n < 4; n++) {
        Character &c = pParty->pCharacters[n];
        const int x = 58 + n * 86;
        box({x - 4, 0, 1, 240}, LINE);
        int y = 26;
        constexpr int column = 86;
        auto cell = [&](std::string text, Color color) {
            // Too long: the first word becomes a letter, or the last one gets a full stop.
            if (size_t gap = text.find(' '); width(font, text) > column - 5 && gap != text.npos && std::isalpha(text[0])) text = text.substr(0, 1) + ". " + text.substr(gap + 1);
            if (width(font, text) > column - 5) { while (text.size() > 1 && width(font, text + ".") > column - 5) text.pop_back(); text += '.'; }
            write(font, text, x, y, color);
            y += 16;
        };
        std::string shortName = c.name;
        if (size_t gap = shortName.find(' '); width(font, shortName) > column - 6 && gap != shortName.npos) shortName.resize(gap); // The first name is enough.
        while (!shortName.empty() && width(font, shortName) > 82) shortName.pop_back();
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
        cell(fmt::format("{}", c.visibleSkillCount()), WHITE);
        cell(fmt::format("{}", c.uSkillPoints), c.uSkillPoints ? Color(0, 255, 0) : WHITE);
        cell(std::string(localization->characterConditionName(c.GetMajorConditionIdx())), GetConditionDrawColor(c.GetMajorConditionIdx()));
        cell(c.uQuickSpell != SPELL_NONE ? pSpellStats->pInfos[c.uQuickSpell].pShortName : str(LSTR_NONE), WHITE);
    }
}

// The spell book itself is on the bottom screen, this explains the spell that was touched.
void CtrRenderer::drawSpell() {
    extern SpellId spellbookSelectedSpell;
    SpellId spell = spellbookSelectedSpell;
    if (pGUIWindow_CurrentMenu) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_SelectSpell && button->rect.contains(mouse->position())) spell = static_cast<SpellId>(button->msg_param);
    drawHallSpell(spell);
}

// ------------------------------------------------------------------------------------------------------

// ------------------------------------------------- Guide --------------------------------------------------

// Looks like the other books. Lines with a tab are a button and what it does.
struct GuideChapter { const char *name, *title, *text; const char *icon; };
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
    const GuideChapter &chapter = guideChapters[ctrGuide::page() - 1];
    if (!assets->pFontBookTitle) assets->pFontBookTitle = GUIFont::LoadFont("book2.fnt"); // Like GUIWindow_Book.
    if (!assets->pFontBookOnlyShadow) assets->pFontBookOnlyShadow = GUIFont::LoadFont("autonote.fnt");
    static constexpr Color INK(0, 0, 0), RED(130, 20, 10);
    onScreen(_top, true, [&] {
        // A page of the notes, as a whole: a bit smaller in height, but never cut off.
        picture(assets->getIcon("sbplayrnot"), {0, 0, 460, 344}, TOP, WHITE);
        write(&*assets->pFontBookTitle, chapter.title, 196, 12, RED, 1);
        GUIFont *font = &*assets->pFontBookOnlyShadow;
        constexpr int LEFT = 30, WIDTH = 312; // DrawText adds 12.
        int y = 44;
        std::string_view rest = chapter.text;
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
    onScreen(_bottom, true, [&] { drawHallGuide(); });
}

// -------------------------------------------- Creating a party --------------------------------------------

// One character at a time on the bottom screen, all of them on the top one.
enum MakeAction { PARTY_NOTHING, PARTY_WHO, PARTY_PAGE, PARTY_CLEAR, PARTY_OK, PARTY_FACE, PARTY_VOICE, PARTY_NAME, PARTY_ATTRIBUTE, PARTY_LESS, PARTY_MORE, PARTY_CLASS, PARTY_SKILL };
struct PartyButton { MakeAction action; int value; Recti screen; std::string label; bool active; };

static int partyPage = 0;
static MakeAction partyHintOf = PARTY_NOTHING; static int partyHintValue = 0;
static std::string partyError;
static bool partyHeld = false; // For a while.
static constexpr Class partyClasses[] = {CLASS_KNIGHT, CLASS_CLERIC, CLASS_ARCHER, CLASS_PALADIN, CLASS_DRUID, CLASS_MONK, CLASS_RANGER, CLASS_SORCERER, CLASS_THIEF};

static int partyMember() { return std::clamp((pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) / 7, 0, 3); }
static int partyAttribute() { return (pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) % 7; }
static void partySelect(int member, int attribute) { pGUIWindow_CurrentMenu->pCurrentPosActiveItem = pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * member + attribute; uPlayerCreationUI_SelectedCharacter = member; }

static std::string partySkillName(Skill skill) {
    std::string name = localization->skillName(skill);
    return name == "Body Building" ? "Body Build" : name.size() > 13 ? name.substr(0, 12) : name;
}

static std::vector<PartyButton> partyButtons(); // See CtrHall.inl.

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
        case PARTY_WHO: send(UIMSG_PlayerCreation_SelectAttribute, button.value); break;
        case PARTY_PAGE: partyPage = button.value; chosen = -1; pAudioPlayer->playUISound(SOUND_StartMainChoice02); break;
        case PARTY_CLEAR: send(UIMSG_PlayerCreationClickReset, 0); break;
        case PARTY_FACE: send(button.value < 0 ? UIMSG_PlayerCreation_FacePrev : UIMSG_PlayerCreation_FaceNext, who); break;
        case PARTY_VOICE: send(UIMSG_PlayerCreation_VoiceNext, who); break;
        case PARTY_NAME: send(UIMSG_PlayerCreationChangeName, who); break;
        case PARTY_ATTRIBUTE: partySelect(who, button.value); break;
        case PARTY_LESS: case PARTY_MORE: partySelect(who, button.value); send(button.action == PARTY_LESS ? UIMSG_PlayerCreationClickMinus : UIMSG_PlayerCreationClickPlus, button.action == PARTY_MORE); break;
        case PARTY_CLASS: send(UIMSG_PlayerCreationSelectClass, std::to_underlying(partyClasses[button.value])); break;
        case PARTY_SKILL: {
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
            if (points || !PlayerCreation_Choose4Skills()) partyError = localization->str(points < 0 ? LSTR_YOU_CANT_SPEND_MORE_THAN_50_POINTS : LSTR_CREATE_PARTY_CANNOT_BE_COMPLETED_UNLESS);
            send(UIMSG_PlayerCreationClickOK, 0);
            break;
        }
        default: break;
        }
        return;
    }
}

void CtrRenderer::drawParty(bool top) {
    static u64 touchedAt = 0;
    if (!CtrPanel::touched) touchedAt = 0; else if (!touchedAt) touchedAt = svcGetSystemTick();
    partyHeld = touchedAt && svcGetSystemTick() - touchedAt > 350 * CPU_TICKS_PER_MSEC;
    extern std::array<std::shared_ptr<GraphicsImage>, 22> ui_partycreation_portraits;
    extern std::array<std::shared_ptr<GraphicsImage>, 9> ui_partycreation_class_icons;
    const std::shared_ptr<GraphicsImage> paper = assets->getIcon("makeme.pcx"); // The original window.
    if (!paper) return;
    GUIFont *font = &*assets->pFontCreate;
    static constexpr Color GOLD(235, 200, 110), GREEN(0, 255, 0), AQUA(0, 247, 247);
    auto tiled = [&](const Recti &from, const Recti &to) {
        for (int y = 0; y < to.h; y += from.h) for (int x = 0; x < to.w; x += from.w) {
            const int w = std::min(from.w, to.w - x), h = std::min(from.h, to.h - y);
            DrawQuad2D(paper, Recti(from.x, from.y, w, h), Recti(to.x + x, to.y + y, w, h), WHITE);
        }
    };
    auto face = [&](Character &c, int x, int y) {
        DrawQuad2D(paper, Recti(20, 31, 53, 87), Recti(x + 9, y + 2, 53, 87), WHITE); // The oval, without the arrows next to it.
        DrawQuad2D(paper, Recti(12, 47, 70, 54), Recti(x + 1, y + 18, 70, 54), WHITE);
        DrawQuad2D(ui_partycreation_portraits[c.uCurrentFace], {x + 6, y + 6});
    };
    const Recti dark(12, 150, 140, 140), light(92, 36, 56, 70);
    const int who = partyMember();
    static constexpr int ROW = 144; // The explanation is below it.
    if (top) {
        tiled(dark, TOP);
        for (int i = 0; i < 4; i++) {
            Character &c = pParty->pCharacters[i];
            const int x = i * 100;
            tiled(light, {x + 1, 1, 98, 92});
            face(c, x + 1, 1);
            const std::shared_ptr<GraphicsImage> &icon = ui_partycreation_class_icons[std::to_underlying(c.classType) / 4];
            if (icon) picture(icon, Recti({}, icon->size()), {x + 67, 30, 31, 34}, WHITE);
            marble({x + 1, 93, 98, 20}, i == who ? Color(140, 140, 140) : Color(200, 200, 200));
            if (i) { box({x - 1, 0, 1, ROW}, Color(150, 146, 136)); box({x, 0, 1, ROW}, Color(24, 24, 24)); }
        }
        for (int i = 0; i < 4; i++) {
            Character &c = pParty->pCharacters[i];
            const int middle = i * 100 + 50;
            write(font, c.name, middle, 95, i == who ? GOLD : WHITE, 1);
            write(font, c.GetRaceName(), middle, 114, HEADER, 1);
            write(font, localization->className(c.classType), middle, 127, HEADER, 1);
        }
        outline({who * 100 + 1, 0, 98, ROW}, GOLD);
        box({0, ROW, 400, 1}, Color(150, 146, 136)); box({0, ROW + 1, 400, 1}, Color(24, 24, 24));
        std::string title, text;
        Character &c = pParty->pCharacters[who];
        if (!partyError.empty()) text = partyError;
        else if (partyHintOf == PARTY_CLASS) { title = localization->className(c.classType); text = localization->classDescription(c.classType); }
        else if (partyHintOf == PARTY_SKILL) { if (const Skill skill = c.GetSkillIdxByOrder(partyHintValue + 4); skill != SKILL_INVALID) { title = localization->skillName(skill); text = localization->skillDescription(skill); } }
        else { const Attribute attribute = static_cast<Attribute>(partyAttribute()); title = localization->attributeName(attribute); text = localization->attributeDescription(attribute); }
        GUIFont *small = &*assets->pFontSmallnum;
        if (!partyError.empty()) { GUIWindow::DrawText(small, {0, 0}, Color(255, 120, 100), text, Recti(8, ROW + 10, 386, 80)); return; }
        // Always all of it. What needs more space goes over the races and classes, but never over the names.
        const int needed = small->CalcTextHeight(text, 384, 0) + 20, from = needed <= 240 - ROW - 8 ? ROW + 6 : std::max(118, 236 - needed);
        if (from < ROW + 6) { tiled(dark, {0, 114, 400, 126}); box({0, 113, 400, 1}, Color(150, 146, 136)); box({0, 114, 400, 1}, Color(24, 24, 24)); }
        write(font, title, 8, from, HEADER);
        GUIWindow::DrawText(small, {0, 0}, WHITE, text, Recti(8, from + 17, 386, 240 - from - 17));
        return;
    }
    tiled(dark, BOTTOM);
    Character &c = pParty->pCharacters[who];
    if (partyPage == 0) {
        tiled(light, {3, 28, 117, 179});
        face(c, 26, 27);
        write(font, fmt::format("{} {}", c.GetRaceName(), localization->className(c.classType)), 61, 119, WHITE, 1);
        write(font, fmt::format("{}: {}", localization->str(LSTR_BONUS_1), CharacterCreation_GetUnspentAttributePointCount()), 61, 189, HEADER, 1);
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

// These are different in the other version of the engine.
static std::string characterSkillName(const Character &, Skill skill) { return localization->skillName(skill); }
static int spellManaCost(SpellId spell, Mastery mastery) { return pSpellDatas[spell].mana_per_skill[mastery]; }
static Pointi inventoryGridOrigin() { return {14, 17}; }
#include "CtrHall.inl"

std::vector<CtrSideText> ctrSideTexts;
bool ctrSideInput = false;
static std::vector<PartyButton> partyButtons() { return CtrRenderer::Hall::partyChoices(); }

std::span<const CtrPanelPart> CtrPanel::pageParts() {
    static std::vector<CtrPanelPart> hall;
    hall = CtrRenderer::hallParts(layout());
    if (!hall.empty()) return hall;
    switch (layout()) {
    case LAYOUT_SAVES: return savesParts();
    case LAYOUT_STATS: return statsParts();
    case LAYOUT_SKILLS: return skillParts();
    case LAYOUT_INVENTORY: return inventoryParts();
    case LAYOUT_TITLE: return titleParts;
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
            for (int i = 0; i < 4; i++) parts.push_back({{PORTRAIT_X[i], 381, 73, 92}, {276, i * 51, 41, 50}});
            parts.push_back(GOODS);
        } else if (l == LAYOUT_AWARDS || l == LAYOUT_QUICK) {
            for (int i = 0; i < 4; i++) parts.push_back({{PORTRAIT_X[i], 381, 73, 92}, {4 + i * 80, 8, 73, 92}});
            if (l == LAYOUT_AWARDS) parts.insert(parts.end(), std::begin(tabs), std::end(tabs));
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
    if (CtrPanel::layout() == LAYOUT_OPTIONS && !_menuTop) _menuTop = reduced("mm6title.pcx", {0, 0, 640, 384}, 400, 240);
    const CtrPanelLayout layout = CtrPanel::layout();
    if (layout < LAYOUT_SAVES || !assets) { ctrSideText = nullptr; return false; }
    if (layout == LAYOUT_SAVES && !_title) _title = reduced("title.pcx", {0, 0, 492, 369}, 400, 300);
    if (_title) { _title->lastUse = _frame; C3D_TexSetFilter(&_title->tex, GPU_LINEAR, GPU_LINEAR); }
    ctrSideText = nullptr;
    auto drawChosen = [&] {
        if (CtrPanel::chosen >= 0) if (const std::vector<Recti> choices = CtrPanel::choices(); CtrPanel::chosen < int(choices.size())) onScreen(_bottom, false, [&] {
            Recti r = choices[CtrPanel::chosen];
            if (layout == LAYOUT_TITLE && CtrPanel::chosen >= 2) { // The game has pictures for that.
                drawTitleLit(CtrPanel::chosen - 2);
                return;
            }
            if (layout == LAYOUT_OPTIONS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_GAME_MENU) return;
            for (int i = 0; i < 2; i++) outline({r.x + i, r.y + i, r.w - 2 * i, r.h - 2 * i}, i ? Color(255, 235, 170) : Color(120, 90, 40));
        });
    };
    for (bool top : {false, true}) {
        if (top) drawChosen(); // Before the other screen's turn.
        if (Hall{*this}.page(layout, top)) {
            if (top && layout == LAYOUT_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_MAPS_BOOK) onScreen(_top, false, [&] { extern std::string ctrMapCoordinates; write(&*assets->pFontSmallnum, ctrMapCoordinates, 215, 219, WHITE, 1); });
            continue;
        }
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
            const bool map = layout == LAYOUT_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_MAPS_BOOK;
            const CtrPanelPart part = layout == LAYOUT_BOOKS ? map ? CtrPanelPart{{8, 8, 400, 344}, {60, 0, 280, 240}} : CtrPanelPart{{6, 8, 400, 240}, TOP}
                : layout == LAYOUT_AWARDS ? CtrPanelPart{{12, 13, 400, 240}, TOP} : CtrPanelPart{{256, 154, 190, 128}, {105, 109, 190, 128}};
            if (layout == LAYOUT_BOOKS || layout == LAYOUT_AWARDS || layout == LAYOUT_REST) fromCanvas({&part, 1}, WHITE);
            if (map) onScreen(_top, false, [&] { extern std::string ctrMapCoordinates; write(&*assets->pFontSmallnum, ctrMapCoordinates, 215, 219, WHITE, 1); });
            continue;
        }
        if (layout == LAYOUT_CHEST || layout == LAYOUT_SHOP) fromCanvas(all.first(5), WHITE);
        if (layout == LAYOUT_AWARDS || layout == LAYOUT_QUICK) fromCanvas(all.first(4), WHITE);
        if (layout == LAYOUT_CHEST && pParty->pPickedItem.itemId != ITEM_NULL) onScreen(_bottom, false, [&] {
            const Item &held = pParty->pPickedItem;
            std::shared_ptr<GraphicsImage> icon = assets->getIcon(held.GetIconName());
            const Pointi at = CtrPanel::stylus.x < 0 ? Pointi(130, 100) : CtrPanel::stylus, offset = mouse->pickedItemOffset;
            picture(icon, Recti({}, icon->size()), inSight({at.x + offset.x * 3 / 5, at.y + offset.y * 3 / 5, int(icon->width()) * 3 / 5, int(icon->height()) * 3 / 5}), held.IsBroken() ? Color(255, 0, 0) : !held.IsIdentified() ? Color(0, 255, 0) : WHITE);
        });
        if (layout != LAYOUT_INVENTORY) continue;
        std::span<const CtrPanelPart> parts = inventoryParts();
        fromCanvas(parts.subspan(current_screen_type == SCREEN_CASTING ? 0 : 4, 6), WHITE); // Portraits, the grid, and the figure.
        const Item &item = pParty->pPickedItem;
        const bool rings = ringscreenactive();
        if (item.itemId == ITEM_NULL && !rings) continue;
        onScreen(_bottom, false, [&] {
            if (rings && ui_character_inventory_magnification_glass) DrawQuad2D(ui_character_inventory_magnification_glass, {288, 172});
            if (item.itemId == ITEM_NULL) return;
            std::shared_ptr<GraphicsImage> icon = assets->getIcon(item.GetIconName()); // Under the stylus.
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
void CtrRenderer::drawTalk() {
    if (CtrPanel::frame - ctrTalkFrame > 1 || ctrTalkText.empty() || !ui_leather_mm7) return;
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
    if (lines.find('\n') == lines.npos && font->GetLineWidth(lines) < 356) return onScreen(_top, false, [&] { drawHallFooter(); write(font, shown, 12, 219, WHITE); });
    if (hidKeysHeld() & KEY_CPAD_DOWN) at += step;
    if (hidKeysHeld() & KEY_CPAD_UP) at -= step;
    const int most = std::max(0, height - 236), top = std::max(4, 240 - height);
    at = std::clamp(at, 0.0f, float(most));
    onScreen(_top, false, [&] {
        const Sizei stone = ui_leather_mm7->size();
        for (int y = top; y < 240; y += stone.h) for (int x = 0; x < 400; x += stone.w) {
            const int w = std::min(stone.w, 400 - x), h = std::min(stone.h, 240 - y);
            DrawQuad2D(ui_leather_mm7, Recti(0, 0, w, h), Recti(x, y, w, h), WHITE);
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
    const std::string text = engine->_statusBar->get();
    const bool world = current_screen_type == SCREEN_GAME && CtrPanel::layout() != LAYOUT_NONE;
    if (current_screen_type == SCREEN_MENU || current_screen_type == SCREEN_OPTIONS || current_screen_type == SCREEN_BOOKS) { if (_statusScreen != int(current_screen_type)) engine->_statusBar->clearEvent(); } // About what was before.
    _statusScreen = int(current_screen_type);
    engine->_statusBar->update();
    extern bool isHoldingMouseRightButton();
    if (CtrPanel::aiming()) return; // The line below says what the buttons do. What's under the cross is another matter.
    if (current_screen_type == SCREEN_GAME && isHoldingMouseRightButton()) return; // There's a window with information.
    if (text.empty() || !world && !engine->_statusBar->hasEvent() || !game_ui_statusbar || current_screen_type == SCREEN_GAMEOVER_WINDOW) return;
    GUIFont *font = &*assets->pFontLucida;
    const bool turns = turnBasedOverlay.isVisible() && CtrPanel::layout() == LAYOUT_GAME; // Its picture is in the lower right corner.
    const int wide = !turns ? 400 : 342;
    std::string lines = font->GetLineWidth(text) > (wide - 12) ? font->WrapText(text, (wide - 12), 0) : text;
    const int count = 1 + std::ranges::count(lines, '\n'), step = font->GetHeight() - 1, h = 20 + (count - 1) * step;
    const bool talk = CtrPanel::frame - ctrTalkFrame < 2 && !ctrTalkText.empty(); // There's text at the bottom.
    int y = talk ? 0 : 240 - h;
    const int start = 2, top = 6, bottom = 2; // Of the lines of the picture.
    if (count == 1 && !turns && !talk) return onScreen(_top, false, [&] { drawHallFooter(); write(font, text, 200, 220, engine->_statusBar->hasEvent() ? colorTable.PaleCanary : colorTable.White, 1); });
    onScreen(_top, false, [&] {
        // The upper & the lower edge once, and as many lines from between them as it takes.
        auto strip = [&](int from, int rows, int to) { DrawQuad2D(game_ui_statusbar, Recti(34, from, wide, rows), Recti(0, to, wide, rows), WHITE); };
        strip(start, top, y);
        for (int at = top; at < h - bottom; at += 20 - top - bottom) strip(start + top, std::min(20 - top - bottom, h - bottom - at), y + at);
        strip(start + 20 - bottom, bottom, y + h - bottom);
        y += 1;
        for (size_t from = 0; from <= lines.size();) {
            const size_t to = std::min(lines.find('\n', from), lines.size());
            const std::string line = lines.substr(from, to - from);
            font->DrawText(Recti(0, 0, 800, 480), {wide / 2 - int(font->GetLineWidth(line)) / 2, y}, uGameUIFontMain, line, 0, uGameUIFontShadow);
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
        if (!button->vTextures.empty() && button->vTextures[0]) render->DrawQuad2D(button->vTextures[0].get(), button->rect.topLeft());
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
        if (CtrTexture *t = small("loading1.pcx", {0, 0, 640, 384}, {400, 240})) drawTexture(t, TOP);
        return;
    }
    const Recti page(8, 8, 460, 344);
    if (CtrTexture *t = small("options", Recti({}, page.size()), {320, 240})) drawTexture(t, BOTTOM);
    auto place = [&](const Recti &r) { return Recti((r.x - page.x) * 320 / page.w, (r.y - page.y) * 240 / page.h, r.w * 320 / page.w, r.h * 240 / page.h); };
    int index = 0;
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
        if (button->vTextures.empty() || !button->vTextures[0]) continue;
        const Recti at = place(Recti(button->rect.topLeft(), button->vTextures[0]->size()));
        const bool pressed = CtrPanel::touched && at.contains(CtrPanel::stylus), chosen = CtrPanel::chosen == index++;
        std::string name(button->vTextures[0]->name());
        if (!pressed && !chosen) continue; // Part of the background.
        if (CtrTexture *t = small(name, Recti({}, button->vTextures[0]->size()), at.size())) drawTexture(t, at);
    }
}

void CtrRenderer::drawOptions(bool top) {
    if (pGUIWindow_CurrentMenu->eWindowType == WINDOW_GAME_MENU) return drawGameMenu(top);
    if (top) { if (_menuTop) { _menuTop->lastUse = _frame; drawTexture(_menuTop, Recti(0, 0, 400, 240)); } return; }
    picture(assets->getIcon("leather"), {60, 50, 320, 240}, BOTTOM, WHITE);
    drawSlabs();
    GUIFont *font = &*assets->pFontCreate;
    const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
    if (type == WINDOW_KEY_MAPPING_OPTIONS) {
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
        picture(assets->getIcon("ControlBG"), {255, 30, 172, 17}, {111, y + 4, 172, 17}, WHITE);
        value = std::clamp(value, 0, 9);
        picture(assets->getIcon(fmt::format("convol{}0", (value + 1) % 10)), {0, 0, 17, 17}, {113 + 17 * value, y + 4, 17, 17}, WHITE);
    };
    if (type == WINDOW_VIDEO_OPTIONS) {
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
        if (r.w == 88) face = Rectf(part.screen.x + 9 * grow, part.screen.y + 4 * grow, 70 * grow, 92 * grow); // Without the bars.
        const bool chosen = i++ == (held ? CtrPanel::over : CtrPanel::hero);
        ring(face, chosen ? 2.5f : 1, chosen ? Color(255, 215, 90) : Color(255, 215, 90, 110));
    }
    if (!heroes && !actors) return;
    // The game's cross, to be dragged onto whoever gets it. As long as nobody does, it waits on the map, where the target is in the picture above.
    CtrTexture *cross = cursor(true);
    if (!cross) return;
    Pointi at = held ? CtrPanel::aimAt : ctrPad.center();
    if (!held && actors && CtrPanel::hero < 0 && CtrPanel::target >= 0) at = {ctrPad.x + 8 + (_aimAt.x - ctrWideView.x) * (ctrPad.w - 16) / ctrWideView.w, ctrPad.y + 8 + (_aimAt.y - ctrWideView.y) * (ctrPad.h - 16) / ctrWideView.h};
    drawTexture(cross, Recti(at - Pointi(cross->size.w / 2, cross->size.h / 2), cross->size));
}

// Over the world: who gets attacked, and the spells that are active.
void CtrRenderer::drawHud() {
    onScreen(_top, false, [&] {
        extern void ctrDrawActiveSpells(int right, int top);
        ctrDrawActiveSpells(395, 3);
        extern bool isHoldingMouseRightButton();
        if (!isHoldingMouseRightButton()) turnBasedOverlay.drawOnTop(); // Not over what is shown then.
        if (CtrPanel::aiming()) { // What the buttons do right now.
            const SpellId spell = pGUIWindow_CastTargetedSpell->spellInfo()->uSpellID;
            GUIFont *font = &*assets->pFontCreate;
            drawHallFooter();
            GUIFont *large = &*assets->pFontArrus;
            const std::string &name = pSpellStats->pInfos[spell].name;
            const bool fits = width(large, name) < 150;
            write(fits ? large : font, name, 12, fits ? 219 : 221, Color(236, 210, 120));
            const bool pointer = CtrPanel::pointerVisible(), any = CtrPanel::aimsAtHeroes() || CtrPanel::target >= 0;
            const bool held = CtrPanel::aimAt.x >= 0, somebody = held ? CtrPanel::over >= 0 || CtrPanel::aimsAtActors() && pointer && CtrPanel::target >= 0 : any;
            const bool things = !CtrPanel::aimsAtHeroes() && !CtrPanel::aimsAtActors();
            write(font, held ? somebody ? "Let go to cast" : "Nobody there" : somebody || things ? "A Cast   B Cancel" : "Nobody in sight   B Cancel", 388, 221, WHITE, 2);
            if (!pointer && any && !held) write(font, "< >  Choose", 208, 221, WHITE, 1);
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
