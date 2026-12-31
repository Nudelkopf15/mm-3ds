// The pages of MM7 and MM8. MM7: dark leather in green stone, or in marble for a good or an evil party, and its light buttons. MM8: green slate,
// and for its menus the parchment with red frames. A part of CtrPages.cpp, everything is drawn at the size of the screens' own pixels.
// The same file for both, see CtrHallShim.h.

enum { AS_PLATE, AS_EXIT, AS_BOOK, AS_NOTE, AS_REST, AS_ARROW, AS_PAINTED, AS_BEACON, AS_SPEED, AS_TOGGLE, AS_KEY, AS_RETURN, AS_SMALL };

static constexpr Color HALL_GOLD(236, 210, 120), HALL_GREEN(0, 210, 50), HALL_RED(230, 60, 45), HALL_INK(34, 20, 10), HALL_BLUE(90, 190, 255), HALL_LIT(250, 224, 130), HALL_PALE(168, 168, 162);
static Recti hallTab(int i) { return {i * 64, 200, 64, 40}; }

static std::vector<CtrPanelPart> hallTabParts() {
    std::vector<CtrPanelPart> result;
    for (int i = 0; i < 5; i++) result.push_back({isMm8() ? Recti(12 + i * 90, 341, 73, 24) : Recti(20 + i * 90, 316, 75, 33), hallTab(i)});
    return result;
}

static GUIWindow_LloydsBook *hallBeacons() { return pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType == hallwindow::BEACON ? static_cast<GUIWindow_LloydsBook *>(pGUIWindow_CurrentMenu.get()) : nullptr; }
static Recti hallBeacon(int i) { return {18 + i % 3 * 96, 8 + i / 3 * 90, 92, 68}; }

// The books on the shelf of MM7: where the front of each of them is in a row. The first one leans.
static constexpr Recti HALL_SHELF(16, 8, 140, 86);
static int hallBookEnd(int i, int y) { static constexpr int ENDS[] = {0, 37, 59, 86, 115, 140}; return i == 1 ? 37 + (y - 20) * 12 / 100 : ENDS[i]; }

// The volumes and the other options: rows of the sliders.
static int hallSliderRow(UIMessageType message) { return message == UIMSG_ChangeSoundVolume ? 0 : message == UIMSG_ChangeMusicVolume ? 1 : message == UIMSG_ChangeVoiceVolume ? 2 : -1; }

static bool hallSlabs(std::vector<CtrRenderer::Slab> *all) {
    using Slab = CtrRenderer::Slab;
    const bool eight = isMm8();
    auto add = [&](const GUIButton *button, const Recti &screen, std::string label, int look = AS_PLATE, bool active = false, int value = 0) {
        if (button) all->push_back({button->rect, screen, std::move(label), active, false, look, value});
    };
    auto leave = [&](const Recti &screen, int look = AS_EXIT, std::string label = "") {
        if (pGUIWindow_CurrentMenu) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_Escape && button->rect.w > 4) return add(button, screen, label, look);
        add(pBtn_ExitCancel, screen, label, look);
    };
    auto str = [](LstrId id) { return std::string(localization->str(id)); };
    switch (CtrPanel::layout()) {
    case LAYOUT_CREDITS: if (GUICredits::shown) for (GUIButton *button : GUICredits::shown->vButtons) add(button, {90, 184, 140, 40}, "Back", AS_SMALL); return true;
    case LAYOUT_CHEST: leave({15, 200, 82, 40}); return true;
    case LAYOUT_SHOP:
        for (GUIWindow *window : lWindowList) for (GUIButton *button : window->vButtons) if (button->msg == UIMSG_Escape && button->rect.w > 4 && all->empty()) add(button, {15, 200, 82, 40}, "", AS_EXIT);
        return true;
    case LAYOUT_AWARDS:
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
            if (button->msg == UIMSG_ClickAwardsUpBtn) add(button, {16, 124, 139, 46}, "Up");
            if (button->msg == UIMSG_ClickAwardsDownBtn) add(button, {165, 124, 139, 46}, "Down");
        }
        return true;
    case LAYOUT_QUICK: leave({119, 194, 82, 44}); return true;
    case LAYOUT_REST:
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) switch (button->msg) { // MM8 has pictures for them.
            case UIMSG_Rest8Hour: add(button, eight ? Recti(24, 14, 272, 42) : Recti(16, 14, 288, 44), str(LSTR_REST_HEAL_8_HOURS), AS_REST, false, 1); break;
            case UIMSG_WaitTillDawn: add(button, eight ? Recti(66, 72, 188, 30) : Recti(16, 72, 288, 34), str(LSTR_WAIT_UNTIL_DAWN), AS_REST, false, 2); break;
            case UIMSG_Wait1Hour: add(button, eight ? Recti(10, 118, 148, 28) : Recti(16, 118, 139, 34), str(LSTR_WAIT_1_HOUR), AS_REST, false, 3); break;
            case UIMSG_Wait5Minutes: add(button, eight ? Recti(163, 118, 148, 28) : Recti(165, 118, 139, 34), str(LSTR_WAIT_5_MINUTES), AS_REST, false, 4); break;
            case UIMSG_ExitRest: add(button, eight ? Recti(67, 180, 185, 43) : Recti(66, 184, 188, 40), str(LSTR_EXIT_REST), AS_REST, false, 5); break;
            default: break;
        }
        return true;
    case LAYOUT_OPTIONS: {
        const auto &settings = engine->config->settings; const auto &graphics = engine->config->graphics;
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        if (type == hallwindow::MENU) return false;
        if (type == hallwindow::KEYS) {
            for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) switch (button->msg) {
                case UIMSG_SelectKeyPage1: add(button, eight ? Recti(13, 180, 80, 24) : Recti(10, 180, 100, 22), "Page 1", AS_SMALL, KeyboardPageNum == 1, 1); break;
                case UIMSG_SelectKeyPage2: add(button, eight ? Recti(97, 180, 80, 24) : Recti(110, 180, 100, 22), "Page 2", AS_SMALL, KeyboardPageNum == 2, 2); break;
                case UIMSG_ResetKeyMapping: add(button, eight ? Recti(181, 180, 126, 24) : Recti(210, 180, 100, 22), "Default", AS_SMALL, false, 3); break;
                case UIMSG_Game_OpenOptionsDialog: add(button, eight ? Recti(13, 206, 130, 28) : Recti(10, 206, 100, 27), "Back", AS_SMALL); break;
                case UIMSG_ChangeKeyButton: {
                    const int i = button->msg_param, x = (i / 7 ? 163 : 10) + (eight ? i / 7 ? -3 : 3 : 0);
                    add(button, {x + 78, 9 + i % 7 * 24, 69, 23}, ctrKeyName(curr_key_map[static_cast<InputAction>(i + (KeyboardPageNum == 1 ? 0 : 14))]), AS_KEY, false, i);
                    break;
                }
                default: break;
            }
            leave(eight ? Recti(150, 206, 157, 28) : Recti(150, 205, 160, 30), eight ? AS_SMALL : AS_RETURN, "Return");
            return true;
        }
        const bool video = type == hallwindow::VIDEO;
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) switch (button->msg) {
            case UIMSG_OpenKeyMappingOptions: add(button, eight ? Recti(214, 104, 92, 25) : Recti(234, 104, 76, 25), "Keys", AS_SMALL); break;
            case UIMSG_OpenVideoOptions: add(button, eight ? Recti(214, 132, 92, 25) : Recti(234, 133, 76, 25), "Video", AS_SMALL); break;
            case UIMSG_SetTurnSpeed: { const int i = button->msg_param == 128 ? 0 : button->msg_param == 64 ? 1 : 2; add(button, eight ? Recti(216, 38 + i * 21, 88, 20) : Recti(236, 30 + i * 21, 72, 21), "", AS_SPEED, int(settings.TurnSpeed.value()) == int(button->msg_param), i); break; }
            case UIMSG_ChangeSoundVolume: case UIMSG_ChangeMusicVolume: case UIMSG_ChangeVoiceVolume:
                if (button->msg_param) { const int row = hallSliderRow(button->msg); const bool less = button->msg_param == 4; add(button, eight ? Recti(less ? 12 : 180, 36 + row * 55, 28, 26) : Recti(less ? 8 : 200, 26 + row * 46, 28, 26), "", AS_ARROW); }
                break;
            case UIMSG_ChangeGammaLevel: if (button->msg_param) { const bool less = button->msg_param == 4; add(button, eight ? Recti(less ? 37 : 252, 54, 32, 30) : Recti(less ? 50 : 240, 28, 30, 26), "", AS_ARROW); } break;
            case UIMSG_ToggleWalkSound: add(button, eight ? Recti(14, 178, 95, 20) : Recti(12, 149, 103, 18), "bt_wksdu", AS_TOGGLE, settings.WalkSound.value(), 0); break;
            case UIMSG_ToggleShowDamage: add(button, eight ? Recti(111, 178, 95, 20) : Recti(120, 149, 103, 18), "bt_hitsu", AS_TOGGLE, settings.ShowHits.value(), 1); break;
            case UIMSG_ToggleAlwaysRun: add(button, eight ? Recti(14, 201, 95, 20) : Recti(12, 171, 103, 18), "bt_runu", AS_TOGGLE, settings.AlwaysRun.value(), 2); break;
            case UIMSG_ToggleFlipOnExit: add(button, eight ? Recti(111, 201, 95, 20) : Recti(120, 171, 103, 18), "bt_flipu", AS_TOGGLE, settings.FlipOnExit.value(), 3); break;
            case UIMSG_ToggleBloodsplats: add(button, eight ? Recti(43, 150, 234, 19) : Recti(53, 126, 214, 20), "bl_blspu", AS_TOGGLE, graphics.BloodSplats.value(), 4); break;
            case UIMSG_ToggleColoredLights: add(button, eight ? Recti(43, 171, 234, 19) : Recti(53, 148, 214, 20), "bl_coltu", AS_TOGGLE, graphics.ColoredLights.value(), 5); break;
            case UIMSG_ToggleTint: add(button, eight ? Recti(43, 192, 234, 19) : Recti(53, 170, 214, 20), "bl_tintu", AS_TOGGLE, graphics.Tinting.value(), 6); break;
            default: break;
        }
        if (ctrGuide::isOffered()) all->push_back({Recti(-100, -100, 1, 1), ctrGuide::BUTTON, "Guide", false, false, AS_SMALL}); // See CtrPlatform.
        if (video) leave(eight ? Recti(90, 211, 140, 25) : Recti(53, 195, 214, 40), eight ? AS_SMALL : AS_RETURN, "Return");
        else leave(eight ? Recti(212, 192, 94, 34) : Recti(53, 196, 214, 40), AS_RETURN);
        return true;
    }
    case LAYOUT_BOOKS: {
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        const std::pair<const char *, WindowType> names[] = {{"Quests", hallwindow::QUESTS}, {"Notes", hallwindow::NOTES}, {"Map", hallwindow::MAP}, {"Time", hallwindow::TIME}, {"Story", hallwindow::STORY}};
        if (eight) { // The buttons of the open book.
            static constexpr UIMessageType messages[] = {UIMSG_OpenQuestBook, UIMSG_OpenAutonotes, UIMSG_OpenMapBook, UIMSG_Invalid, UIMSG_OpenHistoryBook};
            for (int i = 0, at = 0; i < 5; i++) if (i != 3) { for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == messages[i]) { add(button, {16 + at * 73, 8, 69, 34}, names[i].first, AS_PLATE, names[i].second == type); break; } at++; }
        } else {
            GUIButton *books[] = {pBtn_Quests, pBtn_Autonotes, pBtn_Maps, pBtn_Calendar, pBtn_History};
            static constexpr int ENDS[] = {0, 38, 59, 86, 115, 140};
            for (int i = 0; i < 5; i++) add(books[i], {HALL_SHELF.x + ENDS[i], HALL_SHELF.y, ENDS[i + 1] - ENDS[i], HALL_SHELF.h}, "", AS_BOOK, names[i].second == type, i);
        }
        if (type == hallwindow::MAP) {
            leave({193, 190, 82, 44});
            const Pointi at = eight ? Pointi(86, 168) : Pointi(85, 168);
            const Sizei size = eight ? Sizei(36, 36) : Sizei(39, 34);
            const std::pair<BookButtonAction, Pointi> ways[] = {{BOOK_SCROLL_UP, {0, eight ? -32 : -44}}, {BOOK_SCROLL_LEFT, {eight ? -33 : -39, 0}}, {BOOK_SCROLL_RIGHT, {eight ? 33 : 40, 0}}, {BOOK_SCROLL_DOWN, {0, eight ? 32 : 44}}};
            for (int i = 0; i < 4; i++) add(bookButton(ways[i].first), {at.x + ways[i].second.x - size.w / 2, at.y + ways[i].second.y - size.h / 2, size.w, size.h}, "", AS_ARROW, false, 1 + i);
            add(bookButton(BOOK_ZOOM_IN), {165, 106, 139, 34}, str(LSTR_ZOOM_IN)); add(bookButton(BOOK_ZOOM_OUT), {165, 148, 139, 34}, str(LSTR_ZOOM_OUT));
            return true;
        }
        const bool notes = type == hallwindow::NOTES;
        leave(type == hallwindow::TIME ? Recti(119, 194, 82, 44) : notes ? Recti(119, 205, 82, 35) : Recti(119, 184, 82, 44));
        if (type != hallwindow::TIME) for (int i = 0; i < 2; i++) if (GUIButton *button = bookButton(i ? BOOK_NEXT_PAGE : BOOK_PREV_PAGE)) {
            add(button, {i ? 165 : 16, notes ? 177 : 112, 139, notes ? 26 : 44}, i ? "Next page" : "Previous page");
            all->back().dim = !static_cast<GUIWindow_Book *>(pGUIWindow_CurrentMenu.get())->canTurnPage(i); // Nothing more to read there.
        }
        if (notes) {
            const std::tuple<BookButtonAction, const char *, AutonoteType, int> kinds[] = {{BOOK_NOTES_POTION, "Potions", AUTONOTE_POTION_RECIPE, 1}, {BOOK_NOTES_FOUNTAIN, "Fountains", AUTONOTE_STAT_HINT, 2}, {BOOK_NOTES_OBELISK, "Obelisks", AUTONOTE_OBELISK, 3},
                {BOOK_NOTES_SEER, "Seer", AUTONOTE_SEER, 5}, {BOOK_NOTES_MISC, "Other", AUTONOTE_MISC, 4}, {BOOK_NOTES_INSTRUCTORS, "Teachers", AUTONOTE_TEACHER, 8}};
            static constexpr int xs[] = {17, 110, 210, 304};
            for (int i = 0; i < 6; i++) add(bookButton(std::get<0>(kinds[i])), {xs[i % 3], 103 + i / 3 * 33, xs[i % 3 + 1] - xs[i % 3], 33}, std::get<1>(kinds[i]), AS_NOTE, std::get<2>(kinds[i]) == autonoteBookDisplayType, eight ? 3 + i : std::get<3>(kinds[i]));
        }
        return true;
    }
    case LAYOUT_BEACON:
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_InstallOrRecallBeacon) add(button, hallBeacon(button->msg_param), "", AS_BEACON, false, button->msg_param);
            else if (button->msg == UIMSG_LloydBookFlipButton) add(button, {button->msg_param ? 165 : 16, 188, 139, 42}, str(button->msg_param ? LSTR_RECALL_BEACON : LSTR_SET_BEACON), AS_PLATE, hallBeacons()->isRecalling() == !!button->msg_param);
        leave({214, 110, 84, 44});
        return true;
    default: return false;
    }
}

struct CtrRenderer::Hall {
    CtrRenderer &r;
    const bool eight = isMm8();
    const HallStyle style = now();

    /** MM7 takes the side of the party. Its menus don't, as long as there's no game. */
    static HallStyle now() {
        if (isMm8()) return HALL_SLATE;
        if (!pParty || uCurrentlyLoadedLevelType == LEVEL_NULL || GetCurrentMenuID() == MENU_MAIN || current_screen_type == SCREEN_PARTY_CREATION) return HALL_NEUTRAL;
        return pParty->alignment == PartyAlignment_Good ? HALL_GOOD : pParty->alignment == PartyAlignment_Evil ? HALL_EVIL : HALL_NEUTRAL;
    }
    std::string kind(const std::string &name) const { return name + (style == HALL_GOOD ? "-b" : style == HALL_EVIL ? "-c" : ""); }

    // ---------------------------------------- What everything is made of ----------------------------------------

    CtrTexture *made(HallStuff stuff) {
        static CtrTexture *all[HALL_STUFFS] = {};
        static HallStyle of = HALL_NEUTRAL;
        static int failed = -1000;
        static constexpr const char *names[] = {"grund", "sand", "papier", "leder", "pergament", "teile"}, *styles[] = {"", "-gut", "-boese", ""};
        if (of != style) for (HallStuff own : {HALL_GROUND, HALL_PIECES}) if (all[own]) { r.discard(all[own]); all[own] = nullptr; }
        of = style;
        CtrTexture *&t = all[stuff];
        const bool own = stuff == HALL_GROUND || stuff == HALL_PIECES;
        if (!t && r._frame - failed > 60) {
            t = r.kept(fmt::format("saal-{}{}", names[stuff], own ? styles[style] : ""), [&]() -> CtrTexture * { try { return CtrTexture::create(ctrHallStuff(own || eight ? style : HALL_NEUTRAL, stuff)); } catch (const std::bad_alloc &) { return nullptr; } });
            if (!t) failed = r._frame;
        }
        if (t) t->lastUse = r._frame;
        return t;
    }

    void part(CtrTexture *t, const Recti &from, const Recti &to, Color color = WHITE) {
        if (!t) return;
        r.use({t});
        r.quad(to.x, to.y, to.x + to.w, to.y + to.h, t->u(from.x), t->v(from.y), t->u(from.x + from.w), t->v(from.y + from.h), color);
    }

    static Color black(float part) { return Color(0, 0, 0, part * 255); }

    void edges(int w) { // Of the whole screen.
        const Color light = eight ? Color(104, 122, 122) : Color(150, 156, 140), dark = eight ? Color(16, 22, 22) : Color(30, 34, 28);
        r.box({0, 0, w, 1}, light); r.box({0, 0, 1, 240}, light); r.box({w - 1, 0, 1, 240}, dark); r.box({0, 239, w, 1}, dark);
    }
    void ground(bool top, bool green = false) { // The latter is for some pages of MM8.
        const int w = top ? 400 : 320;
        part(made(green && eight ? HALL_SECOND : HALL_GROUND), {0, 0, w, 240}, {0, 0, w, 240});
        edges(w);
    }
    void menu(bool top) {
        if (!eight) return ground(top);
        if (top) return part(made(HALL_MENU), TOP, TOP);
        part(made(HALL_MENU), {0, 0, 160, 240}, {0, 0, 160, 240}); part(made(HALL_MENU), {240, 0, 160, 240}, {160, 0, 160, 240});
    }

    void bevel(const Recti &a, Color dark, Color light) {
        r.box({a.x - 1, a.y - 1, a.w + 1, 1}, dark); r.box({a.x - 1, a.y, 1, a.h}, dark);
        r.box({a.x + a.w, a.y - 1, 1, a.h + 2}, light); r.box({a.x - 1, a.y + a.h, a.w + 1, 1}, light);
    }
    void sunk(const Recti &a) { // Edge and shadow of something that lies deeper.
        bevel(a, eight ? Color(10, 14, 14) : Color(20, 20, 18), eight ? Color(112, 130, 130) : Color(158, 162, 148));
        bevel({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, eight ? Color(44, 56, 56) : Color(70, 74, 64), eight ? Color(74, 90, 90) : Color(120, 124, 112));
        static constexpr float DARK[] = {0.6f, 0.38f, 0.18f};
        for (int k = 0; k < 3; k++) { r.box({a.x + k, a.y + k, a.w - k, 1}, black(DARK[k])); r.box({a.x + k, a.y + k + 1, 1, a.h - k - 1}, black(DARK[k])); }
    }
    void fill(const Recti &a, HallStuff stuff) { part(made(stuff), {a.x * 2 % std::max(1, 401 - a.w), a.y * 2 % std::max(1, 241 - a.h), a.w, a.h}, a); }
    void inset(const Recti &a, HallStuff stuff = HALL_LEATHER) { fill(a, stuff); sunk(a); }

    void shade(const Recti &a, float dark = 0.42f) { for (int k = 0; k < 3; k++) { const Color c = black(dark * (1 - k * 0.32f)); r.box({a.x + 2 + k, a.y + a.h + k, a.w - 2, 1}, c); r.box({a.x + a.w + k, a.y + 2 + k, 1, a.h - 2}, c); } }

    /** Where the game has its frame around explanations. */
    void popup(const Recti &a) {
        using namespace hallpiece;
        shade(a);
        HallImage middle = hallImage("parchment");
        for (int y = 0; y < a.h; y += 256) for (int x = 0; x < a.w; x += 256) { const int w = std::min(256, a.w - x), h = std::min(256, a.h - y); r.DrawQuad2D(middle, Recti(0, 0, w, h), Recti(a.x + x, a.y + y, w, h), WHITE); }
        CtrTexture *t = made(HALL_PIECES);
        const int low = a.y + a.h, right = a.x + a.w;
        part(t, {0, 0, a.w, 10}, {a.x, a.y, a.w, 10}); part(t, {0, 10, a.w, 10}, {a.x, low - 10, a.w, 10});
        part(t, {edgeLeft.x, edgeLeft.y, 11, a.h}, {a.x, a.y, 11, a.h}); part(t, {edgeRight.x, edgeRight.y, 10, a.h}, {right - 10, a.y, 10, a.h});
        for (int i = 0; i < 4; i++) part(t, corner(i), {i % 2 ? right - 32 : a.x, i / 2 ? low - 32 : a.y, 32, 32});
    }

    /** The edge of a picture around something larger, and in its middle as many of the pieces as fit. */
    void nine(const Recti &p, const Recti &a, int b, const Recti &middle, Color color = WHITE) {
        CtrTexture *t = made(HALL_PIECES);
        if (middle.w > 0) for (int y = b; y < a.h - b; y += middle.h) for (int x = b, k = 0; x < a.w - b; x += middle.w, k++) {
            const int w = std::min(middle.w, a.w - b - x), h = std::min(middle.h, a.h - b - y);
            part(t, k % 2 ? Recti(middle.x + middle.w, middle.y, -w, h) : Recti(middle.x, middle.y, w, h), {a.x + x, a.y + y, w, h}, color);
        }
        for (int x = b; x < a.w - b; x += p.w - 2 * b) { const int w = std::min(p.w - 2 * b, a.w - b - x); part(t, {p.x + b, p.y, w, b}, {a.x + x, a.y, w, b}, color); part(t, {p.x + b, p.y + p.h - b, w, b}, {a.x + x, a.y + a.h - b, w, b}, color); }
        for (int y = b; y < a.h - b; y += p.h - 2 * b) { const int h = std::min(p.h - 2 * b, a.h - b - y); part(t, {p.x, p.y + b, b, h}, {a.x, a.y + y, b, h}, color); part(t, {p.x + p.w - b, p.y + b, b, h}, {a.x + a.w - b, a.y + y, b, h}, color); }
        for (int i = 0; i < 4; i++) part(t, {i % 2 ? p.x + p.w - b : p.x, i / 2 ? p.y + p.h - b : p.y, b, b}, {i % 2 ? a.x + a.w - b : a.x, i / 2 ? a.y + a.h - b : a.y, b, b}, color);
    }

    static bool pressed(const Recti &a) { return CtrPanel::touched && a.contains(CtrPanel::stylus); }
    static Color gray(int v) { return Color(v, v, v); }

    GUIFont *fitting(std::string_view text, int space, std::initializer_list<GUIFont *> fonts) { // The largest one that isn't too wide.
        for (GUIFont *font : fonts) if (width(font, text) <= space) return font;
        return *(fonts.end() - 1);
    }

    /** Dark on light stone, where the shadow of the fonts would only blur it. */
    void ink(GUIFont *font, std::string_view text, int x, int y, Color color = HALL_INK, int align = 0) { r._plainText = font != assets->pFontBookOnlyShadow.get(); r.write(font, text, x, y, color, align); r._plainText = false; } // That one is nothing but its shadow.

    void middle(GUIFont *font, const std::string &text, const Recti &a, Color color, bool plain = false) { // Of a button.
        const int y = a.y + (a.h - int(font->GetHeight())) / 2 + 1;
        if (plain) ink(font, text, a.x + a.w / 2, y, color, 1); else r.write(font, text, a.x + a.w / 2, y, color, 1);
    }

    /** A button without its text. */
    void stone(const Recti &a, bool active, bool down) {
        shade(a);
        if (!eight) return nine(hallpiece::plate7, a, 4, {hallpiece::plate7.x + 4, hallpiece::plate7.y + 4, hallpiece::plate7.w - 8, hallpiece::plate7.h - 8}, gray(active ? 107 : down ? 205 : 255));
        nine(hallpiece::plate8, a, 4, hallpiece::middle, gray(down ? 200 : 255));
        if (active) r.box({a.x + 3, a.y + 3, a.w - 6, a.h - 6}, Color(200, 220, 200, 34));
    }
    void plate(const Recti &a, const std::string &label, bool active = false, bool dim = false) {
        const bool down = pressed(a);
        stone(a, active, down);
        GUIFont *font = fitting(label, a.w - 8, {&*assets->pFontCreate, names(), &*assets->pFontSmallnum});
        middle(font, label, {a.x, a.y + down, a.w, a.h}, active ? HALL_GOLD : eight ? dim ? Color(110, 116, 112) : WHITE : dim ? Color(120, 112, 102) : HALL_INK, !eight && !active);
    }

    // The menus of MM8: slate in a red frame, and a green field in one.
    void red(const Recti &a, bool down = false) { shade(a, 0.5f); nine(hallpiece::red, a, 8, hallpiece::redMiddle, gray(down ? 190 : 255)); }
    void field(const Recti &a) {
        shade(a, 0.5f);
        part(made(HALL_SECOND), {10 + a.x % 100, 10 + a.y % 100, a.w - 14, a.h - 14}, {a.x + 7, a.y + 7, a.w - 14, a.h - 14});
        nine(hallpiece::field, a, 7, {hallpiece::field.x, hallpiece::field.y, 0, 0});
    }
    /** One of the smaller buttons in menus. */
    void small(const Recti &a, const std::string &label, bool active = false) {
        if (!eight) return plate(a, label, active);
        const bool down = pressed(a);
        shade(a, 0.5f);
        nine(hallpiece::small, a, 5, hallpiece::redMiddle, gray(down ? 190 : 255));
        if (active) r.outline({a.x + 3, a.y + 3, a.w - 6, a.h - 6}, Color(255, 214, 110));
        GUIFont *font = fitting(label, a.w - 12, {&*assets->pFontCreate, names(), &*assets->pFontSmallnum});
        middle(font, label, {a.x, a.y + down, a.w, a.h}, active ? Color(255, 214, 110) : Color(240, 160, 40));
    }

    CtrTexture *small(const char *name, const Recti &from, Sizei size) { // Some part of a picture, made smaller carefully.
        static std::map<std::string, CtrTexture *> all;
        static std::map<std::string, int> failed; // Not on every picture again.
        const std::string key = fmt::format("{} {} {} {}", name, from.x, from.y, size.w);
        CtrTexture *&t = all[key];
        if (!t && (!failed.contains(key) || r._frame - failed[key] > 60) && !(t = r.reduced(name, from, size.w, size.h))) failed[key] = r._frame;
        if (t) t->lastUse = r._frame;
        return t;
    }
    void copy(const char *name, const Recti &from, const Recti &to, Color color = WHITE) { r.drawTexture(small(name, from, to.size()), to, color); }

    void leave(const Recti &a) {
        const Recti from = eight ? hallpiece::exit8 : hallpiece::exit7, at(a.x + (a.w - from.w) / 2, a.y + (a.h - from.h) / 2, from.w, from.h);
        shade(at); part(made(HALL_PIECES), from, at, gray(pressed(a) ? 190 : 255));
    }

    void tabs(int active) {
        for (int i = 0; i < 5; i++) {
            const Recti from = hallpiece::tab(i, eight && i == active), at(2 + i * 64 - i / 4, eight ? 207 : 206, 62, eight ? 24 : 26);
            shade(at); part(made(HALL_PIECES), {from.x, from.y, at.w, at.h}, at, gray(pressed(hallTab(i)) ? 190 : !eight && i == active ? 165 : 255));
            if (i == active) r.outline({at.x - 1, at.y - 1, at.w + 2, at.h + 2}, Color(236, 214, 130));
        }
    }

    /** @return Where the next line goes. */
    int flow(GUIFont *font, const std::string &text, int x, int y, int w, int step, Color color = WHITE, bool draw = true, int bottom = 1000, int align = 0, bool plain = false) {
        const std::string lines = font->WrapText(text, w, 0);
        for (size_t from = 0; from <= lines.size();) {
            const size_t to = std::min(lines.find('\n', from), lines.size());
            if (draw && y + step <= bottom + 3) { if (plain) ink(font, lines.substr(from, to - from), align ? x + w / 2 : x, y, color, align); else r.write(font, lines.substr(from, to - from), align ? x + w / 2 : x, y, color, align); }
            y += step; from = to + 1;
        }
        return y;
    }

    void line(int x, int y, int w) { r.box({x, y, w, 1}, Color(12, 12, 12, 230)); r.box({x, y + 1, w, 1}, Color(112, 116, 110, 115)); }

    void head(const std::string &left, const std::string &right, const std::string &middle = "", Color rightColor = WHITE) {
        inset({16, 8, 368, 24});
        GUIFont *font = &*assets->pFontArrus;
        if (!right.empty()) r.write(font, right, 376, 10, rightColor, 2);
        if (!middle.empty()) { GUIFont *f = fitting(middle, 352, {font, &*assets->pFontCreate, &*assets->pFontSmallnum}); r.write(f, middle, 200, f == font ? 10 : 12, HALL_GOLD, 1); }
        if (!left.empty()) { GUIFont *f = fitting(left, 340 - (right.empty() ? 0 : width(font, right)), {font, &*assets->pFontCreate, &*assets->pFontSmallnum}); r.write(f, left, 24, f == font ? 10 : 12, HALL_GOLD); }
    }

    void pair(GUIFont *font, const std::string &name, const std::string &value, int x0, int x1, int y, Color color = WHITE, Color nameColor = WHITE) { r.write(font, name, x0, y, nameColor); r.write(font, value, x1, y, color, 2); }
    /** The part behind the slash is always white, like in the game. */
    void amount(GUIFont *font, const std::string &name, int now, int most, int x0, int x1, int y, bool immune = false) {
        const Color color = UI_GetHealthManaAndOtherQualitiesStringColor(now, most);
        r.write(font, name, x0, y, WHITE);
        if (immune) { r.write(font, localization->str(LSTR_IMMUNE), x1, y, color, 2); return; }
        const std::string rest = fmt::format(" / {}", most);
        r.write(font, rest, x1, y, WHITE, 2);
        r.write(font, fmt::format("{}", now), x1 - width(font, rest), y, color, 2);
    }

    // ---------------------------------------- Portraits ----------------------------------------

    #ifdef HALL_EIGHT
    static int heroes() { return ctrHeroes(); }
#else
    static int heroes() { return 4; }
#endif
    static bool isActive(int i) { return pParty->hasActiveCharacter() && pParty->activeCharacterIndex() == i; }

    /** One of them without a frame, for `fromCanvas`. */
    static CtrPanelPart face(int i, int x, int y, int w) {
        if (isMm8()) { const float k = w / 59.0f; return {ctrPortrait(i), {int(std::lround(x - 7 * k)), int(std::lround(y - k)), int(std::lround(69 * k)), int(std::lround(92 * k))}}; }
        static constexpr int xs[] = {29, 144, 259, 374};
        return {{xs[i], 384, 70, 89}, {x, y, w, w * 81 / 64}};
    }
    static int faceHeight(int w) { return isMm8() ? w * 79 / 59 : w * 81 / 64; }

    void faces(std::span<const std::pair<int, Recti>> all) { // The places of their pictures. Their light comes on top.
        r.onScreen(r._bottom, false, [&] {
            for (const auto &[i, a] : all) if (!eight) { shade(a); if (isActive(i)) r.outline({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, HALL_LIT); }
                else { r.use({r._white}); r.ellipse(Rectf(a.x + 1.5f, a.y + 2.5f, a.w, a.h), 0.5f, 0.5f, 0.5f, 0.5f, black(0.5f)); }
        });
        std::vector<CtrPanelPart> parts;
        for (const auto &[i, a] : all) parts.push_back(face(i, a.x, a.y, a.w));
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.fromCanvas(parts, WHITE);
        if (eight) r.onScreen(r._bottom, false, [&] { for (const auto &[i, a] : all) if (isActive(i)) r.ring(Rectf(a.x + 0.5f, a.y + 0.5f, a.w - 1, a.h - 1), 1.6f, HALL_LIT); });
    }

    void bars(int i, int x, int y) { // Health and spell points, one above the other. 61 x 9 with all of the edge.
        static constexpr Color DARK(16, 20, 18), BRIGHT(110, 124, 112);
        const Character &c = pParty->pCharacters[i];
        const float health = std::clamp(float(c.health) / std::max(1, c.GetMaxHealth()), 0.0f, 1.0f), mana = std::clamp(float(c.mana) / std::max(1, c.GetMaxMana()), 0.0f, 1.0f);
        for (int k = 0; k < 2; k++) {
            const Recti a(x, y + k * 5, 59, 3);
            const float full = k ? mana : health;
            r.box({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, DARK);
            r.box({a.x, a.y + a.h, a.w + 1, 1}, BRIGHT); r.box({a.x + a.w, a.y, 1, a.h}, BRIGHT);
            if (full <= 0) continue;
            const Color c = k ? Color(70, 130, 235) : full > 0.5f ? Color(45, 190, 70) : full > 0.25f ? Color(235, 205, 50) : Color(225, 45, 35), lit(c.r + (255 - c.r) / 2, c.g + (255 - c.g) / 2, c.b + (255 - c.b) / 2);
            const int w = std::max(1, int(a.w * full + 0.5f));
            r.box({a.x, a.y, w, a.h}, c); r.box({a.x, a.y, w, 1}, lit);
        }
    }

    // All of them as large as while playing, with their bars.
    static Recti stripPlace(int i, int y) { return isMm8() ? Recti(64 * i + 3, y, 59, 79) : Recti(80 * i, y, 80, 84); }
    void strip(int y) {
        if (eight) {
            r.onScreen(r._bottom, false, [&] { for (int i = 0; i < heroes(); i++) bars(i, 64 * i + 3, y + 81); });
            std::vector<std::pair<int, Recti>> all;
            for (int i = 0; i < heroes(); i++) all.emplace_back(i, Recti(64 * i + 5, y, 55, 74));
            return faces(all);
        }
        static constexpr int xs[] = {20, 135, 250, 365};
        std::vector<CtrPanelPart> parts;
        for (int i = 0; i < 4; i++) parts.push_back({{xs[i], 382, 88, 92}, stripPlace(i, y)});
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.onScreen(r._bottom, false, [&] { line(0, y - 2, 320); line(0, y + 84, 320); });
        r.fromCanvas(parts, WHITE);
    }

    // ---------------------------------------- Gold and food ----------------------------------------

    void coins(int x, int cy) {
        if (eight) return r.drawThing(r.thing("scorebg", {94, 0, 48, 23}), x + 22, cy);
        HallImage image = hallImage("coinsm");
        const int w = 34, h = int(image->height()) * w / std::max<int>(1, image->width());
        r.picture(image, Recti({}, image->size()), {x + 1, cy - h / 2 + 2, w, h}, black(0.45f)); r.picture(image, Recti({}, image->size()), {x, cy - h / 2, w, h}, WHITE);
    }
    void food(int cx, int cy, float scale = 1) {
        if (eight) return r.drawThing(r.thing("scorebg", {0, 0, 46, 23}), cx, cy);
        static CtrTexture *apple = nullptr;
        if (!apple) apple = r.kept("saal-apfel", [&]() -> CtrTexture * { try { return CtrTexture::create(ctrHallApple()); } catch (const std::bad_alloc &) { return nullptr; } });
        if (!apple) return;
        apple->lastUse = r._frame;
        C3D_TexSetFilter(&apple->tex, GPU_LINEAR, GPU_LINEAR);
        const int w = std::lround(apple->size.w * scale), h = std::lround(apple->size.h * scale);
        r.drawTexture(apple, {cx - w / 2 + 1, cy - h / 2 + 2, w, h}, black(0.4f)); r.drawTexture(apple, {cx - w / 2, cy - h / 2, w, h});
    }

    // ---------------------------------------- What is explained ----------------------------------------

    static GUIFont *notes() { if (!assets->pFontBookOnlyShadow) assets->pFontBookOnlyShadow = GUIFont::LoadFont("autonote.fnt"); return &*assets->pFontBookOnlyShadow; }
    static GUIFont *names() { if (!assets->pFontBookLloyds) assets->pFontBookLloyds = GUIFont::LoadFont("spell.fnt"); return &*assets->pFontBookLloyds; }
    static GUIFont *titles() { if (!assets->pFontBookTitle) assets->pFontBookTitle = GUIFont::LoadFont("book2.fnt"); return &*assets->pFontBookTitle; }

    static constexpr Recti WINDOW = {16, 40, 368, 192};

    void advice(const std::string &text) { popup(WINDOW); flow(&*assets->pFontCreate, text, 36, 64, 328, 19); }

    void explained(const std::string &title, const std::string &text) {
        popup(WINDOW);
        r.write(&*assets->pFontArrus, title, 200, 50, HALL_GOLD, 1);
        GUIFont *small = &*assets->pFontSmallnum;
        int step = 15;
        while (step > 11 && flow(small, text, 34, 74, 332, step, WHITE, false) > 222) step--;
        flow(small, text, 34, 74, 332, step, WHITE, true, 226);
    }

    static Color tint(const Item &item) { return item.IsBroken() ? Color(255, 0, 0) : !item.IsIdentified() ? Color(0, 255, 0) : WHITE; }
    static void once(Item *item) { // Says something about it only once.
        static const Item *last = nullptr; static ItemId lastId = ITEM_NULL;
        identifyOrRepairReactionPlayed = item == last && item->itemId == lastId;
        last = item; lastId = item->itemId;
    }

    void item(Item *item, int bottom) {
        CtrItemText text;
        ctrItemText = &text;
        GameUI_DrawItemInfo(item);
        ctrItemText = nullptr;
        if (text.name.empty()) return;
        GUIFont *title = &*assets->pFontArrus, *font = &*assets->pFontCreate, *small = &*assets->pFontSmallnum;
        // Beside a picture as long as there's room for all of it, then without.
        auto write = [&](const Recti &a, bool compact, int step, bool draw) {
            const int x = a.x + 18, w = a.w - 36, x1 = x + w;
            int y = a.y + 10;
            GUIFont *f = fitting(text.name, w, {title, font, small});
            if (draw) r.write(f, text.name, a.x + a.w / 2, y + 2 * (f != title), HALL_GOLD, 1);
            y += 24;
            std::string row;
            for (const auto &[name, value] : text.facts) {
                if (value.empty()) { y = flow(small, name, x, y + 1, w, step, WHITE, draw) + 2; continue; }
                if (width(font, name) + 12 + width(font, value) > w) { y = flow(small, name + ": " + value, x, y + 1, w, step, WHITE, draw) + 2; continue; }
                if (compact) { row += (row.empty() ? "" : "    ") + name + ": " + value; continue; }
                if (draw) pair(font, name, value, x, x1, y, WHITE, HALL_GOLD);
                y += 17;
            }
            if (!row.empty()) y = flow(small, row, x, y, w, step, WHITE, draw) + 2;
            if (!text.warning.empty()) { if (draw) r.write(font, text.warning, a.x + a.w / 2, text.facts.empty() ? a.y + a.h / 2 - 8 : y, HALL_RED, 1); y += 17; }
            if (!text.description.empty()) { if (draw && !text.facts.empty()) line(x, y + 2, w); y = flow(small, text.description, x, y + 7, w, step, WHITE, draw, a.y + a.h - 10); }
            return y;
        };
        const Recti beside(122, 8, 262, bottom - 8), whole(16, 8, 368, bottom - 8);
        const int low = bottom - 11;
        for (int k = 0; k < 6; k++) {
            const bool picture = k < 3, compact = k == 2 || k == 4 || k == 5;
            const int step = k % 3 == 0 ? 15 : k % 3 == 1 ? 13 : 12;
            const Recti &a = picture ? beside : whole;
            if (k < 5 && write(a, compact, step, false) > low) continue;
            if (picture) {
                const Recti window(16, 8, 96, bottom - 8);
                inset(window, HALL_SECOND);
                HallImage icon = hallImage(item->GetIconName());
                const float scale = std::min({1.0f, (window.w - 12.0f) / icon->width(), (window.h - 12.0f) / icon->height()});
                const int w = icon->width() * scale, h = icon->height() * scale;
                const Recti at(window.x + (window.w - w) / 2, window.y + (window.h - h) / 2, w, h);
                r.picture(icon, Recti({}, icon->size()), {at.x + 3, at.y + 4, w, h}, Color(0, 0, 0, 130));
                r.picture(icon, Recti({}, icon->size()), at, item->IsBroken() ? Color(255, 0, 0) : WHITE);
            }
            popup(a);
            write(a, compact, step, true);
            return;
        }
    }

    // ---------------------------------------- The character ----------------------------------------

    void stats(bool top) {
        Character &c = pParty->activeCharacter();
        auto str = [](LstrId id) { return std::string(localization->str(id)); };
        std::string title, text;
        const bool known = hint(&title, &text);
        if (!top) {
            r.onScreen(r._bottom, true, [&] {
                ground(false);
                inset({6, 6, 164, 190}); inset({180, 6, 134, 82}); inset({180, 98, 134, 98});
                GUIFont *font = &*assets->pFontSmallnum;
                auto lit = [&](const Recti &a, const std::string &name) { if (known && name == title) r.box(a, Color(250, 214, 110, 60)); };
                const std::tuple<LstrId, int, int> attributes[] = {{LSTR_MIGHT, c.GetActualMight(), c.GetBaseMight()}, {LSTR_INTELLECT, c.GetActualIntelligence(), c.GetBaseIntelligence()},
                    {LSTR_PERSONALITY, c.GetActualPersonality(), c.GetBasePersonality()}, {LSTR_ENDURANCE, c.GetActualEndurance(), c.GetBaseEndurance()}, {LSTR_ACCURACY, c.GetActualAccuracy(), c.GetBaseAccuracy()},
                    {LSTR_SPEED, c.GetActualSpeed(), c.GetBaseSpeed()}, {LSTR_LUCK, c.GetActualLuck(), c.GetBaseLuck()}};
                for (int i = 0; i < 7; i++) { lit({8, 9 + i * 26, 160, 24}, str(std::get<0>(attributes[i]))); amount(font, str(std::get<0>(attributes[i])), std::get<1>(attributes[i]), std::get<2>(attributes[i]), 14, 162, 14 + i * 26); }
                const std::pair<LstrId, std::string> fight[] = {{LSTR_ATTACK, fmt::format("{:+}", c.GetActualAttack(false))}, {LSTR_DAMAGE, c.GetMeleeDamageString()}, {LSTR_SHOOT, fmt::format("{:+}", c.GetRangedAttack())}, {LSTR_DAMAGE, c.GetRangedDamageString()}};
                const LstrId fightTitles[] = {LSTR_ATTACK_BONUS, LSTR_ATTACK_DAMAGE, LSTR_SHOOT_BONUS, LSTR_SHOOT_DAMAGE};
                for (int i = 0; i < 4; i++) { lit({182, 8 + i * 19, 130, 19}, str(fightTitles[i])); pair(font, str(fight[i].first), fight[i].second, 187, 307, 11 + i * 19); }
                const std::tuple<LstrId, Attribute, DamageType> all[] = {{LSTR_FIRE, ATTRIBUTE_RESIST_FIRE, DAMAGE_FIRE}, {LSTR_AIR, ATTRIBUTE_RESIST_AIR, DAMAGE_AIR}, {LSTR_WATER, ATTRIBUTE_RESIST_WATER, DAMAGE_WATER}, {LSTR_EARTH, ATTRIBUTE_RESIST_EARTH, DAMAGE_EARTH}, {LSTR_MIND, ATTRIBUTE_RESIST_MIND, DAMAGE_MIND}, {LSTR_BODY, ATTRIBUTE_RESIST_BODY, DAMAGE_BODY}};
                for (int i = 0; i < 6; i++) {
                    const auto &[name, attribute, type] = all[i];
                    lit({182, 99 + i * 16, 130, 16}, str(name));
                    bool immune = i >= 4 && c.classType == CLASS_LICH;
#ifdef HALL_EIGHT
                    if (eight) immune = i >= 4 && c.GetBaseResistance(attribute) == MM8_IMMUNE_RESISTANCE;
#endif
                    amount(font, str(name), c.GetActualResistance(attribute), c.GetBaseResistance(attribute), 187, 307, 101 + i * 16, immune);
                }
                tabs(0);
            });
            return;
        }
        const std::string points = fmt::format("{}: {}", str(LSTR_SKILL_POINTS), c.uSkillPoints);
        r.onScreen(r._top, true, [&] {
            ground(true);
            head(NameAndTitle(c.name, c.classType), points, "", c.uSkillPoints ? HALL_GREEN : WHITE);
            if (known) return explained(title, text);
            GUIFont *font = &*assets->pFontArrus;
            inset({16, 40, 98, 132}, HALL_SECOND); inset({16, 180, 98, 52});
            const std::string name(localization->className(c.classType));
            GUIFont *f = fitting(name, 90, {font, &*assets->pFontCreate, &*assets->pFontSmallnum});
            if (width(f, name) > 90) flow(f, name, 20, 191, 90, 15, HALL_GOLD, true, 230, 1); else r.write(f, name, 65, f == font ? 197 : 199, HALL_GOLD, 1);
            inset({124, 40, 260, 60}); inset({124, 108, 260, 60}); inset({124, 176, 260, 56});
            amount(font, str(LSTR_LEVEL), c.GetActualLevel(), c.GetBaseLevel(), 134, 374, 42);
            pair(font, str(LSTR_EXPERIENCE), fmt::format("{}", c.experience), 134, 374, 61, c.GetExperienceDisplayColor());
            amount(font, str(LSTR_AGE), c.GetActualAge(), c.GetBaseAge(), 134, 374, 80);
            amount(font, str(LSTR_HIT_POINTS), c.health, c.GetMaxHealth(), 134, 374, 110);
            amount(font, str(LSTR_SPELL_POINTS), c.mana, c.GetMaxMana(), 134, 374, 129);
            amount(font, str(LSTR_ARMOR_CLASS), c.GetActualAC(), c.GetBaseAC(), 134, 374, 148);
            const Condition condition = c.GetMajorConditionIdx();
            pair(font, str(LSTR_CONDITION), std::string(localization->characterConditionName(condition)), 134, 374, 181, GetConditionDrawColor(condition));
            pair(font, str(LSTR_QUICK_SPELL), c.uQuickSpell != SPELL_NONE ? pSpellStats->pInfos[c.uQuickSpell].pShortName : str(LSTR_NONE), 134, 374, 205);
#ifdef HALL_EIGHT
            if (eight) if (extern GraphicsImage *ctrFace(int i); GraphicsImage *picture = ctrFace(pParty->activeCharacterIndex())) if (CtrTexture *t = r.textureOf(picture)) { oval(t, Recti({}, t->size), Recti(21, 47, 88, 117)); }
#endif
        });
        if (known || eight) return;
        const CtrPanelPart hero = {face(pParty->activeCharacterIndex(), 0, 0, 64).canvas, {16, 44, 98, 124}};
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.fromCanvas({&hero, 1}, WHITE);
    }

    /** An oval part of a picture, with its shadow. */
    void oval(CtrTexture *t, const Recti &from, const Recti &to, bool shadow = true) {
        if (shadow) { r.use({r._white}); r.ellipse(Rectf(to.x + 1, to.y + 2, to.w + 2, to.h + 2), 0.5f, 0.5f, 0.5f, 0.5f, black(0.3f)); r.ellipse(Rectf(to.x + 2, to.y + 3, to.w, to.h), 0.5f, 0.5f, 0.5f, 0.5f, black(0.35f)); }
        t->lastUse = r._frame;
        C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
        r.use({t});
        r.ellipse(Rectf(to.x, to.y, to.w, to.h), t->u(from.x), t->v(from.y), t->u(from.x + from.w), t->v(from.y + from.h), WHITE);
    }

    void skills(bool top) {
        Character &c = pParty->activeCharacter();
        const Pointi pointer = mouse->position();
        auto canRaise = [&](Skill skill) { const int level = c.getSkillValue(skill).level(); return c.uSkillPoints > level && skills_max_level[skill] > level && skills_max_level[skill] != 1; };
        if (!top) {
            r.onScreen(r._bottom, true, [&] {
                ground(false);
                inset({6, 6, 150, 190}); inset({164, 6, 150, 190});
                GUIFont *font = &*assets->pFontLucida;
                for (const SkillRow &row : skillRows()) {
                    const Recti &a = row.screen;
                    const int y = a.y + (a.h - 17) / 2;
                    if (row.header || row.skill == SKILL_INVALID) { r.write(font, localization->str(row.title), a.x + (row.header ? 4 : 10), y, row.header ? HALL_GOLD : WHITE); continue; }
                    if (row.canvas.contains(pointer)) r.box(a, Color(250, 214, 110, 60));
                    const Color color = canRaise(row.skill) ? HALL_BLUE : WHITE;
                    const std::string name = characterSkillName(c, row.skill);
                    r.write(fitting(name, a.w - 34, {font, names(), &*assets->pFontSmallnum}), name, a.x + 10, y, color);
                    r.write(font, skills_max_level[row.skill] == 1 ? "-" : fmt::format("{}", c.getSkillValue(row.skill).level()), a.x + a.w - 6, y, color, 2);
                }
                tabs(1);
            });
            return;
        }
        r.onScreen(r._top, true, [&] {
            ground(true);
            head(c.name, fmt::format("{}: {}", localization->str(LSTR_SKILL_POINTS), c.uSkillPoints), "", c.uSkillPoints ? HALL_GREEN : WHITE);
            for (const SkillRow &row : skillRows()) if (row.skill != SKILL_INVALID && row.canvas.contains(pointer)) {
                const CombinedSkillValue value = c.getSkillValue(row.skill);
                popup(WINDOW);
                GUIFont *small = &*assets->pFontSmallnum;
                r.write(&*assets->pFontArrus, characterSkillName(c, row.skill), 200, 50, HALL_GOLD, 1);
                r.write(small, value.mastery() == MASTERY_NONE || value.mastery() == MASTERY_NOVICE ? fmt::format("{} {}", localization->str(LSTR_LEVEL), value.level()) : fmt::format("{} {}, {}", localization->str(LSTR_LEVEL), value.level(), localization->masteryName(value.mastery())), 362, 54, WHITE, 2);
                const int most = value.mastery() == MASTERY_GRANDMASTER ? 4 : value.mastery() == MASTERY_MASTER ? 3 : value.mastery() == MASTERY_EXPERT ? 2 : 1;
                const std::pair<LstrId, std::string> levels[] = {{LSTR_NORMAL, std::string(localization->skillDescriptionNormal(row.skill))}, {LSTR_EXPERT, std::string(localization->skillDescriptionExpert(row.skill))}, {LSTR_MASTER, std::string(localization->skillDescriptionMaster(row.skill))}, {LSTR_GRAND_1, std::string(localization->skillDescriptionGrand(row.skill))}};
                auto write = [&](int step, bool draw) {
                    int y = flow(small, std::string(localization->skillDescription(row.skill)), 36, 73, 328, step, WHITE, draw) + 2;
                    if (draw) line(36, y, 328);
                    y += 5;
                    for (int i = 0; i < 4; i++) if (!levels[i].second.empty()) { if (draw) r.write(small, localization->str(levels[i].first), 36, y, HALL_GOLD); y = flow(small, levels[i].second, 96, y, 268, step, i < most ? WHITE : HALL_PALE, draw) + 1; }
                    return y;
                };
                const int left = skills_max_level[row.skill] > value.level() && skills_max_level[row.skill] != 1;
                int step = 14;
                while (step > 10 && write(step, false) > (left ? 208 : 222)) step--;
                write(step, true);
                if (left) r.write(small, canRaise(row.skill) ? fmt::format("Tap again to raise it to {}", value.level() + 1) : fmt::format("The next level takes {} points", value.level() + 1), 200, 209, canRaise(row.skill) ? HALL_BLUE : WHITE, 1);
                return;
            }
            advice("Tap a skill to read about it, and once more to raise it.\n\nSkill points are awarded whenever your character trains for a new level.");
        });
    }

    void awards(bool top) {
        if (!top) {
            r.onScreen(r._bottom, true, [&] { ground(false); });
            strip(12);
            r.onScreen(r._bottom, false, [&] { slabs(); tabs(3); });
            return;
        }
        auto *window = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
        Character &c = pParty->activeCharacter();
        r.onScreen(r._top, true, [&] {
            ground(true);
            inset({16, 8, 368, 24});
            GUIFont *font = &*assets->pFontArrus;
            const std::string before = std::string(localization->str(LSTR_AWARDS_FOR)) + " ", name = NameAndTitle(c.name, c.classType);
            r.write(font, before, 24, 10, WHITE);
            GUIFont *f = fitting(name, 350 - width(font, before), {font, &*assets->pFontCreate, &*assets->pFontSmallnum});
            r.write(f, name, 24 + width(font, before), f == font ? 10 : 12, HALL_GOLD);
            popup(WINDOW);
            int y = 52;
            if (window) for (const auto &[text, color] : window->awardsFromHere()) {
                const int next = flow(font, text, 38, y, 324, 18, WHITE, false) + 5;
                if (next > 228) break;
                flow(font, text, 38, y, 324, 18, color);
                y = next;
            }
        });
    }

    static constexpr int CELL = 15;
    static constexpr Recti FIGURE = {224, 6, 90, 190};
    static Recti owner(int i) { return isMm8() ? Recti(6 + i * 43, 147, 37, 49) : Recti(8 + i * 53, 146, 40, 50); }

    void held(const Item &item, Pointi otherwise, float scale) { // Under the stylus.
        if (item.itemId == ITEM_NULL) return;
        HallImage icon = hallImage(item.GetIconName());
        const Pointi at = CtrPanel::stylus.x < 0 ? otherwise : CtrPanel::stylus, offset = mouse->pickedItemOffset;
        r.picture(icon, Recti({}, icon->size()), inSight({int(at.x + offset.x * scale), int(at.y + offset.y * scale), int(icon->width() * scale), int(icon->height() * scale)}), tint(item));
    }

    void inventory(bool top) {
        extern Item **ctrHintItem;
        Item *item = pParty->pPickedItem.itemId != ITEM_NULL ? &pParty->pPickedItem : nullptr;
        Character &c = pParty->activeCharacter();
        const bool casting = current_screen_type == SCREEN_CASTING; // A spell for an item.
        if (top) {
            if (!item) { ctrHintItem = &item; Inventory_ItemPopupAndAlchemy(); ctrHintItem = nullptr; }
            r.onScreen(r._top, true, [&] {
                ground(true);
                if (item) { once(item); return this->item(item, 232); }
                head("", "", NameAndTitle(c.name, c.classType));
                advice(casting ? "Touch the item that the spell is for.\n\nTap a portrait for somebody else's items." : "Drag an item onto the figure to put it on, or onto a portrait to give it to somebody.\n\nHold L and touch an item to only look at it.");
            });
            return;
        }
        r.onScreen(r._bottom, true, [&] {
            ground(false);
            const Recti grid(6, 6, 14 * CELL, 9 * CELL); // Its own lines, as those of the picture would get lost when it's made smaller.
            r.picture(hallImage(kind("fr_inven")), eight ? Recti(4, 6, 448, 288) : Recti(3, 3, 448, 288), grid, WHITE);
            for (int x = CELL; x < grid.w; x += CELL) r.box({grid.x + x, grid.y, 1, grid.h}, Color(8, 8, 8));
            for (int y = CELL; y < grid.h; y += CELL) r.box({grid.x, grid.y + y, grid.w, 1}, Color(8, 8, 8));
            sunk(grid);
            for (InventoryEntry entry : c.inventory.entries()) if (entry.zone() == INVENTORY_ZONE_GRID) {
                const Recti cells = entry.geometry();
                HallImage icon = hallImage(entry->GetIconName());
                const float scale = CELL / 32.0f, w = icon->width() * scale, h = icon->height() * scale;
                const Recti at(std::lround(6 + cells.x * CELL + (cells.w * CELL - w) / 2), std::lround(6 + cells.y * CELL + (cells.h * CELL - h) / 2), std::lround(w), std::lround(h));
                r.picture(icon, Recti({}, icon->size()), at, tint(*entry.get()));
            }
            if (casting) leave({120, 200, 82, 40}); else tabs(2);
            bevel(FIGURE, eight ? Color(10, 14, 14) : Color(20, 20, 18), eight ? Color(112, 130, 130) : Color(158, 162, 148));
        });
        const CtrPanelPart figure = {figurePart(), FIGURE};
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.fromCanvas({&figure, 1}, WHITE);
        std::vector<std::pair<int, Recti>> all;
        for (int i = 0; i < heroes(); i++) all.emplace_back(i, owner(i));
        faces(all);
        r.onScreen(r._bottom, false, [&] {
            if (ringscreenactive() && ui_character_inventory_magnification_glass) r.DrawQuad2D(ui_character_inventory_magnification_glass, {283, 164});
            held(pParty->pPickedItem, {112, 72}, CELL / 32.0f);
        });
    }
    static Recti figurePart() { return isMm8() ? Recti(472, 28, 154, 338) : Recti(477, 8, 156, 342); }

    // ---------------------------------------- Chests & shops ----------------------------------------

    static constexpr Recti GOODS = {6, 6, 256, 192};
    static Recti goodsPart() {
#ifdef HALL_EIGHT
        return ctrGoodsArea();
#else
        return {8, 8, 460, 344};
#endif
    }
    static Recti buyer(int i) { return isMm8() ? Recti(271, 3 + i * 47, 35, 46) : Recti(270, 5 + i * 59, 42, 53); }

    void goods(bool top) {
        const bool shop = CtrPanel::layout() == LAYOUT_SHOP;
        if (!top) {
            r.onScreen(r._bottom, true, [&] {
                ground(false);
                sunk(GOODS);
                slabs();
                purse();
            });
            const CtrPanelPart part = {goodsPart(), GOODS};
            C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
            r.fromCanvas({&part, 1}, WHITE);
            std::vector<std::pair<int, Recti>> all;
            for (int i = 0; i < heroes(); i++) all.emplace_back(i, buyer(i));
            faces(all);
            if (!shop) r.onScreen(r._bottom, false, [&] { held(pParty->pPickedItem, {130, 100}, 256 / 460.0f); });
            return;
        }
        Item *item = !shop && pParty->pPickedItem.itemId != ITEM_NULL ? &pParty->pPickedItem : touchedItem();
        Character &c = pParty->activeCharacter();
        r.onScreen(r._top, true, [&] {
            ground(true);
            GUIFont *font = &*assets->pFontCreate;
            int bottom = 232;
            if (shop && !sideText.empty()) { // The price, and what else the shopkeeper says.
                const std::string lines = font->WrapText(sideText, 340, 0);
                const int count = 1 + std::ranges::count(lines, '\n'), h = std::min(count * 16 + 10, 150);
                if (item) { bottom = 232 - h - 8; inset({16, 232 - h, 368, h}); GUIWindow::DrawTitleText(font, 0, 0, WHITE, lines, 3, Recti(24, 232 - h + 4, 352, h)); }
                else { head("", "", ctrStatusText); popup(WINDOW); GUIWindow::DrawTitleText(font, 0, 0, WHITE, lines, 3, Recti(24, 136 - h / 2, 352, h)); return; }
            }
            if (item) { once(item); return this->item(item, bottom); }
            head("", "", shop ? ctrStatusText : NameAndTitle(c.name, c.classType));
            advice(shop ? "Touch something to see what it is and what it costs. Touch it again to go ahead." : "Drag an item onto a portrait to give it to somebody. Tap the portrait of the active character to see the inventory.\n\nHold L and touch an item to only look at it.");
        });
    }
    void purse(int x = 132, int y = 208) { // How much gold there is.
        inset({x, y, 78, 22});
        const std::string gold = fmt::format("{}", pParty->GetGold());
        r.write(fitting(gold, 72, {&*assets->pFontCreate, &*assets->pFontSmallnum}), gold, x + 39, y + 3, WHITE, 1);
        coins(x + 84, y + 11);
    }

    // ---------------------------------------- Magic ----------------------------------------

    void spell(SpellId spell) {
        if (!pParty->hasActiveCharacter() || !pGUIWindow_CurrentMenu) return ground(true);
        Character &c = pParty->activeCharacter();
        ground(true);
        head(c.name, fmt::format("{}: {} / {}", localization->str(LSTR_SPELL_POINTS), c.mana, c.GetMaxMana()));
        const Skill skill = skillForMagicSchool(c.lastOpenedSpellbookPage);
        const Mastery mastery = c.getSkillValue(skill).mastery();
        if (spell == SPELL_NONE || mastery == MASTERY_NONE) {
            const bool any = mastery != MASTERY_NONE && std::ranges::any_of(pGUIWindow_CurrentMenu->vButtons, [](GUIButton *button) { return button->msg == UIMSG_SelectSpell; });
            return advice(any ? "Tap a spell to read about it, and once more to cast it." : "No spells here yet. Guilds teach the skills of magic, and sell the books.");
        }
        const SpellInfo &info = pSpellStats->pInfos[spell];
        GUIFont *small = &*assets->pFontSmallnum;
        const std::pair<LstrId, std::string> levels[] = {{LSTR_NORMAL, info.pBasicSkillDesc}, {LSTR_EXPERT, info.pExpertSkillDesc}, {LSTR_MASTER, info.pMasterSkillDesc}, {LSTR_GRAND_1, info.pGrandmasterSkillDesc}};
        const int most = mastery == MASTERY_GRANDMASTER ? 4 : mastery == MASTERY_MASTER ? 3 : mastery == MASTERY_EXPERT ? 2 : 1;
        const std::string cost = fmt::format("{}: {}", localization->str(LSTR_SP_COST), spellManaCost(spell, mastery));
        auto write = [&](const Recti &a, int step, bool draw) {
            const int x = a.x + 18, w = a.w - 34;
            if (draw) { GUIFont *f = fitting(info.name, w, {&*assets->pFontArrus, &*assets->pFontCreate}); r.write(f, info.name, a.x + a.w / 2, a.y + 10, HALL_GOLD, 1); }
            int y = flow(small, info.pDescription, x, a.y + 32, w, step, WHITE, draw) + 2;
            if (draw) line(x, y, w);
            y += 5;
            for (int i = 0; i < 4; i++) if (!levels[i].second.empty()) { if (draw) r.write(small, localization->str(levels[i].first), x, y, HALL_GOLD); y = flow(small, levels[i].second, x + 52, y, w - 52, step, i < most ? WHITE : HALL_PALE, draw) + 1; }
            return y;
        };
        static constexpr Recti BESIDE(136, 40, 248, 192);
        int step = 14;
        while (step > 11 && write(BESIDE, step, false) > 224) step--;
        if (step == 11) { // Without the picture there's more room.
            step = 14;
            while (step > 10 && write(WINDOW, step, false) > 208) step--;
            popup(WINDOW);
            write(WINDOW, step, true);
            r.write(small, cost, 200, 209, HALL_GOLD, 1);
            return;
        }
        inset({16, 40, 110, 192}, HALL_PAPER);
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_SelectSpell && static_cast<SpellId>(button->msg_param) == spell && !button->vTextures.empty() && button->vTextures[0]) {
            const HallImage icon = button->vTextures[0];
            const float scale = std::min({1.4f, 98.0f / icon->width(), 116.0f / icon->height()});
            const int w = icon->width() * scale, h = icon->height() * scale;
            r.picture(icon, Recti({}, icon->size()), {71 - w / 2, 105 - h / 2, w, h}, WHITE);
        }
        ink(notes(), localization->skillName(skill), 71, 172, HALL_INK, 1);
        ink(notes(), cost, 71, 194, HALL_INK, 1);
        popup(BESIDE);
        write(BESIDE, step, true);
    }

    // ---------------------------------------- Books ----------------------------------------

    void slabs() {
        for (const Slab &slab : CtrRenderer::slabs()) {
            const Recti &a = slab.screen;
            const bool down = pressed(a);
            switch (slab.look) {
            case AS_PLATE: plate(a, slab.label, slab.active, slab.dim); break;
            case AS_EXIT: leave(a); break;
            case AS_SMALL: small(a, slab.label, slab.active); break;
            case AS_REST: {
                if (eight) {
                    static constexpr const char *pictures[] = {"r8h", "rdawn", "r1h", "r5m", "rexit"};
                    const std::string name = std::string(pictures[slab.value - 1]) + (down ? "d" : "u");
                    HallImage image = hallImage(name);
                    const Sizei size = image->size();
                    const Recti at = slab.value == 3 || slab.value == 4 ? Recti(a.x, a.y + 2, 148, 24) : Recti(a.x + (a.w - size.w) / 2, a.y, size.w, size.h);
                    shade(at);
                    if (at.size() == size) r.DrawQuad2D(image, at.topLeft()); else copy(name.c_str(), Recti({}, size), at);
                    if (slab.value == 1) r.write(&*assets->pFontCreate, fmt::format("{}", foodRequiredToRest), a.x + 243, a.y + 14, pParty->GetFood() < foodRequiredToRest ? HALL_RED : WHITE, 1);
                    break;
                }
                stone(a, false, down);
                middle(&*assets->pFontCreate, slab.label, slab.value == 1 ? Recti(a.x, a.y + down, 204, a.h) : Recti(a.x, a.y + down, a.w, a.h), HALL_INK, true);
                if (slab.value == 1) { // How much food that takes.
                    const Recti field(a.x + a.w - 82, a.y + 9, 72, a.h - 18);
                    inset(field, HALL_SECOND);
                    food(field.x + 18, field.y + field.h / 2, 0.8f);
                    ink(&*assets->pFontCreate, fmt::format("{}", foodRequiredToRest), field.x + 50, field.y + 5, pParty->GetFood() < foodRequiredToRest ? Color(170, 20, 10) : HALL_INK, 1);
                }
                break;
            }
            case AS_NOTE: {
                const std::string name = eight ? fmt::format("irt{:02}{}", slab.value, slab.active ? 'r' : 'b') : fmt::format("tab-an-{}{}", slab.value, slab.active ? 'b' : 'a');
                HallImage icon = hallImage(name);
                const Recti from = eight ? Recti(3, 0, 55, 48) : Recti(0, 0, 39, 35);
                const int h = from.h * 34 / from.w;
                r.picture(icon, from, {a.x + 2, a.y + (a.h - h) / 2, 34, h}, WHITE);
                ink(names(), slab.label, a.x + 38, a.y + 9, slab.active ? Color(160, 24, 8) : HALL_INK);
                break;
            }
            default: break;
            }
        }
    }

    void shelf() { // The fronts of its books, the open one is lit.
        static CtrTexture *books = nullptr;
        if (!books) books = r.kept("saal-regal", [&]() -> CtrTexture * { try { return CtrTexture::create(ctrHallShelf()); } catch (const std::bad_alloc &) { return nullptr; } });
        const Recti &a = HALL_SHELF;
        inset(a);
        if (books) {
            books->lastUse = r._frame;
            for (const Slab &slab : CtrRenderer::slabs()) if (slab.look == AS_BOOK) for (int y = 0; y < a.h; y += 8) {
                const int x0 = hallBookEnd(slab.value, y + 4), x1 = hallBookEnd(slab.value + 1, y + 4), h = std::min(8, a.h - y);
                part(books, {x0, y, x1 - x0, h}, {a.x + x0, a.y + y, x1 - x0, h}, gray(slab.active ? 255 : pressed(slab.screen) ? 180 : 110));
            }
        }
        sunk(a);
    }

    void books(bool top) {
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        const bool map = type == hallwindow::MAP;
        if (top) {
#ifdef HALL_EIGHT
            if (eight) { r.onScreen(r._top, true, [&] { ground(true); }); return r.drawMm8Page(map); }
#endif
            r.onScreen(r._top, true, [&] { ground(true); });
            const CtrPanelPart page = map ? CtrPanelPart{{8, 8, 400, 344}, {60, 0, 280, 240}} : CtrPanelPart{{6, 8, 400, 240}, TOP};
            if (map) C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
            r.fromCanvas({&page, 1}, WHITE);
            return;
        }
        r.onScreen(r._bottom, true, [&] {
            ground(false);
            const std::string place = pMapTable->pInfos[engine->_currentLoadedMapId].name;
            const std::string title = map ? place : type == hallwindow::QUESTS ? "Current Quests" : type == hallwindow::NOTES ? "Auto Notes" : type == hallwindow::STORY ? eight ? "Day of the Destroyer" : "The Story" : "Time in Erathia";
            std::string below = clock();
            for (const Slab &slab : CtrRenderer::slabs()) if (slab.look == AS_NOTE && slab.active) below = slab.label;
            const Recti a = eight ? Recti(16, 52, 288, 44) : Recti(166, 8, 138, 86);
            if (!eight) shelf();
            inset(a);
            GUIFont *font = fitting(title, a.w - 8, {&*assets->pFontArrus, &*assets->pFontCreate, &*assets->pFontSmallnum});
            r.write(font, title, a.x + a.w / 2, a.y + (eight ? 3 : 24), HALL_GOLD, 1);
            r.write(&*assets->pFontCreate, below, a.x + a.w / 2, a.y + (eight ? 24 : 48), WHITE, 1);
            if (type == hallwindow::NOTES) inset({16, 102, 288, 68}, HALL_PAPER);
            if (type == hallwindow::TIME) logo({16, 108, 288, 75});
            if (map) {
                inset(eight ? Recti(16, 106, 139, 126) : Recti(16, 104, 139, 128), HALL_PAPER);
#ifdef HALL_EIGHT
                if (eight) { if (CtrTexture *t = r.oval("irb-1", Rectf(83.5f, 4.5f, 104, 104))) r.drawTexture(t, {86 - 53, 168 - 53, t->size.w, t->size.h}); }
                else
#endif
                for (const Slab &slab : CtrRenderer::slabs()) if (slab.look == AS_ARROW) {
                    static constexpr const char *ways[] = {"tabn", "tabw", "tabe", "tabs"};
                    HallImage way = hallImage(std::string(ways[slab.value - 1]) + (pressed(slab.screen) ? "on" : "off"));
                    const Pointi at = slab.screen.topLeft();
                    r.DrawQuad2D(way, at + Pointi(1, 2), black(0.35f)); r.DrawQuad2D(way, at, WHITE);
                }
                for (const Slab &slab : CtrRenderer::slabs()) if (eight && slab.look == AS_ARROW && pressed(slab.screen)) r.ring(Rectf(slab.screen.x + 1, slab.screen.y + 1, slab.screen.w - 2, slab.screen.h - 2), 2, HALL_LIT);
            }
            slabs();
        });
    }

    static std::string clock() {
        const CivilTime time = pParty->GetPlayingTime().toCivilTime();
        return fmt::format("{} {}:{:02} {}", std::string(localization->dayName(time.dayOfWeek - 1)).substr(0, 3), time.hourAmPm, time.minute, localization->amPm(time.isPm));
    }

    void logo(const Recti &a) {
        if (eight) return r.drawLogo(a); // Without anything behind it.
        shade(a);
        copy("loadsave", {5, 5, 450, 118}, a);
    }

    // ---------------------------------------- Rest, overview ----------------------------------------

    /** A picture that fades into what's behind it. */
    void soft(CtrTexture *t, const Recti &from, const Recti &to, int edge) {
        if (!t) return;
        t->lastUse = r._frame;
        C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
        r.use({t});
        const int xs[] = {0, edge, to.w - edge, to.w}, ys[] = {0, edge, to.h - edge, to.h};
        auto at = [&](int i, int k) { return Vertex{float(to.x + xs[i]), float(to.y + ys[k]), 0, t->u(from.x + float(xs[i]) * from.w / to.w), t->v(from.y + float(ys[k]) * from.h / to.h), Color(255, 255, 255, i == 0 || i == 3 || k == 0 || k == 3 ? 0 : 255)}; };
        for (int k = 0; k < 3; k++) for (int i = 0; i < 3; i++) if (Vertex *v = r.allocate(6)) { // Cut from the corner that isn't transparent.
            v[0] = at(i, k); v[1] = at(i + 1, k); v[4] = at(i + 1, k + 1); v[5] = at(i, k + 1);
            if (i + k == 2 && i != 1) { v[2] = v[5]; v[3] = v[1]; } else { v[2] = v[4]; v[3] = v[0]; }
        }
    }

    void rest(bool top) {
        extern HallImage rest_ui_sky_frame_current;
        if (!top) { r.onScreen(r._bottom, true, [&] { ground(false, true); slabs(); }); return; }
        r.onScreen(r._top, true, [&] {
            ground(true, true);
            const Recti sky(10, 8, 380, 100), a(72, 120, 256, 112);
            if (rest_ui_sky_frame_current) { const Sizei size = rest_ui_sky_frame_current->size(); r.picture(rest_ui_sky_frame_current, Recti(size.w * 10 / 400, 0, size.w * 380 / 400, size.h), sky, WHITE); }
            sunk(sky);
            inset(a, eight ? HALL_LEATHER : HALL_SECOND);
            if (eight) { HallImage glass = hallImage("hglass"); const Recti at(a.x + 22, a.y + 7, 52, 97); r.picture(glass, Recti({}, glass->size()), {at.x + 3, at.y + 4, at.w, at.h}, black(0.5f)); r.picture(glass, Recti({}, glass->size()), at, WHITE); }
            else { // Its sand is running.
                const int frame = svcGetSystemTick() / (SYSCLOCK_ARM11 / 30) % 119 + 1;
                HallImage glass = hallImage(fmt::format("hglas{:03}", frame));
                soft(r.textureOf(&*glass), {0, 3, 72, 108}, {a.x + 8, a.y + 2, 72, 108}, 7);
            }
            GUIFont *font = &*assets->pFontArrus;
            const CivilTime time = pParty->GetPlayingTime().toCivilTime();
            const std::pair<std::string, std::string> rows[] = {{localization->str(LSTR_TIME), fmt::format("{}:{:02} {}", time.hourAmPm, time.minute, localization->amPm(time.isPm))}, {localization->str(LSTR_DAY_CAPITALIZED), fmt::format("{}", time.day)}, {localization->str(LSTR_MONTH), fmt::format("{}", time.month)}, {localization->str(LSTR_YEAR), fmt::format("{}", time.year)}};
            for (int i = 0; i < 4; i++) {
                const int x0 = a.x + (eight ? 100 : 94), x1 = a.x + 240, y = a.y + 9 + i * 24;
                if (eight) pair(font, rows[i].first, rows[i].second, x0, x1, y, WHITE, HALL_GOLD);
                else { ink(font, rows[i].first, x0, y, Color(110, 30, 10)); ink(font, rows[i].second, x1, y, HALL_INK, 2); }
            }
        });
    }

    void overview(bool top) {
        auto str = [](LstrId id) { return std::string(localization->str(id)); };
        if (!top) {
            r.onScreen(r._bottom, true, [&] { ground(false); });
            strip(10);
            r.onScreen(r._bottom, false, [&] {
                GUIFont *font = &*assets->pFontArrus;
                inset({16, 106, 288, 46});
                const int reputation = pParty->GetPartyReputation();
                pair(font, str(LSTR_REPUTATION), GetReputationString(reputation), 26, 294, 109, reputation < 0 ? HALL_GREEN : reputation <= 5 ? WHITE : HALL_RED, HALL_GOLD);
                pair(font, str(LSTR_FAME), fmt::format("{}", pParty->fame()), 26, 294, 129, WHITE, HALL_GOLD);
                purse(190, 164);
                inset({58, 164, 60, 22});
                r.write(&*assets->pFontCreate, fmt::format("{}", pParty->GetFood()), 88, 167, WHITE, 1);
                food(33, 175);
                slabs();
            });
            return;
        }
        r.onScreen(r._top, true, [&] {
            ground(true);
            GUIFont *font = &*assets->pFontSmallnum;
            const int n = heroes(), step = n > 4 ? 68 : 85, left = 58;
            inset({6, 6, 388, 20}); inset({6, 32, 46, 202});
            auto column = [&](int i) { const int x = left + i * step; return Recti(x, 32, i < std::max(n, 4) - 1 ? step - 5 : 394 - x, 202); };
            for (int i = 0; i < std::max(n, 4); i++) inset(column(i));
            const LstrId rows[] = {LSTR_LEVEL, LSTR_CLASS, LSTR_HP, LSTR_SP, LSTR_AC, LSTR_ATTACK, LSTR_DMG, LSTR_SHOOT, LSTR_DMG, LSTR_SKILLS, LSTR_POINTS, LSTR_COND, LSTR_QSPELL};
            for (int i = 0; i < 13; i++) r.write(font, str(rows[i]), 9, 35 + i * 15, HALL_GOLD);
            for (int k = 0; k < n; k++) {
                Character &c = pParty->pCharacters[k];
                const Recti a = column(k);
                const int middle = a.x + a.w / 2, space = a.w - 4;
                int y = 35;
                auto fit = [&](std::string text) { // The first word becomes a letter, or the last one gets a full stop.
                    if (size_t gap = text.find(' '); width(font, text) > space && gap != text.npos && std::isalpha(text[0])) text = text.substr(0, 1) + ". " + text.substr(gap + 1);
                    if (width(font, text) > space) { while (text.size() > 1 && width(font, text + ".") > space) text.pop_back(); text += '.'; }
                    return text;
                };
                auto cell = [&](const std::string &text, Color color = WHITE) { r.write(font, fit(text), middle, y, color, 1); y += 15; };
                std::string name = c.name;
                if (size_t gap = name.find(' '); width(font, name) > space && gap != name.npos) name.resize(gap); // The first name is enough.
                r.write(font, fit(name), middle, 8, HALL_GOLD, 1);
                cell(fmt::format("{}", c.GetActualLevel()), c.GetActualLevel() <= c.GetBaseLevel() ? c.GetExperienceDisplayColor() : HALL_GREEN);
                cell(std::string(localization->expand(localization->className(c.classType))));
                cell(fmt::format("{}", c.health), UI_GetHealthManaAndOtherQualitiesStringColor(c.health, c.GetMaxHealth()));
                cell(fmt::format("{}", c.mana), UI_GetHealthManaAndOtherQualitiesStringColor(c.mana, c.GetMaxMana()));
                cell(fmt::format("{}", c.GetActualAC()), UI_GetHealthManaAndOtherQualitiesStringColor(c.GetActualAC(), c.GetBaseAC()));
                cell(fmt::format("{:+}", c.GetActualAttack(false)));
                cell(c.GetMeleeDamageString());
                cell(fmt::format("{:+}", c.GetRangedAttack()));
                cell(c.GetRangedDamageString());
                cell(fmt::format("{}", int(std::ranges::count_if(allVisibleSkills(), [&](Skill skill) { return !!c.pActiveSkills[skill]; }))));
                cell(fmt::format("{}", c.uSkillPoints), c.uSkillPoints ? HALL_GREEN : WHITE);
                cell(std::string(localization->characterConditionName(c.GetMajorConditionIdx())), GetConditionDrawColor(c.GetMajorConditionIdx()));
                cell(c.uQuickSpell != SPELL_NONE ? pSpellStats->pInfos[c.uQuickSpell].pShortName : str(LSTR_NONE));
            }
        });
    }

    // ---------------------------------------- Travel ----------------------------------------

    void beacon(bool top) {
        GUIWindow_LloydsBook *book = hallBeacons();
        if (!book) return;
        const Character &c = pParty->pCharacters[book->caster()];
        const bool recalling = book->isRecalling();
        if (top) {
            r.onScreen(r._top, true, [&] {
                ground(true);
                inset({16, 8, 368, 224}, HALL_PAPER);
                r.write(titles(), localization->str(recalling ? LSTR_RECALL_BEACON : LSTR_SET_BEACON), 200, 18, WHITE, 1);
                int y = flow(notes(), recalling ? "Touch the place that you want to return to." : "Choose a place for the beacon. Later you can return to it from anywhere.", 46, 60, 310, 20, HALL_INK, true, 1000, 0, true) + 10;
                for (int i = 0; i < book->maxBeacons(); i++) if (c.vBeacons[i]) {
                    const CivilDuration d = (c.vBeacons[i]->uBeaconTime - pParty->GetPlayingTime()).toCivilDuration();
                    const std::string left = d.days > 0 ? fmt::format("{} {}", d.days, localization->str(d.days == 1 ? LSTR_DAY_CAPITALIZED : LSTR_DAYS)) : d.hours > 0 ? fmt::format("{} {}", d.hours, localization->str(d.hours == 1 ? LSTR_HOUR : LSTR_HOURS)) : fmt::format("{} {}", d.minutes, localization->str(d.minutes == 1 ? LSTR_MINUTE : LSTR_MINUTES));
                    ink(notes(), fmt::format("{}. {}", i + 1, pMapTable->pInfos[c.vBeacons[i]->mapId].name), 46, y); ink(notes(), left, 354, y, HALL_INK, 2);
                    y += 21;
                }
            });
            return;
        }
        r.onScreen(r._bottom, true, [&] {
            ground(false);
            for (int i = 0; i < book->maxBeacons(); i++) {
                const Recti a = hallBeacon(i);
                if (!c.vBeacons[i]) {
                    if (recalling) continue;
                    inset(a, HALL_PAPER);
                    ink(names(), localization->str(LSTR_AVAILABLE), a.x + a.w / 2, a.y + a.h / 2 - 7, Color(80, 56, 28), 1);
                    continue;
                }
                if (const HallImage &view = c.vBeacons[i]->image) r.picture(view, Recti({}, view->size()), a, WHITE); else fill(a, HALL_LEATHER);
                sunk(a);
                std::string name = pMapTable->pInfos[c.vBeacons[i]->mapId].name;
                while (name.size() > 1 && width(names(), name) > 94) name.pop_back();
                r.write(names(), name, a.x + a.w / 2, a.y + a.h + 3, WHITE, 1);
            }
            for (int i = 0; i < book->maxBeacons(); i++) if (pressed(hallBeacon(i)) && (c.vBeacons[i] || !recalling)) r.outline(hallBeacon(i), HALL_LIT);
            slabs();
        });
    }

    // The map of MM7 has its frame at (8, 8), the one of MM8 is the whole screen.
    static Recti townPlace(const Recti &b) { return isMm8() ? Recti(b.x / 2, b.y / 2, b.w / 2, b.h / 2) : Recti((b.x - 8) * 320 / 460, (b.y - 8) * 240 / 344, b.w * 320 / 460, b.h * 240 / 344); }
    static std::vector<CtrPanelPart> towns() {
        std::vector<CtrPanelPart> result;
        if (pGUIWindow_CurrentMenu) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_ClickTownInTP) { const Recti a = townPlace(button->rect); result.push_back({button->rect, {a.x - 4, a.y - 4, a.w + 8, a.h + 8}}); }
        if (pGUIWindow_CurrentMenu) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_Escape && button->rect.w > 4) { result.push_back({button->rect, portalExit()}); return result; }
        if (pBtn_ExitCancel) result.push_back({pBtn_ExitCancel->rect, portalExit()});
        return result;
    }
    static constexpr Recti PORTAL_EXIT = {130, 209, 60, 26};
    static Recti portalExit() { return isMm8() ? Recti(262, 214, 58, 26) : PORTAL_EXIT; }
    void portal(bool top) {
        const Sizei size = hallImage("townport")->size();
        if (top) { // Those that are known are lit, on both.
            r.onScreen(r._top, true, [&] { ground(true); });
            const CtrPanelPart part = {eight ? Recti(130, 60, 368, 224) : Recti(48, 60, 368, 224), {16, 8, 368, 224}};
            r.fromCanvas({&part, 1}, WHITE);
            r.onScreen(r._top, false, [&] { sunk(part.screen); });
            return;
        }
        r.onScreen(r._bottom, true, [&] { r.box(BOTTOM, Color(0, 0, 0)); });
        const CtrPanelPart part = {Recti(eight ? Pointi(0, 0) : Pointi(8, 8), size), BOTTOM};
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.fromCanvas({&part, 1}, WHITE);
        r.onScreen(r._bottom, false, [&] {
            const std::string title(localization->str(LSTR_TOWN_PORTAL));
            const int w = width(&*assets->pFontArrus, title) + 28;
            if (!eight) plate(PORTAL_EXIT, "Exit"); // The map of MM8 has a button on it, and this one a title.
            else { inset({160 - w / 2, 210, w, 24}); r.write(&*assets->pFontArrus, title, 160, 212, HALL_GOLD, 1); }
            for (const CtrPanelPart &town : towns()) if (town.screen != portalExit()) if (pressed(town.screen)) r.ring(Rectf(town.screen.x, town.screen.y, town.screen.w, town.screen.h), 2, Color(255, 215, 90));
        });
    }

    // ---------------------------------------- Menus ----------------------------------------

    static constexpr Recti LIST7 = {14, 10, 262, 161}, LIST8 = {18, 10, 250, 165};
    static Recti saveRow(int i) { return isMm8() ? Recti(18, 10 + i * 165 / 7, 250, (i + 1) * 165 / 7 - i * 165 / 7) : Recti(14, 10 + i * 23, 262, 23); }
    static Recti saveButton(int i) { return isMm8() ? Recti(40 + i * 124, 182, 116, 42) : Recti(40 + i * 134, 186, 105, 39); }
    static Recti scrollBar() { return isMm8() ? Recti(268, 10, 27, 165) : Recti(284, 10, 21, 161); }

    void painted(const Recti &a, const char *name) { // A label of the menus of MM8, in its red frame.
        const bool down = pressed(a);
        red(a, down);
        const Sizei size = hallImage(name)->size();
        copy(name, {4, 4, size.w - 8, size.h - 8}, {a.x + 6, a.y + 6, a.w - 12, a.h - 12}, gray(down ? 190 : 255));
    }
    void framed(const HallImage &image, const Recti &a) {
        shade({a.x - 2, a.y - 2, a.w + 4, a.h + 4}, 0.5f);
        r.box({a.x - 2, a.y - 2, a.w + 4, a.h + 4}, Color(214, 208, 196)); r.box({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, Color(70, 64, 56));
        if (image) r.picture(image, Recti({}, image->size()), a, WHITE); else r.box(a, Color(12, 12, 12));
    }

    void saves(bool top) {
        const bool saving = current_screen_type == SCREEN_SAVEGAME;
        GUIWindow_SaveLoad *list = saveLoadMenu();
        const std::vector<SavegameSlot> &slots = list->slots();
        if (!top) {
            r.onScreen(r._bottom, true, [&] {
                menu(false);
                const Recti bar = scrollBar(), all = eight ? LIST8 : LIST7;
                if (eight) {
                    shade({all.x, all.y, all.w + bar.w, all.h}, 0.5f);
                    copy("lsave640", {72, 204, 100, 165}, {18, 10, 100, 165}); copy("lsave640", {132, 204, 50, 165}, {118, 10, 50, 165}); copy("lsave640", {178, 204, 100, 165}, {168, 10, 100, 165});
                    copy("lsave640", {278, 204, 27, 90}, {268, 10, 27, 90}); copy("lsave640", {278, 365, 27, 75}, {268, 100, 27, 75});
                } else {
                    copy("loadsave", {11, 186, 195, 147}, all);
                    sunk(all);
                    shade(bar);
                    copy("loadsave", {206, 186, 21, 72}, {284, 10, 21, 72}); copy("loadsave", {206, 242, 21, 89}, {284, 82, 21, 89});
                }
                GUIFont *font = &*assets->pFontCreate, *little = &*assets->pFontSmallnum;
                for (int i = 0; i < ROWS; i++) {
                    const int slot = list->scrollPosition() + i;
                    const Recti a = saveRow(i);
                    const bool selected = list->hasSelectedSlot() && slot == list->selectedIndex();
                    if (selected) r.box(eight ? Recti(a.x + 4, a.y + 2, a.w - 6, a.h - 3) : Recti(a.x + 1, a.y + 1, a.w - 2, a.h - 3), Color(250, 220, 130, eight ? 84 : 128));
                    if (slot >= int(slots.size())) continue;
                    const std::string name = slots[slot].fileName.empty() ? std::string(localization->str(LSTR_NEW_SAVE)) : slots[slot].header.name;
                    GUIFont *f = fitting(name, a.w - 22, {font, little});
                    if (eight) r.write(f, name, 30, a.y + 3 + 2 * (f == little), selected ? Color(255, 240, 180) : WHITE); else ink(f, name, 22, a.y + 3 + 2 * (f == little));
                }
                for (const Recti &a : {Recti(bar.x - 4, bar.y - 6, bar.w + 10, 30), Recti(bar.x - 4, bar.y + bar.h - 24, bar.w + 10, 30)}) if (pressed(a)) r.box({bar.x + 3, a.y < 80 ? bar.y + 3 : bar.y + bar.h - 19, bar.w - 6, 16}, black(0.35f));
                if (const int more = int(slots.size()) - ROWS; more > 0) { const int at = std::min(list->scrollPosition(), more); if (eight) r.DrawQuad2D(hallImage("bt_slide"), {273, 32 + at * 101 / more}); else r.DrawQuad2D(hallImage("con_x"), {286, 31 + at * 103 / more}); }
                for (int i = 0; i < 2; i++) {
                    const Recti a = saveButton(i);
                    if (eight) painted(a, i ? "bt_cnclu" : saving ? "bt_saveu" : "bt_loadu");
                    else { shade(a); r.DrawQuad2D(hallImage(i ? "x_u" : saving ? "ls_saveu" : "ls_loadu"), Recti(0, 0, 105, 39), a, gray(pressed(a) ? 190 : 255)); }
                }
            });
            return;
        }
        r.onScreen(r._top, true, [&] {
            menu(true);
            const Recti view = eight ? Recti(28, 100, 148, 112) : Recti(22, 110, 148, 114);
            if (eight) {
                shade({84, 8, 232, 77}, 0.5f); copy("lsave640", {144, 10, 362, 120}, {84, 8, 232, 77});
                field({190, 98, 182, 74});
                painted({190, 180, 182, 38}, saving ? "bt_sageu" : "bt_loagu");
            } else {
                logo({32, 8, 336, 88});
                inset({16, 102, 160, 130}, HALL_SECOND); inset({186, 102, 198, 82});
                shade({186, 193, 198, 39}); copy(saving ? "save_up" : "load_up", {0, 0, 217, 43}, {186, 193, 198, 39});
            }
            const bool any = list->hasSelectedSlot() && !list->selectedSlot().fileName.empty();
            framed(any && list->selectedSlot().thumbnail ? thumbnail(list->selectedSlot()) : HallImage(), view);
            if (!any) return;
            const SavegameSlot &slot = list->selectedSlot();
            const CivilTime time = slot.header.playingTime.toCivilTime();
            const std::string lines[] = {pMapTable->pInfos[pMapTable->GetMapInfo(slot.header.locationName)].name, fmt::format("{} {}:{:02} {}", localization->dayName(time.dayOfWeek - 1), time.hourAmPm, time.minute, localization->amPm(time.isPm)), fmt::format("{} {} {}", time.day, localization->monthName(time.month - 1), time.year)};
            for (int i = 0; i < 3; i++) { GUIFont *font = fitting(lines[i], eight ? 162 : 186, {&*assets->pFontArrus, &*assets->pFontCreate, &*assets->pFontSmallnum}); r.write(font, lines[i], eight ? 281 : 285, (eight ? 104 + i * 21 : 109 + i * 24) + 2 * (font != &*assets->pFontArrus), i ? WHITE : HALL_GOLD, 1); }
        });
    }
#ifdef HALL_EIGHT
    static HallImage thumbnail(const SavegameSlot &slot) { return slot.thumbnail.get(); }
#else
    static HallImage thumbnail(const SavegameSlot &slot) { return HallImage(slot.thumbnail.get(), [](GraphicsImage *) {}); }
#endif

    // The panels of the game, in another order.
    void slider(int row, int value) {
        value = std::clamp(value, 0, 9);
        if (eight) {
            static constexpr const char *labels[] = {"bl_sound", "bl_music", "bl_voice"};
            const int y = 10 + row * 55;
            shade({14, y, 192, 52}, 0.5f);
            copy("controlbg", {332, 160 + row * 71, 240, 65}, {14, y, 192, 52});
            copy(labels[row], {3, 1, 221, 26}, {22, y + 6, 177, 21});
            r.picture(hallImage("bt_slide"), Recti(0, 0, 17, 19), {int(33.2f + value * 15.73f), y + 34, 14, 15}, WHITE);
        } else {
            const int y = 8 + row * 46;
            shade({10, y, 215, 42});
            copy("controlbg", {233, 7 + row * 54, 215, 42}, {10, y, 215, 42});
            r.DrawQuad2D(hallImage("con_x"), {32 + value * 17, y + 22});
        }
    }

    void toggle(const Slab &slab) {
        const Recti &a = slab.screen;
        const bool down = pressed(a);
        if (eight) {
            const bool wide = a.w > 100;
            shade(a);
            const Sizei size = hallImage(slab.label)->size();
            copy(slab.label.c_str(), wide ? Recti(4, 2, size.w - 8, size.h - 4) : Recti(0, 0, size.w, size.h), a, gray(down ? 190 : 255));
            r.outline({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, slab.active ? Color(255, 214, 110) : Color(150, 40, 16));
            if (slab.active) r.outline(a, Color(255, 214, 110, 150));
            return;
        }
        if (slab.value > 3) { shade(a); copy("optvid", {12, 270 + (slab.value - 4) * 22, 214, 20}, a); }
        if (down) r.box(a, black(0.25f));
        if (slab.active) { r.outline({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, Color(170, 40, 20)); r.outline(a, Color(170, 40, 20, 120)); }
    }

    void back(const Slab &slab) { // The button that the menus are left with.
        const Recti &a = slab.screen;
        if (eight) return painted(a, "bt_rtrnu");
        shade(a);
        copy("resume1", {0, 0, 214, 40}, a, gray(pressed(a) ? 190 : 255));
    }

    void options() {
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        r.onScreen(r._bottom, true, [&] {
            menu(false);
            const std::vector<Slab> all = CtrRenderer::slabs();
            if (type == hallwindow::KEYS) return keys(all);
            if (type == hallwindow::VIDEO) {
                const int gamma = std::clamp(engine->config->graphics.Gamma.value(), 0, 9);
                GUIFont *font = names();
                const std::string text(localization->str(LSTR_GAMMA_CONTROLS_THE_RELATIVE_BRIGHTNESS));
                if (eight) {
                    shade({39, 10, 242, 74}, 0.5f); copy("optvid", {62, 148, 242, 74}, {39, 10, 242, 74}); copy("bl_brite", {3, 1, 221, 26}, {50, 19, 221, 26});
                    r.DrawQuad2D(hallImage("bt_slide"), {63 + gamma * 59 / 3, 64});
                    inset({43, 90, 234, 52}, HALL_PAPER);
                    flow(font, text, 48, 93, 224, 15, HALL_INK, true, 1000, 1, true);
                } else {
                    shade({52, 10, 216, 41}); copy("optvid", {11, 131, 216, 41}, {52, 10, 216, 41});
                    r.DrawQuad2D(hallImage("con_x"), {74 + gamma * 17, 32});
                    inset({16, 60, 288, 56}, HALL_SECOND);
                    flow(font, text, 25, 65, 270, 16, HALL_INK, true, 1000, 1, true);
                }
            } else {
                const auto &settings = engine->config->settings;
                slider(0, settings.SoundLevel.value()); slider(1, settings.MusicLevel.value()); slider(2, settings.VoiceLevel.value());
                if (eight) { field({214, 10, 92, 26}); r.write(names(), "Turn Rate", 260, 14, Color(240, 160, 40), 1); }
                else {
                    shade({10, 148, 214, 40}); copy("controlbg", {12, 169, 214, 40}, {10, 148, 214, 40});
                    inset({234, 8, 76, 88}, HALL_SECOND); ink(names(), "Turn Rate", 272, 12, HALL_INK, 1);
                }
            }
            for (const Slab &slab : all) {
                const Recti &a = slab.screen;
                if (slab.look == AS_TOGGLE) toggle(slab);
                else if (slab.look == AS_SMALL) small(a, slab.label, slab.active);
                else if (slab.look == AS_RETURN) back(slab);
                else if (slab.look == AS_ARROW && pressed(a)) r.box({a.x + a.w / 2 - 6, a.y + a.h / 2 - 6, 12, 12}, black(0.3f));
                else if (slab.look == AS_SPEED) {
                    const bool down = pressed(a);
                    if (eight) {
                        static constexpr const char *speeds[] = {"bt_16xu", "bt_32xu", "bt_smoou"};
                        const Recti at(a.x, a.y, 88, 18);
                        if (slab.value == 2) copy(speeds[2], {8, 1, 88, 22}, at, gray(down ? 190 : 255));
                        else { copy(speeds[slab.value], {1, 1, 8, 22}, at, gray(down ? 190 : 255)); copy(speeds[slab.value], {4, 2, 50, 20}, {at.x + 22, at.y, 45, 18}, gray(down ? 190 : 255)); }
                        r.outline({at.x - 1, at.y - 1, at.w + 2, at.h + 2}, slab.active ? Color(255, 214, 110) : Color(150, 40, 16));
                    } else {
                        static constexpr const char *speeds[] = {"con_16x", "con_32x", "con_smoo"};
                        const Recti at(238, a.y + 1, 69, 18);
                        shade(at); r.DrawQuad2D(hallImage(speeds[slab.value]), Recti(0, 0, 69, 18), at, gray(down ? 190 : 255));
                        if (slab.active) { r.outline({at.x - 1, at.y - 1, at.w + 2, at.h + 2}, Color(170, 40, 20)); r.outline(at, Color(170, 40, 20, 120)); }
                    }
                }
            }
        });
    }

    void keys(const std::vector<Slab> &all) {
        static constexpr Color BOUND(120, 20, 8);
        const char *name = "optkb";
        const Recti from = eight ? Recti(93, 150, 111, 26) : Recti(12, 131, 103, 21);
        const int b = eight ? 4 : 2;
        CtrTexture *cell = small(name, from, from.size());
        auto draw = [&](const Recti &a) { // Its edge once, and its middle as wide as it has to be.
            if (!cell) return;
            const int xs[] = {0, b, a.w - b, a.w}, ys[] = {0, b, a.h - b, a.h}, us[] = {0, b, from.w - b, from.w}, vs[] = {0, b, from.h - b, from.h};
            for (int k = 0; k < 3; k++) for (int i = 0; i < 3; i++) part(cell, {us[i], vs[k], i == 1 ? std::min(us[2] - b, xs[2] - b) : b, vs[k + 1] - vs[k]}, {a.x + xs[i], a.y + ys[k], xs[i + 1] - xs[i], ys[k + 1] - ys[k]});
        };
        for (const Slab &slab : all) {
            const Recti &a = slab.screen;
            if (slab.look == AS_KEY) {
                const InputAction action = static_cast<InputAction>(slab.value + (KeyboardPageNum == 1 ? 0 : 14));
                draw({a.x - 78, a.y, 78, 23}); draw(a);
                const std::string what = GetDisplayName(action);
                ink(fitting(what, 72, {names(), &*assets->pFontSmallnum}), what, a.x - 73, a.y + 4);
                if (pressed(a)) r.box(a, black(0.25f));
                ink(fitting(slab.label, 60, {&*assets->pFontCreate, names(), &*assets->pFontSmallnum}), slab.label, a.x + a.w / 2, a.y + 4, BOUND, 1);
                if (currently_selected_action_for_binding == action || key_map_conflicted.contains(action)) for (int e = 0; e < 2; e++) r.outline({a.x + e, a.y + e, a.w - 2 * e, a.h - 2 * e}, GameMenuUI_GetKeyBindingColor(action));
            } else if (slab.look == AS_SMALL && !eight && slab.value) {
                static constexpr const char *pictures[] = {"optkb_1", "optkb_2", "optkb_d"};
                const Recti at(a.x, 182, 100, 18);
                shade(at); r.DrawQuad2D(hallImage(pictures[slab.value - 1]), Recti(3, 0, 100, 18), at, gray(pressed(a) ? 190 : 255));
                if (slab.active) { r.outline({at.x - 1, at.y - 1, at.w + 2, at.h + 2}, Color(170, 40, 20)); r.outline(at, Color(170, 40, 20, 120)); }
            } else if (slab.look == AS_SMALL) small(a, slab.label, slab.active);
            else if (slab.look == AS_RETURN) back(slab);
        }
    }

    void guide() { // Below its text.
        ground(false);
        static constexpr const char *what[ctrGuide::OPTIONS] = {"Gyro sensor", "Gyro speed", "Reverse left and right", "Reverse up and down", "FPS display"};
        if (ctrGuide::page() == ctrGuide::PAGES) {
            inset({16, 8, 288, 176});
            for (int i = 0; i < ctrGuide::OPTIONS; i++) {
                const Recti a = ctrGuide::optionButton(i);
                r.write(&*assets->pFontCreate, what[i], 26, a.y + 6, i == ctrGuide::row ? HALL_GOLD : WHITE);
                plate(a, ctrGuide::optionValue(i), i == ctrGuide::row);
                if (i < ctrGuide::OPTIONS - 1) line(24, a.y + 30, 272);
            }
            plate(ctrGuide::BACK, "< Back to the guide");
            leave(ctrGuide::optionsExit());
            return;
        }
        for (int i = 0; i < ctrGuide::CHAPTERS; i++) plate(ctrGuide::chapterButton(i), guideChapters[i].name, i == ctrGuide::page() - 1);
        plate(ctrGuide::SETTINGS, "Options >");
        plate(ctrGuide::PREVIOUS, "Previous"); plate(ctrGuide::NEXT, "Next");
        leave(ctrGuide::EXIT);
    }

    void prepare() { // One thing more on every picture, so that no page has to be waited for later.
        static constexpr HallStuff all[] = {HALL_PIECES, HALL_LEATHER, HALL_SECOND, HALL_PAPER, HALL_GROUND, HALL_MENU};
        static size_t next = 0;
        if (next < std::size(all)) { if (all[next] != HALL_MENU || eight) made(all[next]); next++; }
        else if (next == std::size(all)) { board(); next++; }
    }

    void loading(std::string_view tip) {
        prepare();
        ground(false, true);
        if (eight) logo({10, 14, 300, 80}); else logo({16, 14, 288, 76});
        popup({16, 106, 288, 118});
        const int count = 1 + std::ranges::count(tip, '\n');
        GUIFont *font = &*assets->pFontArrus;
        for (size_t from = 0; from < tip.size(); from = std::min(tip.find('\n', from), tip.size() - 1) + 1) font = fitting(tip.substr(from, tip.find('\n', from) - from), 262, {font, &*assets->pFontCreate});
        for (int y = 165 - count * 12; !tip.empty(); y += 24) {
            const size_t end = tip.find('\n');
            r.write(font, tip.substr(0, end), 160, y, WHITE, 1);
            tip = end == tip.npos ? std::string_view() : tip.substr(end + 1);
        }
    }

    void credits() { // Below them.
        r.onScreen(r._bottom, true, [&] {
            menu(false);
            if (eight) { shade({44, 40, 232, 77}, 0.5f); copy("lsave640", {144, 10, 362, 120}, {44, 40, 232, 77}); } else logo({16, 40, 288, 75});
            slabs();
        });
    }

    // ---------------------------------------- Creating a party ----------------------------------------

    static const char *classIcon(Class type) {
        static constexpr const char *icons[] = {"ic_knight", "ic_thief", "ic_monk", "ic_palad", "ic_arch", "ic_ranger", "ic_cler", "ic_druid", "ic_sorc"};
        return icons[std::clamp(int(std::to_underlying(type)) / 4, 0, 8)];
    }
    void emblem(Class type, int cx, int cy, int w, int h) {
        HallImage icon = hallImage(classIcon(type));
        const float scale = std::min({1.0f, float(w) / icon->width(), float(h) / icon->height()});
        const Recti at(cx - int(icon->width() * scale) / 2, cy - int(icon->height() * scale) / 2, icon->width() * scale, icon->height() * scale);
        r.picture(icon, Recti({}, icon->size()), {at.x + 1, at.y + 2, at.w, at.h}, black(0.4f)); r.picture(icon, Recti({}, icon->size()), at, WHITE);
    }

    void newFace(const Character &c, const Recti &a) { // In the frame that the game has there.
#ifdef HALL_EIGHT
        if (eight) { HallImage image = hallImage(fmt::format("pc{:02}-01", c.uCurrentFace + 1)); if (CtrTexture *t = r.textureOf(image)) oval(t, {0, 0, 59, 79}, a); return; }
#endif
        extern std::array<HallImage, 22> ui_partycreation_portraits;
        CtrTexture *frame = r.textureOf(&*hallImage("makeme.pcx"));
        if (frame) oval(frame, {14, 30, 67, 87}, a);
        const HallImage &image = ui_partycreation_portraits[c.uCurrentFace];
        const float sx = a.w / 67.0f, sy = a.h / 87.0f;
        if (image) r.picture(image, Recti({}, image->size()), {int(std::lround(a.x + 3 * sx)), int(std::lround(a.y + 5 * sy)), int(std::lround(image->width() * sx)), int(std::lround(image->height() * sy))}, WHITE);
    }

    static std::vector<PartyButton> partyChoices() {
        std::vector<PartyButton> all;
        const bool eight = isMm8();
        const int who = partyMember(), y0 = eight ? 36 : 40;
        Character &c = pParty->pCharacters[who];
        if (!eight) for (int i = 0; i < 4; i++) all.push_back({PARTY_WHO, i, {8 + i * 77, 6, 73, 26}, pParty->pCharacters[i].name, i == who});
        if (partyPage == 0) {
            all.push_back({PARTY_FACE, -1, {11, y0 + 30, 22, 30}, "<", false}); all.push_back({PARTY_FACE, 1, {103, y0 + 30, 22, 30}, ">", false});
            all.push_back({PARTY_NAME, 0, {14, y0 + 107, 52, 22}, "Name", false}); all.push_back({PARTY_VOICE, 1, {70, y0 + 107, 52, 22}, "Voice", false});
            for (int i = 0; i < 7; i++) {
                const int y = y0 + 2 + i * 224 / 10;
                all.push_back({PARTY_ATTRIBUTE, i, {138, y - 1, 119, 23}, "", partyAttribute() == i});
                all.push_back({PARTY_LESS, i, {260, y, 23, 21}, "-", false}); all.push_back({PARTY_MORE, i, {286, y, 23, 21}, "+", false});
            }
#ifdef HALL_EIGHT
        } else if (eight) {
            const std::vector<Skill> skills = mm8PickableSkills(c);
            const int rows = std::max<int>(3, (skills.size() + 2) / 3), step = std::min(36, 112 / rows);
            for (int i = 0; i < int(skills.size()); i++) all.push_back({PARTY_SKILL, i, {8 + i % 3 * 103, 92 + i / 3 * step, 98, step - std::min(6, step / 6)}, characterSkillName(c, skills[i]), bool(c.pActiveSkills[skills[i]])});
#endif
        } else {
            for (int i = 0; i < int(std::size(partyClasses)); i++) all.push_back({PARTY_CLASS, i, {8 + i % 5 * 62, 38 + i / 5 * 41, 58, 37}, localization->className(partyClasses[i]), c.classType == partyClasses[i]});
            for (int i = 0; i < 9; i++) if (const Skill skill = c.GetSkillIdxByOrder(i + 4); skill != SKILL_INVALID) all.push_back({PARTY_SKILL, i, {8 + i / 3 * 103, 138 + i % 3 * 22, 98, 19}, partySkillName(skill), bool(c.pActiveSkills[skill])});
        }
        all.push_back({PARTY_PAGE, 0, eight ? Recti(8, 206, 84, 28) : Recti(8, 206, 80, 28), eight ? "Character" : "Attributes", partyPage == 0});
        all.push_back({PARTY_PAGE, 1, eight ? Recti(96, 206, 74, 28) : Recti(92, 206, 98, 28), eight ? "Skills" : "Class & Skills", partyPage == 1});
        all.push_back({PARTY_CLEAR, 0, eight ? Recti(174, 206, 62, 28) : Recti(194, 206, 52, 28), "Clear", false});
        all.push_back({PARTY_OK, 0, eight ? Recti(240, 206, 72, 28) : Recti(250, 206, 62, 28), "OK", false});
        return all;
    }

    void party(bool top) {
        GUIFont *font = &*assets->pFontCreate, *small = &*assets->pFontSmallnum;
        const int who = partyMember();
        Character &c = pParty->pCharacters[who];
        ground(top, true);
        if (!top) {
            const int y0 = eight ? 36 : 40;
            if (eight) {
                static CtrTexture *title = nullptr;
                if (!title) title = r.kept("saal-titel", [&]() -> CtrTexture * { try { return CtrTexture::create(ctrHallTitle()); } catch (const std::bad_alloc &) { return nullptr; } });
                if (title) { title->lastUse = r._frame; r.drawTexture(title, {63, 4, 196, 28}, Color(0, 0, 0)); r.drawTexture(title, {62, 3, 196, 28}); }
            }
            if (partyPage == 0) {
                inset({8, y0, 120, 160}, eight ? HALL_LEATHER : HALL_SECOND); inset({138, y0, 174, 160});
                newFace(c, eight ? Recti(37, 40, 62, 83) : Recti(36, 44, 64, 83));
                const std::string kind = eight ? std::string(localization->className(c.classType)) : fmt::format("{} {}", c.GetRaceName(), localization->className(c.classType)), bonus = fmt::format("{}: {}", "Bonus", CharacterCreation_GetUnspentAttributePointCount());
                GUIFont *f = fitting(kind, 112, {font, names(), small});
                if (eight) { r.write(f, kind, 68, y0 + 90, HALL_GOLD, 1); r.write(font, bonus, 68, y0 + 137, WHITE, 1); } else { ink(f, kind, 68, y0 + 90, HALL_INK, 1); ink(font, bonus, 68, y0 + 137, HALL_INK, 1); }
                for (int i = 0; i < 7; i++) {
                    const Attribute attribute = static_cast<Attribute>(i);
                    int value = 0;
#ifdef HALL_EIGHT
                    if (eight) value = c._stats[attribute]; else
#endif
                    { const int values[] = {c.GetActualMight(), c.GetActualIntelligence(), c.GetActualPersonality(), c.GetActualEndurance(), c.GetActualAccuracy(), c.GetActualSpeed(), c.GetActualLuck()}; value = values[i]; }
                    const int y = y0 + 2 + i * 224 / 10;
                    if (partyAttribute() == i) r.box({139, y + 1, 116, 20}, Color(250, 214, 110, 90));
                    const Color color = c.GetStatColor(attribute);
                    r.write(fitting(localization->attributeName(attribute), 78, {font, names()}), localization->attributeName(attribute), 144, y + 3, color); r.write(font, fmt::format("{}", value), 250, y + 3, color, 2);
                }
#ifdef HALL_EIGHT
            } else if (eight) {
                inset({8, 38, 304, 44});
                std::string line;
                for (Skill skill : mm8StartingSkills(c)) line += (line.empty() ? "" : ", ") + characterSkillName(c, skill);
                r.write(fitting(line, 292, {&*assets->pFontArrus, font, small}), line, 160, 41, HALL_GOLD, 1); r.write(font, "Choose two more", 160, 62, WHITE, 1);
#endif
            } else {
                inset({256, 79, 56, 37});
                r.write(names(), "Bonus", 284, 82, WHITE, 1); r.write(names(), fmt::format("{}", CharacterCreation_GetUnspentAttributePointCount()), 284, 98, HALL_GOLD, 1);
                r.write(font, fmt::format("{}: {}, {} + 2", localization->str(LSTR_SKILLS), partySkillName(c.GetSkillIdxByOrder(0)), partySkillName(c.GetSkillIdxByOrder(1))), 160, 119, WHITE, 1);
            }
            for (const PartyButton &button : partyButtons()) {
                if (button.action == PARTY_ATTRIBUTE) continue;
                if (button.action != PARTY_CLASS) { plate(button.screen, button.label, button.active); continue; }
                const Recti &a = button.screen;
                stone(a, button.active, pressed(a));
                emblem(partyClasses[button.value], a.x + a.w / 2, a.y + 12, 30, 19);
                GUIFont *f = fitting(button.label, a.w - 4, {names(), small});
                if (button.active) r.write(f, button.label, a.x + a.w / 2, a.y + 20, HALL_GOLD, 1); else ink(f, button.label, a.x + a.w / 2, a.y + 20, HALL_INK, 1);
            }
            return;
        }
        std::string title, text;
        if (!partyError.empty()) text = partyError;
        else if (partyPage == 1 && partyHintOf == PARTY_SKILL) {
            Skill skill = SKILL_INVALID;
#ifdef HALL_EIGHT
            if (eight) { const std::vector<Skill> all = mm8PickableSkills(c); if (partyHintValue < int(all.size())) skill = all[partyHintValue]; } else
#endif
            skill = c.GetSkillIdxByOrder(partyHintValue + 4);
            if (skill != SKILL_INVALID) { title = localization->skillName(skill); text = localization->skillDescription(skill); }
        } else if (partyHintOf == PARTY_CLASS || eight && partyHintOf != PARTY_ATTRIBUTE && partyHintOf != PARTY_LESS && partyHintOf != PARTY_MORE) { title = localization->className(c.classType); text = localization->classDescription(c.classType); }
        else { const Attribute attribute = static_cast<Attribute>(partyAttribute()); title = localization->attributeName(attribute); text = localization->attributeDescription(attribute); }
        const Color color = partyError.empty() ? WHITE : Color(255, 150, 130);
        auto explain = [&](const Recti &a) { // As large as there's room for it.
            popup(a);
            if (!title.empty()) r.write(font, title, a.x + a.w / 2, a.y + 8, HALL_GOLD, 1);
            const int x = a.x + 20, w = a.w - 38, y = a.y + (title.empty() ? 16 : 26), low = a.y + a.h - 10;
            int step = 14;
            while (step > 10 && flow(small, text, x, y, w, step, color, false) > low) step--;
            flow(small, text, x, y, w, step, color);
        };
#ifdef HALL_EIGHT
        if (eight) {
            const Recti doll(290, 8, 102, 224);
            r.box(doll, Color(0, 0, 0));
            for (const Mm8DollPiece &one : mm8PaperdollPieces(c, {0, 0})) { // In the game it's 174 x 378.
                const Sizei size = one.image->size();
                r.picture(one.image, Recti({}, size), {doll.x + one.position.x * 102 / 173, doll.y + one.position.y * 224 / 378, int(size.w) * 102 / 173, int(size.h) * 224 / 378}, WHITE);
            }
            part(made(HALL_SECOND), {392, 0, 8, 240}, {392, 0, 8, 240}); // Some of it is larger.
            sunk(doll);
            inset({8, 8, 272, 24}); inset({8, 40, 272, 40});
            r.write(&*assets->pFontArrus, c.name, 16, 10, HALL_GOLD); r.write(&*assets->pFontArrus, localization->className(c.classType), 272, 10, WHITE, 2);
            const std::vector<Skill> start = mm8StartingSkills(c), chosen = mm8ChosenSkills(c);
            for (int i = 0; i < 2; i++) {
                if (i < int(start.size())) r.write(font, characterSkillName(c, start[i]), 76 + i * 136, 42, Color(255, 240, 60), 1);
                r.write(font, i < int(chosen.size()) ? characterSkillName(c, chosen[i]) : std::string(localization->str(LSTR_NONE)), 76 + i * 136, 60, HALL_BLUE, 1);
            }
            return explain({8, 87, 272, 147});
        }
#endif
        if (flow(small, text, 26, 0, 350, 12, color, false) > 56) { // Too much for the space below the others.
            inset({16, 8, 368, 24});
            r.write(&*assets->pFontArrus, title, 200, 10, HALL_GOLD, 1);
            title.clear();
            return explain(WINDOW);
        }
        for (int i = 0; i < 4; i++) {
            Character &one = pParty->pCharacters[i];
            const int x = 6 + i * 98;
            inset({x, 6, 94, 86}, HALL_SECOND); inset({x, 98, 94, 40});
            newFace(one, {x + 4, 9, 62, 80});
            emblem(one.classType, x + 80, 50, 24, 40);
            r.write(fitting(one.name, 88, {font, small}), one.name, x + 47, 99, i == who ? HALL_GOLD : WHITE, 1);
            const std::string kind = fmt::format("{} {}", one.GetRaceName(), localization->className(one.classType));
            r.write(fitting(kind, 90, {font, names(), small}), kind, x + 47, 118, HALL_GOLD, 1);
            if (i == who) for (int k = 0; k < 2; k++) r.outline({x - 3 + k, 3 + k, 100 - 2 * k, 138 - 2 * k}, HALL_LIT);
        }
        explain({6, 146, 388, 88});
    }

    // ---------------------------------------- Talking ----------------------------------------

    /** All that there is on the page while somebody talks, taken from the game's own window. */
    struct Talk {
        struct Choice { Recti canvas, screen; std::string label; bool active = false; };
        std::string place, who, text;
        std::vector<Choice> choices, people;
        std::vector<CtrPanelButton> buttons;
        bool listening = false; // To somebody outdoors.
        bool typing = false;
        Recti left, words;
    };

    static const Talk &talk() {
        static Talk t;
        static int of = -1;
        if (of == CtrPanel::frame) return t;
        static std::vector<CtrSideText> texts;
        if (CtrPanel::frame - of > 3) texts.clear(); // Those were from somebody else.
        of = CtrPanel::frame;
        t = Talk();
        static int empty = 0;
        if (!ctrSideTexts.empty()) { texts = std::move(ctrSideTexts); ctrSideTexts.clear(); empty = 0; } else if (++empty > 2) texts.clear();
        t.typing = std::exchange(ctrSideInput, false);
        const bool asking = current_screen_type == SCREEN_CHANGE_LOCATION || current_screen_type == SCREEN_INPUT_BLV;
#ifdef HALL_EIGHT
        t.listening = current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG;
#else
        t.listening = CtrPanel::hears();
#endif
        if (t.listening) { const Recti a = listenPlace(); t.buttons.push_back({PANEL_BACK, "Continue", "", "", {a.x, 68, a.w, 40}}); return t; }
        const bool door = current_screen_type == SCREEN_HOUSE && currentHouseNpc >= 0 && currentHouseNpc < int(houseNpcs.size()) && houseNpcs[currentHouseNpc].type == HOUSE_TRANSITION;
        if (current_screen_type == SCREEN_HOUSE && currentHouseNpc == -1) for (const HouseNpcDesc &one : houseNpcs) if (one.button) {
            std::string name = one.type == HOUSE_TRANSITION ? pMapTable->pInfos[one.targetMapID].name : one.type == HOUSE_PROPRIETOR ? std::string(houseTable[window_SpeakInHouse->houseId()].pProprieterTitle) : one.npc ? one.npc->name : std::string();
            t.people.push_back({one.button->rect, {}, std::move(name)});
        }
        if (pDialogueWindow && t.people.empty() && !asking && !door) for (int i = 0; i < pDialogueWindow->pNumPresenceButton; i++) {
            const int at = i + pDialogueWindow->pStartingPosActiveItem;
            const GUIButton *button = pDialogueWindow->GetControl(at);
            if (button && !button->label.empty() && button->rect.h > 0) t.choices.push_back({button->rect, {}, button->label, pDialogueWindow->pCurrentPosActiveItem == at});
        }
        for (const CtrSideText &one : texts) {
            if (std::ranges::any_of(t.choices, [&](const Talk::Choice &choice) { return choice.label == one.text; })) continue;
            if (one.color.b > 150 && one.color.r < 130) { if (t.who.empty()) t.who = one.text; continue; }
            if (one.y < pNPCPortraits_y[0][0] && t.place.empty()) { t.place = one.text; continue; }
            if (t.people.empty()) t.text += (t.text.empty() ? "" : "\n") + one.text;
        }
        if (!t.people.empty()) t.who.clear();
        const Recti low(134, 118, 178, 26);
        if (asking || door) {
            t.left = {8, 8, 116, 136};
            t.buttons = {{PANEL_YES, "OK", "", "", {146, 30, 154, 40}}, {PANEL_BACK, "Cancel", "", "", {146, 84, 154, 40}}};
            if (!t.text.empty()) { t.words = {134, 8, 178, 66}; t.buttons[0].screen = {134, 82, 178, 28}; t.buttons[1].screen = {134, 116, 178, 28}; }
            return t;
        }
        if (!t.people.empty()) {
            t.left = {8, 8, 304, 104};
            const int n = t.people.size(), step = 304 / n;
            for (int i = 0; i < n; i++) t.people[i].screen = {8 + i * step, 8, step, 104};
            t.buttons = {{PANEL_BACK, "Back", "", "", {76, 118, 168, 26}}};
            return t;
        }
        const int n = t.choices.size();
        if (!n && t.text.empty()) { t.left = {102, 8, 116, 106}; t.buttons = {{PANEL_BACK, "Back", "", "", {102, 120, 116, 26}}}; return t; }
        const bool full = n > 4 || !t.text.empty() && n; // Then the button to leave goes below the picture.
        t.left = {8, 8, 116, full ? 104 : 136};
        t.buttons = {{PANEL_BACK, "Back", "", "", full ? Recti(8, 118, 116, 26) : low}};
        int y = 8;
        const int bottom = full ? 144 : 112;
        GUIFont *small = &*assets->pFontSmallnum;
        if (!t.text.empty()) {
            const int need = std::ranges::count(small->WrapText(t.text, 162, 0), '\n') * 13 + 13 + 10;
            t.words = {134, 8, 178, n ? std::clamp(need, 24, std::max(24, bottom - 8 - n * 20)) : bottom - 8};
            y = t.words.y + t.words.h + 6;
        }
        if (!n) return t;
        std::vector<int> rows;
        int all = 0;
        for (const Talk::Choice &choice : t.choices) { rows.push_back(width(names(), choice.label) > 166 && width(small, choice.label) > 166 ? 3 : 2); all += rows.back(); } // In halves of a line.
        const float unit = std::min(18.0f, (bottom + 6 - y) / float(all));
        float at = y;
        for (int i = 0; i < n; i++) { const int y0 = std::lround(at), y1 = std::lround(at + rows[i] * unit); t.choices[i].screen = {134, y0, 178, y1 - y0 - (unit > 11 ? 6 : 3)}; at += rows[i] * unit; }
        return t;
    }

    static Recti listenPlace() { return isMm8() ? Recti(162, 10, 150, 48) : Recti(183, 10, 130, 48); }

    void wrapped(const std::string &text, const Recti &a, Color color, bool plain) { // In one or two lines, in the middle.
        GUIFont *one = fitting(text, a.w, {&*assets->pFontCreate, names(), &*assets->pFontSmallnum});
        if (width(one, text) <= a.w) return middle(one, text, a, color, plain);
        GUIFont *font = a.h >= 27 ? names() : &*assets->pFontSmallnum;
        const int step = a.h >= 27 ? 13 : 10;
        const std::string lines = font->WrapText(text, a.w, 0);
        const int count = std::min<int>(1 + std::ranges::count(lines, '\n'), std::max(1, a.h / step));
        int y = a.y + (a.h - count * step) / 2 - 1;
        for (size_t from = 0, k = 0; from <= lines.size() && int(k) < count; k++) {
            const size_t to = std::min(lines.find('\n', from), lines.size());
            if (plain) ink(font, lines.substr(from, to - from), a.x + a.w / 2, y, color, 1); else r.write(font, lines.substr(from, to - from), a.x + a.w / 2, y, color, 1);
            y += step; from = to + 1;
        }
    }

    void portraitFrame(int x, int y) { shade({x, y, 71, 81}); part(made(HALL_PIECES), hallpiece::frame, {x, y, 71, 81}); }

    void talkPage() {
        const Talk &t = talk();
        std::vector<CtrPanelPart> pictures;
        r.onScreen(r._bottom, true, [&] {
            ground(false, true);
            inset(t.left);
            GUIFont *font = &*assets->pFontCreate, *small = &*assets->pFontSmallnum;
            if (!t.people.empty()) {
                const int n = t.people.size();
                const std::string title = t.place;
                r.write(fitting(title, 290, {font, small}), title, 160, 11, HALL_GOLD, 1);
                const float scale = n > 4 ? 0.62f : n > 3 ? 0.8f : 0.88f;
                for (const auto &one : t.people) {
                    const int w = 63 * scale, h = 73 * scale, x = one.screen.x + (one.screen.w - w) / 2, y = 30;
                    sunk({x, y, w, h});
                    r.outline({x - 3, y - 3, w + 6, h + 6}, pressed(one.screen) ? HALL_LIT : Color(130, 104, 62));
                    pictures.push_back({{one.canvas.x, one.canvas.y, 63, 73}, {x, y, w, h}});
                    std::string name = one.label;
                    GUIFont *f = fitting(name, one.screen.w - 4, {font, names(), small});
                    while (name.size() > 1 && width(f, name) > one.screen.w - 4) name.pop_back();
                    r.write(f, name, one.screen.x + one.screen.w / 2, 97, HALL_BLUE, 1);
                }
            } else {
                // Its name, the picture, and who it is. As large as there's room.
                const Recti &a = t.left;
                auto lines = [&](const std::string &text) { std::vector<std::string> result; if (text.empty()) return result; const std::string all = names()->WrapText(text, 108, 0); for (size_t from = 0; from <= all.size();) { const size_t to = std::min(all.find('\n', from), all.size()); result.push_back(all.substr(from, to - from)); from = to + 1; } if (result.size() > 2) result.resize(2); return result; };
                const std::vector<std::string> place = lines(t.place), who = lines(t.who);
                const int count = place.size() + who.size(), h = std::min(81, a.h - 6 - count * 14), w = 71 * h / 81;
                int y = a.y + (a.h - h - count * 14) / 2 - 1;
                auto put = [&](const std::vector<std::string> &all, Color color) { for (const std::string &line : all) { r.write(width(font, line) <= 110 ? font : names(), line, a.x + a.w / 2, y, color, 1); y += 14; } };
                put(place, HALL_GOLD);
                y += 1;
                const Recti frame(a.x + (a.w - w) / 2, y, w, h);
                shade(frame); part(made(HALL_PIECES), hallpiece::frame, frame);
                pictures.push_back({{pNPCPortraits_x[0][0], pNPCPortraits_y[0][0], 63, 73}, {frame.x + 4 * w / 71, frame.y + 4 * h / 81, 63 * w / 71 + 1, 73 * h / 81 + 1}});
                y += h;
                put(who, HALL_BLUE);
            }
            if (!t.words.isEmpty()) {
                inset(t.words);
                std::string text = t.text;
                if (t.typing && svcGetSystemTick() / (SYSCLOCK_ARM11 / 2) % 2) text += "_";
                const Recti &a = t.words;
                const int count = 1 + std::ranges::count(small->WrapText(text, 162, 0), '\n'), step = count * 13 + 6 <= a.h ? 13 : 11;
                flow(small, text, a.x + 8, a.y + std::max(1, (a.h - count * step) / 2 - 1), 162, step, WHITE, true, a.y + a.h, 1);
            }
            static bool keys = false; // Whether one is chosen only matters without the stylus.
            if (hidKeysHeld() & (KEY_DUP | KEY_DDOWN)) keys = true; else if (CtrPanel::touched) keys = false;
            for (const auto &one : t.choices) {
                const Recti &a = one.screen;
                const bool active = keys && one.active, down = pressed(a);
                stone(a, active, down);
                wrapped(one.label, {a.x + 6, a.y + down, a.w - 12, a.h}, active ? HALL_GOLD : eight ? WHITE : HALL_INK, !eight && !active);
            }
            for (const CtrPanelButton &button : t.buttons) plate(button.screen, button.label);
        });
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.fromCanvas(pictures, WHITE);
        strip(eight ? 149 : 153);
    }

    static std::vector<CtrPanelPart> talkParts() {
        std::vector<CtrPanelPart> result;
        const Talk &t = talk();
        auto inner = [](const Recti &c) { return Recti(c.x + c.w / 4, c.y + c.h / 4, std::max(1, c.w / 2), std::max(1, c.h / 2)); };
        for (const auto *all : {&t.choices, &t.people}) for (const auto &one : *all) result.push_back({inner(one.canvas), one.screen});
        for (int i = 0; i < heroes(); i++) result.push_back({ctrPortrait(i), stripPlace(i, isMm8() ? 149 : 153)});
        return result;
    }

    // ---------------------------------------- While playing ----------------------------------------

    CtrTexture *board() {
        static CtrTexture *all = nullptr;
        static HallStyle of = HALL_NEUTRAL;
        static int failed = -1000;
        if (of != style && all) { r.discard(all); all = nullptr; }
        of = style;
        if (!all && r._frame - failed > 60) {
            static constexpr const char *names[] = {"", "-gut", "-boese", ""};
            all = r.kept(fmt::format("saal-spiel{}", names[style]), [&]() -> CtrTexture * { try { return CtrTexture::create(ctrHallPlay(style)); } catch (const std::bad_alloc &) { return nullptr; } });
            if (!all) failed = r._frame;
        }
        if (all) all->lastUse = r._frame;
        return all;
    }

#ifdef HALL_EIGHT
    static constexpr int FACES_Y = 154;
    static Recti symbol(int i) { return {160 + i % 3 * 53, i / 3 * 58, 53, i / 3 ? 58 : 57}; } // The six buttons.
    void play8(bool listening) {
        extern GraphicsImage *game_ui_minimap_compass;
        CtrPanelPart map = {{ctrPanelMap.x, ctrPanelMap.y, hallplay::map8.w, hallplay::map8.h}, hallplay::map8};
        r.onScreen(r._bottom, true, [&] {});
        r.fromCanvas({&map, 1}, WHITE);
        r.onScreen(r._bottom, false, [&] {
            r.drawTexture(board(), BOTTOM);
            for (int i = heroes(); i < 5; i++) r.DrawQuad2D(hallImage(fmt::format("ibshield{:02}", i)), Recti(0, 0, 67, 92), Recti(64 * i + 5, FACES_Y - 1, 55, 75), WHITE); // Its shields for the free places.
            const Recti &slot = hallplay::compass8;
            r.picture(game_ui_minimap_compass, {250 - int(std::floor(pParty->_viewYaw * 0.1171875f + 0.5f)), 0, slot.w, 9}, slot, WHITE);
            r.DrawQuad2D(hallImage("compcovr"), {53, 92});
            GUIFont *font = &*assets->pFontSmallnum;
            const Recti *fields = hallplay::fields8;
            r.drawThing(r.thing("scorebg", {0, 0, 46, 23}), 25, 128); r.drawThing(r.thing("scorebg", {94, 0, 48, 23}), 109, 128);
            r.write(font, fmt::format("{}", pParty->GetFood()), 59, 121, WHITE, 1); r.write(font, fmt::format("{}", pParty->GetGold()), 163, 121, WHITE, 1);
            r.write(font, clock(), fields[2].x + fields[2].w / 2, 121, WHITE, 1);
            if (!listening) {
                // The skull is at the top screen, with the spells that it shows, see `ctrDrawBuffFigures`. A spell book of the game is here instead.
                static constexpr struct { const char *picture, *label; float scale; } what[] = {{"item209", "Spells", 0.56f}, {"butn1u", "Quests", 1.25f}, {"", "Map", 1}, {"butn2u", "Rest", 1.25f}, {"butn3u", "Party", 1}, {"butn4u", "Menu", 1}};
                for (int i = 0; i < 6; i++) {
                    const bool down = CtrPanel::pressed == i;
                    const int x = 187 + i % 3 * 53, y = (i / 3 ? 82 : 23) + down;
                    if (i == 2) { if (CtrTexture *t = r.oval("ira-1_01", Rectf(16.5f, 17.5f, 46, 46))) { r.use({r._white}); r.ellipse(Rectf(x - 16, y - 14, 34, 34), 0.5f, 0.5f, 0.5f, 0.5f, black(0.45f)); C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR); r.drawTexture(t, {x - 18, y - 18, 36, 36}, gray(down ? 200 : 255)); } }
                    else r.drawThing(r.thing(what[i].picture, {}, i != 5, what[i].scale), x, y, std::max(1.0f, what[i].scale), gray(down ? 200 : 255));
                    r.write(font, what[i].label, x, (i / 3 ? 100 : 41) + down, WHITE, 1);
                }
            } else beside();
            hand();
            for (int i = 0; i < heroes(); i++) bars(i, 64 * i + 3, 230);
        });
        std::vector<CtrPanelPart> parts;
        for (int i = 0; i < heroes(); i++) parts.push_back(face(i, 64 * i + 6, FACES_Y, 53)); // Their lights and frames end above the bars.
        r.fromCanvas(parts, WHITE);
    }
#else
    void play7(bool listening) {
        const CtrPanelPart map = {ctrPanelMap, ctrPad};
        r.onScreen(r._bottom, true, [&] {});
        r.fromCanvas({&map, 1}, WHITE);
        r.onScreen(r._bottom, false, [&] {
            r.drawTexture(board(), BOTTOM);
            GUIFont *font = &*assets->pFontSmallnum;
            const int y = style == HALL_GOOD ? 122 : style == HALL_EVIL ? 124 : 123;
            const std::string amounts[] = {fmt::format("{}", pParty->GetFood()), fmt::format("{}", pParty->GetGold())};
            for (int i = 0; i < 2; i++) { // In the middle of what there is to see of their fields.
                const int x = i ? 113 : 57;
                if (style == HALL_EVIL) r.write(font, amounts[i], x, y, Color(255, 220, 150), 1); else ink(font, amounts[i], x, y, style == HALL_GOOD ? Color(10, 20, 90) : Color(28, 16, 8), 1);
            }
            if (listening) {
                if (CtrTexture *t = board()) { // The books are gone, there's only stone.
                    CtrTexture *plain = made(HALL_GROUND);
                    if (style == HALL_NEUTRAL) plain = made(HALL_SECOND);
                    part(plain, {40, 40, 146, 139}, {174, 0, 146, 139}); (void)t;
                    r.box({174, 0, 1, 139}, black(0.5f)); r.box({175, 0, 1, 139}, black(0.25f));
                }
                beside();
            } else for (int i = 0; i < 4; i++) if (const Recti a(177 + i * 36, 110, 35, 28); pressed(a)) r.box(a, black(0.3f));
            hand();
        });
        // What the game has in its windows, and the characters.
        static constexpr int xs[] = {20, 135, 250, 365};
        std::vector<CtrPanelPart> parts = {{{541, 135, 26, 11}, {54, 104, 20, 9}}};
        FlatHirelings hirelings;
        hirelings.Prepare();
        for (int i = 0; i < std::min<int>(2, hirelings.Size()); i++) parts.push_back({{493 + i * 70, 152, 55, 73}, {132, 6 + i * 56, 36, 48}});
        if (hirelings.Size() > 2) for (const CtrPanelPart &arrow : ctrMoreHirelings) parts.push_back(arrow);
        for (int i = 0; i < 4; i++) parts.push_back({{xs[i], 379, 88, 98}, {i * 80, 151, 80, 89}});
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.fromCanvas(parts, WHITE);
        r.onScreen(r._bottom, false, [&] { for (int k = 0; k < 2; k++) r.box({0, 151 + k, 320, 1}, black(0.25f - k * 0.12f)); });
    }
#endif

    void hand() { // What's in it is shown instead of the map.
        const Item &item = pParty->pPickedItem;
        if (item.itemId == ITEM_NULL || !CtrPanel::holding()) return;
        const Recti a(ctrPad.x, ctrPad.y, ctrPad.w, std::min(ctrPad.h, ctrDrop.y + ctrDrop.h + 3 - ctrPad.y));
        inset(a);
        std::string name = item.GetDisplayName();
        GUIFont *font = fitting(name, a.w - 8, {&*assets->pFontSmallnum, names()});
        while (name.size() > 1 && width(font, name) > a.w - 8) name.pop_back();
        r.write(font, name, a.x + a.w / 2, a.y + 3, HALL_GOLD, 1);
        if (CtrPanel::carried.x < 0) {
            HallImage icon = hallImage(item.GetIconName());
            const int low = ctrDrop.y - 3, high = a.y + 17;
            const float scale = std::min({1.0f, float(low - high) / icon->height(), (a.w - 12.0f) / icon->width()});
            const int w = icon->width() * scale, h = icon->height() * scale;
            r.picture(icon, Recti({}, icon->size()), {a.x + (a.w - w) / 2, (low + high - h) / 2, w, h}, tint(item));
        }
        plate(ctrDrop, "Drop");
    }

    void beside() { // The map, while somebody outdoors says something.
        const Recti a = listenPlace();
        inset(a);
        const std::string place = pMapTable->pInfos[engine->_currentLoadedMapId].name;
        GUIFont *font = fitting(place, a.w - 8, {&*assets->pFontArrus, &*assets->pFontCreate, &*assets->pFontSmallnum});
        r.write(font, place, a.x + a.w / 2, a.y + 6, HALL_GOLD, 1);
        const CivilTime time = pParty->GetPlayingTime().toCivilTime();
        r.write(&*assets->pFontCreate, eight ? fmt::format("{} {} {}", time.day, localization->monthName(time.month - 1), time.year) : clock(), a.x + a.w / 2, a.y + 27, WHITE, 1);
        for (const CtrPanelButton &button : CtrPanel::buttons()) plate(button.screen, button.label);
    }

    // ---------------------------------------- All of them ----------------------------------------

    /** The bar at the bottom of the world. */
    void footer() {
        if (eight) { HallImage bar = hallImage("topbar2"); const int h = bar->height(); r.DrawQuad2D(bar, Recti(0, 0, 400, h), Recti(0, 240 - h, 400, h), WHITE); }
        else { HallImage bar = hallImage(style == HALL_GOOD ? "ib-foot-b.pcx" : style == HALL_EVIL ? "ib-foot-c.pcx" : "ib-foot-a.pcx"); const int w = bar->width(); r.DrawQuad2D(bar, Recti(0, 0, 200, 23), Recti(0, 217, 200, 23), WHITE); r.DrawQuad2D(bar, Recti(w - 200, 0, 200, 23), Recti(200, 217, 200, 23), WHITE); }
        inset({6, 220, 388, 17});
    }

    /** @return Whether the page has been drawn. */
    bool page(CtrPanelLayout layout, bool top) {
        switch (layout) {
        case LAYOUT_SAVES: saves(top); return true;
        case LAYOUT_STATS: stats(top); return true;
        case LAYOUT_SKILLS: skills(top); return true;
        case LAYOUT_INVENTORY: inventory(top); return true;
        case LAYOUT_AWARDS: awards(top); return true;
        case LAYOUT_CHEST: case LAYOUT_SHOP: goods(top); return true;
        case LAYOUT_BOOKS: books(top); return true;
        case LAYOUT_REST: rest(top); return true;
        case LAYOUT_QUICK: overview(top); return true;
        case LAYOUT_BEACON: beacon(top); return true;
        case LAYOUT_PORTAL: portal(top); return true;
        case LAYOUT_PARTY: r.onScreen(top ? r._top : r._bottom, true, [&] { party(top); }); return true;
        case LAYOUT_CREDITS: if (top) return false; credits(); return true;
        case LAYOUT_OPTIONS: if (top || pGUIWindow_CurrentMenu->eWindowType == hallwindow::MENU) return false; options(); return true;
        default: return false;
        }
    }

    static std::vector<CtrPanelPart> parts(CtrPanelLayout layout) {
        std::vector<CtrPanelPart> result;
        const bool eight = isMm8();
        auto touch = [&] { for (const Slab &slab : CtrRenderer::slabs()) { const Recti &c = slab.canvas; result.push_back({{c.x + c.w / 4, c.y + c.h / 4, std::max(1, c.w / 2), std::max(1, c.h / 2)}, slab.screen}); } };
        switch (layout) {
        case LAYOUT_STATS: { // The lines of the game, see `stat_string_coord`.
            static constexpr int left[] = {0x39, 0x4A, 0x5B, 0x6C, 0x7D, 0x8E, 0x9F}, right[] = {0x7E, 0x8F, 0xA0, 0xB1, 0xCA, 0xDD, 0xF0, 0x103, 0x116, 0x129};
            result = hallTabParts();
            for (int i = 0; i < 7; i++) result.push_back({{0x1A, left[i] + 4, 0xDC, 10}, {6, 8 + i * 26, 164, 26}});
            for (int i = 0; i < 10; i++) result.push_back({{0x111, right[i] + 4, 0xBA, 10}, i < 4 ? Recti(180, 8 + i * 19, 134, 19) : Recti(180, 99 + (i - 4) * 16, 134, 16)});
            break;
        }
        case LAYOUT_SKILLS:
            result = hallTabParts();
            for (const SkillRow &row : skillRows()) if (row.skill != SKILL_INVALID) result.push_back({{row.canvas.x + 2, row.canvas.y + 2, row.canvas.w - 4, row.canvas.h - 4}, row.screen});
            break;
        case LAYOUT_INVENTORY:
            if (current_screen_type != SCREEN_CASTING) result = hallTabParts();
            else if (pBtn_ExitCancel) { const Recti &a = pBtn_ExitCancel->rect; result.push_back({{a.x + 8, a.y + 8, a.w - 16, a.h - 16}, {120, 200, 82, 40}}); }
            for (int i = 0; i < heroes(); i++) { const Recti a = owner(i); result.push_back({ctrPortrait(i), {a.x - 3, a.y - 3, a.w + 6, a.h + 6}}); }
            result.push_back({Recti(inventoryGridOrigin(), Sizei(448, 288)), {6, 6, 14 * CELL, 9 * CELL}});
            result.push_back({figurePart(), FIGURE});
            if (ringscreenactive()) result.push_back({{475, 449, 20, 10}, {283, 164, 32, 32}}); // Back to the figure.
            break;
        case LAYOUT_AWARDS: case LAYOUT_QUICK:
            for (int i = 0; i < heroes(); i++) result.push_back({ctrPortrait(i), stripPlace(i, layout == LAYOUT_AWARDS ? 12 : 10)});
            touch();
            if (layout == LAYOUT_AWARDS) for (const CtrPanelPart &tab : hallTabParts()) result.push_back(tab);
            break;
        case LAYOUT_CHEST: case LAYOUT_SHOP:
            for (int i = 0; i < heroes(); i++) { const Recti a = buyer(i); result.push_back({ctrPortrait(i), {a.x - 4, a.y - 1, a.w + 10, a.h + 3}}); }
            result.push_back({goodsPart(), GOODS});
            touch();
            break;
        case LAYOUT_PORTAL: result = towns(); break;
        case LAYOUT_OPTIONS:
            if (pGUIWindow_CurrentMenu->eWindowType != hallwindow::MENU) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (!button->msg_param) { // The sliders themselves.
                const Recti &from = button->rect;
                if (const int row = hallSliderRow(button->msg); row >= 0) result.push_back({from, eight ? Recti(32, 37 + row * 55, 158, 24) : Recti(32, 27 + row * 46, 172, 24)});
                else if (button->msg == UIMSG_ChangeGammaLevel) result.push_back({from, eight ? Recti(61, 56, from.w, 26) : Recti(75, 29, from.w, 24)});
            }
            touch();
            break;
        case LAYOUT_SAVES: {
            if (!pGUIWindow_CurrentMenu) return {};
            const Recti bar = scrollBar();
            const Recti up(bar.x - 4, bar.y - 6, bar.w + 10, 30), down(bar.x - 4, bar.y + bar.h - 24, bar.w + 10, 30), between(bar.x - 4, bar.y + 24, bar.w + 10, bar.h - 48);
            if (!eight) { // Its places come from the window.
                const Pointi at = pGUIWindow_CurrentMenu->frameRect.topLeft();
                const int step = current_screen_type == SCREEN_SAVEGAME ? 20 : 21;
                for (int i = 0; i < ROWS; i++) result.push_back({{at.x + 22, at.y + 199 + i * step, 189, 16}, saveRow(i)});
                result.push_back({{at.x + 216, at.y + 217, 15, 105}, between}); result.push_back({{at.x + 216, at.y + 200, 15, 15}, up}); result.push_back({{at.x + 216, at.y + 324, 15, 15}, down});
                for (int i = 0; i < 2; i++) result.push_back({{at.x + 242 + i * 109, at.y + 303, 103, 37}, saveButton(i)});
                break;
            }
            const GUIButton *scroll = nullptr;
            for (const GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
                const Recti &b = button->rect, inner(b.x + 2, b.y + 2, b.w - 4, b.h - 4);
                if (button->msg == UIMSG_SelectLoadSlot && int(button->msg_param) < ROWS) result.push_back({inner, saveRow(button->msg_param)});
                else if (button->msg == UIMSG_SaveLoadScroll) scroll = button;
                else if (button->msg == UIMSG_SaveLoadBtn) result.push_back({inner, saveButton(0)});
                else if (button->msg == UIMSG_Cancel) result.push_back({inner, saveButton(1)});
            }
            if (scroll) result.push_back({{scroll->rect.x, scroll->rect.y + 1, scroll->rect.w, scroll->rect.h - 2}, between});
            for (const GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_ArrowUp || button->msg == UIMSG_DownArrow) result.push_back({button->rect, button->msg == UIMSG_ArrowUp ? up : down});
            break;
        }
        case LAYOUT_BOOKS: case LAYOUT_REST: case LAYOUT_BEACON: case LAYOUT_CREDITS: touch(); break;
        case LAYOUT_TALK: result = talkParts(); break;
        default: break;
        }
        return result;
    }
#ifdef HALL_EIGHT

    // ---------------------------------------- The inn of MM8 ----------------------------------------

    static Recti guest(int i) { const bool many = pParty->mm8InnCharacters.size() > 8; return {(many ? 34 : 16) + i % 4 * (many ? 48 : 50), 8 + i / 4 * 68, 44, 60}; }
    static Recti innButton(int i) { const bool many = pParty->mm8InnCharacters.size() > 8; return {many ? 232 : 222, 8 + i * 44, many ? 80 : 90, 36}; }
    static Recti innArrow(int i) { return {5, 8 + i * 68, 24, 60}; }
    void inn(bool top) {
        const auto *inn = dynamic_cast<GUIWindow_AdventurersInn *>(window_SpeakInHouse.get());
        if (!inn) return;
        const std::vector<Character> &all = pParty->mm8InnCharacters;
        Character *shown = inn->shownCharacter();
        auto picture = [&](const Character &c) { return hallImage(fmt::format("pc{:02}-01", c.uCurrentFace + 1)); };
        const bool dismiss = pParty->hasActiveCharacter() && pParty->activeCharacterIndex() > 0;
        if (!top) {
            r.onScreen(r._bottom, true, [&] {
                ground(false);
                for (int i = 0; i < 8; i++) {
                    const Recti a = guest(i);
                    const int which = inn->firstRow() * 2 + i;
                    inset(a, HALL_SECOND);
                    if (which >= int(all.size())) continue;
                    r.picture(picture(all[which]), {1, 1, 57, 77}, a, WHITE);
                    sunk(a);
                    if (shown == &all[which] || pressed(a)) { r.outline({a.x - 2, a.y - 2, a.w + 4, a.h + 4}, HALL_LIT); r.outline({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, Color(180, 140, 60)); }
                }
                if (all.size() > 8) for (int i = 0; i < 2; i++) { const Recti a = innArrow(i); stone(a, false, pressed(a)); r.DrawQuad2D(hallImage(i ? "ar_dn_up" : "ar_up_up"), {a.x + 3, a.y + 21}); }
                const bool away = shown && !inn->showsParty();
                plate(innButton(0), "Hire", false, !away); plate(innButton(1), "Dismiss", false, !(inn->showsParty() && dismiss)); plate(innButton(2), "Exit");
            });
            return strip(149);
        }
        r.onScreen(r._top, true, [&] {
            ground(true);
            const std::string title = houseTable[inn->houseId()].name;
            head("", "", title.empty() ? "The Adventurer's Inn" : title);
            if (!shown) return advice("Nobody is waiting here. Those who want to travel with you, and those that you dismiss, can be found at this place.");
            Character &c = *shown;
            GUIFont *large = &*assets->pFontArrus, *font = &*assets->pFontCreate, *small = &*assets->pFontSmallnum;
            inset({16, 40, 96, 120}, HALL_SECOND); inset({16, 168, 96, 64});
            if (CtrTexture *t = r.textureOf(picture(c))) oval(t, {0, 0, 59, 79}, {22, 44, 84, 112});
            r.write(large, fmt::format("Level {}", c.GetActualLevel()), 64, 178, HALL_GOLD, 1);
            const std::string kind(localization->className(c.classType));
            GUIFont *f = fitting(kind, 90, {large, font, small});
            r.write(f, kind, 64, f == large ? 204 : 206, WHITE, 1);
            popup({122, 40, 262, 192});
            r.write(fitting(c.name, 226, {large, font}), c.name, 253, 50, HALL_GOLD, 1);
            const std::pair<LstrId, int> values[] = {{LSTR_MIGHT, c.GetActualMight()}, {LSTR_INTELLECT, c.GetActualIntelligence()}, {LSTR_PERSONALITY, c.GetActualPersonality()}, {LSTR_ENDURANCE, c.GetActualEndurance()}, {LSTR_ACCURACY, c.GetActualAccuracy()}, {LSTR_SPEED, c.GetActualSpeed()}, {LSTR_LUCK, c.GetActualLuck()}};
            for (int i = 0; i < 7; i++) pair(small, localization->str(values[i].first), fmt::format("{}", values[i].second), 140, 240, 76 + i * 20);
            std::vector<Skill> skills;
            for (Skill skill : allVisibleSkills()) if (c.pActiveSkills[skill]) skills.push_back(skill);
            r.write(font, localization->str(LSTR_SKILLS), 262, 74, HALL_GOLD);
            const int step = std::min<int>(17, 130 / std::max<int>(1, skills.size()));
            for (int i = 0; i < int(skills.size()); i++) pair(small, characterSkillName(c, skills[i]), fmt::format("{}", c.getSkillValue(skills[i]).level()), 262, 366, 92 + i * step);
        });
    }
    static std::vector<CtrPanelPart> innParts() {
        std::vector<CtrPanelPart> result;
        const int waiting = pParty->mm8InnCharacters.size();
        for (int i = 0; i < 8; i++) result.push_back({{i % 2 ? 97 : 32, 46 + 75 * (i / 2), 63, 73}, guest(i)});
        if (waiting > 8) { result.push_back({{8, 45, 17, 17}, innArrow(0)}); result.push_back({{8, 324, 17, 17}, innArrow(1)}); }
        for (int i = 0; i < heroes(); i++) result.push_back({ctrPortrait(i), stripPlace(i, 149)});
        for (int i = 0; i < 3; i++) result.push_back({{520, i == 0 ? 380 : i == 1 ? 420 : 450, 75, 26}, innButton(i)});
        return result;
    }
#endif
};

void CtrRenderer::drawHallTalk() { Hall{*this}.talkPage(); }
#ifdef HALL_EIGHT
void CtrRenderer::drawHallPlay(bool listening) { Hall{*this}.play8(listening); }
#else
void CtrRenderer::drawHallPlay(bool listening) { Hall{*this}.play7(listening); }
#endif
#ifdef HALL_EIGHT
void CtrRenderer::drawHallInn(bool top) { Hall{*this}.inn(top); }
#endif
void CtrRenderer::drawHallFooter() { Hall{*this}.footer(); }
std::span<const CtrPanelButton> CtrRenderer::hallTalkButtons() { return Hall::talk().buttons; }
std::vector<CtrPanelPart> CtrRenderer::hallParts(int layout) {
#ifdef HALL_EIGHT
    if (layout == LAYOUT_INN) return Hall::innParts();
#endif
    return Hall::parts(CtrPanelLayout(layout));
}
void CtrRenderer::drawHallLoading(std::string_view tip) { Hall{*this}.loading(tip); }
void CtrRenderer::drawHallGuide() { Hall{*this}.guide(); }
void CtrRenderer::drawHallSpell(SpellId spell) { Hall{*this}.spell(spell); }
