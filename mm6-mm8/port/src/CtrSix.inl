// The pages of MM6: its marble with columns, dark stone for what's to be read, and its bronze buttons. A part of CtrPages.cpp.
// Everything is drawn at the size of the screens' own pixels.

enum { LOOK_PLATE, LOOK_EXIT, LOOK_BOOK, LOOK_NOTE, LOOK_ROSE, LOOK_PAINTED, LOOK_TURN, LOOK_BEACON, LOOK_ARROW };

static constexpr Color SIX_GOLD(236, 210, 120), SIX_GREEN(0, 210, 50), SIX_RED(230, 60, 45), SIX_INK(30, 20, 14);
static constexpr Recti SIX_BOOKS(16, 8, 139, 95);
static constexpr int SIX_BOOK_ENDS[] = {0, 38, 71, 103, 139};
static constexpr int SIX_TAB_Y = 206;
static Recti sixTab(int i) { return {i * 64, 200, 64, 40}; }

static std::vector<CtrPanelPart> sixTabParts() {
    std::vector<CtrPanelPart> result;
    for (int i = 0; i < 5; i++) result.push_back({{(i < 4 ? 22 + i * 93 : 394), 320, 64, 28}, sixTab(i)});
    return result;
}

static GUIWindow_LloydsBook *beaconBook() { return pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType == WindowType::WINDOW_LloydsBeacon ? static_cast<GUIWindow_LloydsBook *>(pGUIWindow_CurrentMenu.get()) : nullptr; }
static Recti sixBeacon(int i) { return {18 + i % 3 * 96, 8 + i / 3 * 90, 92, 68}; }

// What can be touched, see `CtrRenderer::slabs`. All other pages have their own places for the same buttons.
static bool sixSlabs(std::vector<CtrRenderer::Slab> *all) {
    using Slab = CtrRenderer::Slab;
    auto add = [&](const GUIButton *button, const Recti &screen, std::string label, int look = LOOK_PLATE, bool active = false, int value = 0) {
        if (button) all->push_back({button->rect, screen, std::move(label), active, false, look, value});
    };
    auto leave = [&](const Recti &screen) {
        if (pGUIWindow_CurrentMenu) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_Escape && button->rect.w > 4) return add(button, screen, "", LOOK_EXIT);
        add(pBtn_ExitCancel, screen, "", LOOK_EXIT);
    };
    auto str = [](LstrId id) { return std::string(localization->str(id)); };
    const CtrPanelLayout layout = CtrPanel::layout();
    switch (layout) {
    case LAYOUT_CHEST: leave({15, 200, 80, 40}); return true;
    case LAYOUT_SHOP:
        for (GUIWindow *window : lWindowList) for (GUIButton *button : window->vButtons) if (button->msg == UIMSG_Escape && button->rect.w > 4 && all->empty()) add(button, {15, 200, 80, 40}, "", LOOK_EXIT);
        return true;
    case LAYOUT_AWARDS:
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
            if (button->msg == UIMSG_ClickAwardsUpBtn) add(button, {10, 122, 145, 48}, "Up");
            if (button->msg == UIMSG_ClickAwardsDownBtn) add(button, {165, 122, 145, 48}, "Down");
        }
        return true;
    case LAYOUT_QUICK: leave({120, 198, 80, 42}); return true;
    case LAYOUT_REST:
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) switch (button->msg) {
            case UIMSG_Rest8Hour: add(button, {16, 12, 288, 46}, str(LSTR_REST_HEAL_8_HOURS), LOOK_ROSE, false, 1); break;
            case UIMSG_WaitTillDawn: add(button, {16, 70, 288, 38}, str(LSTR_WAIT_UNTIL_DAWN), LOOK_ROSE); break;
            case UIMSG_Wait1Hour: add(button, {16, 118, 139, 38}, str(LSTR_WAIT_1_HOUR), LOOK_ROSE); break;
            case UIMSG_Wait5Minutes: add(button, {165, 118, 139, 38}, str(LSTR_WAIT_5_MINUTES), LOOK_ROSE); break;
            case UIMSG_ExitRest: add(button, {66, 184, 188, 42}, str(LSTR_EXIT_REST), LOOK_ROSE); break;
            default: break;
        }
        return true;
    case LAYOUT_OPTIONS:
        if (pGUIWindow_CurrentMenu->eWindowType != WindowType::WINDOW_GameOptions) return false;
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) switch (button->msg) {
            case UIMSG_SetTurnSpeed: { const int i = button->msg_param == 128 ? 0 : button->msg_param == 64 ? 1 : 2; add(button, {222, 38 + i * 32, 84, 28}, "", LOOK_TURN, int(engine->config->settings.TurnSpeed.value()) == int(button->msg_param), i); break; }
            case UIMSG_ChangeSoundVolume: case UIMSG_ChangeMusicVolume: case UIMSG_ChangeVoiceVolume:
                if (button->msg_param) add(button, {button->msg_param == 4 ? 14 : 192, 26 + (button->msg == UIMSG_ChangeSoundVolume ? 0 : button->msg == UIMSG_ChangeMusicVolume ? 46 : 92), 22, 26}, "", LOOK_PAINTED);
                break;
            case UIMSG_ToggleWalkSound: add(button, {16, 147, 226, 21}, "", LOOK_PAINTED, engine->config->settings.WalkSound.value(), 1); break;
            case UIMSG_ToggleShowDamage: add(button, {16, 169, 226, 21}, "", LOOK_PAINTED, engine->config->settings.ShowHits.value(), 2); break;
            default: break;
        }
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_Escape && button->rect.w > 4) { add(button, {60, 196, 200, 42}, "", LOOK_PAINTED); break; }
        if (ctrGuide::isOffered()) all->push_back({Recti(-100, -100, 1, 1), ctrGuide::BUTTON, "Guide"}); // See CtrPlatform.
        return true;
    case LAYOUT_BOOKS: {
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        const std::pair<GUIButton *, WindowType> books[] = {{pBtn_Quests, WindowType::WINDOW_QuestBook}, {pBtn_Autonotes, WindowType::WINDOW_AutonotesBook}, {pBtn_Maps, WindowType::WINDOW_MapsBook}, {pBtn_Calendar, WindowType::WINDOW_CalendarBook}};
        for (int i = 0; i < 4; i++) add(books[i].first, {SIX_BOOKS.x + SIX_BOOK_ENDS[i], SIX_BOOKS.y, SIX_BOOK_ENDS[i + 1] - SIX_BOOK_ENDS[i], SIX_BOOKS.h}, "", LOOK_BOOK, books[i].second == type, i);
        const bool notes = type == WindowType::WINDOW_AutonotesBook;
        if (type == WindowType::WINDOW_MapsBook) {
            leave({194, 190, 80, 48});
            add(bookButton(BOOK_SCROLL_UP), {58, 112, 55, 34}, "North"); add(bookButton(BOOK_SCROLL_LEFT), {16, 150, 66, 34}, "West");
            add(bookButton(BOOK_SCROLL_RIGHT), {89, 150, 66, 34}, "East"); add(bookButton(BOOK_SCROLL_DOWN), {58, 188, 55, 34}, "South");
            add(bookButton(BOOK_ZOOM_IN), {165, 112, 139, 34}, str(LSTR_ZOOM_IN)); add(bookButton(BOOK_ZOOM_OUT), {165, 150, 139, 34}, str(LSTR_ZOOM_OUT));
            return true;
        }
        leave(type == WindowType::WINDOW_CalendarBook ? Recti(120, 194, 80, 44) : notes ? Recti(120, 203, 80, 37) : Recti(120, 178, 80, 44));
        if (type != WindowType::WINDOW_CalendarBook) {
            const int y = notes ? 172 : 116, h = notes ? 28 : 44;
            for (int i = 0; i < 2; i++) if (GUIButton *button = bookButton(i ? BOOK_NEXT_PAGE : BOOK_PREV_PAGE)) {
                add(button, {i ? 165 : 16, y, 139, h}, i ? "Next page" : "Previous page");
                all->back().dim = !static_cast<GUIWindow_Book *>(pGUIWindow_CurrentMenu.get())->canTurnPage(i); // Nothing more to read there.
            }
        }
        if (notes) {
            const std::tuple<BookButtonAction, const char *, AutonoteType, int, int> kinds[] = {{BOOK_NOTES_POTION, "Potions", AUTONOTE_POTION_RECIPE, 17, 55}, {BOOK_NOTES_FOUNTAIN, "Fountains", AUTONOTE_STAT_HINT, 72, 68}, {BOOK_NOTES_OBELISK, "Obelisks", AUTONOTE_OBELISK, 140, 58},
                {BOOK_NOTES_SEER, "Seer", AUTONOTE_SEER, 198, 51}, {BOOK_NOTES_MISC, "Other", AUTONOTE_MISC, 249, 54}};
            for (int i = 0; i < 5; i++) if (GUIButton *button = bookButton(std::get<0>(kinds[i]))) add(button, {std::get<3>(kinds[i]), 110, std::get<4>(kinds[i]), 56}, std::get<1>(kinds[i]), LOOK_NOTE, std::get<2>(kinds[i]) == autonoteBookDisplayType, i + 1);
        }
        return true;
    }
    case LAYOUT_BEACON: {
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_InstallOrRecallBeacon) add(button, sixBeacon(button->msg_param), "", LOOK_BEACON, false, button->msg_param);
            else if (button->msg == UIMSG_LloydBookFlipButton) add(button, {button->msg_param ? 165 : 16, 188, 139, 42}, str(button->msg_param ? LSTR_RECALL_BEACON : LSTR_SET_BEACON), LOOK_PLATE, beaconBook()->isRecalling() == !!button->msg_param);
        leave({212, 108, 88, 50});
        return true;
    }
    default: return false;
    }
}

struct CtrRenderer::Six {
    CtrRenderer &r;
    enum Stuff { STONE, GREEN, BLUE, PAPER, GRID };

    // ---------------------------------------- What everything is made of ----------------------------------------

    CtrTexture *made(int which) {
        static CtrTexture *all[5] = {};
        static constexpr const char *names[] = {"marmor-oben", "marmor-unten", "marmor-gruen", "marmor-rosa", "marmor-ecken"};
        if (!all[which]) all[which] = r.kept(names[which], [&]() -> CtrTexture * {
            try {
                CtrTexture *t = CtrTexture::create(which == 0 ? ctrMarbleGround(400) : which == 1 ? ctrMarbleGround(320) : which == 2 ? ctrGreenMarble() : which == 3 ? ctrRoseMarble() : ctrMarbleCorners());
                if (which == 3) assets->getImage_Solid("restmain")->dropPixels();
                if (which == 4) assets->getImage_Solid("backhand")->dropPixels();
                return t;
            } catch (const std::bad_alloc &) { return nullptr; }
        });
        if (all[which]) all[which]->lastUse = r._frame;
        return all[which];
    }

    void part(CtrTexture *t, const Recti &from, const Recti &to, Color color = WHITE) {
        if (!t) return;
        r.use({t});
        r.quad(to.x, to.y, to.x + to.w, to.y + to.h, t->u(from.x), t->v(from.y), t->u(from.x + from.w), t->v(from.y + from.h), color);
    }

    void ground(bool top, bool columns = true) {
        if (columns) return part(made(!top), {0, 0, top ? 400 : 320, 240}, {0, 0, top ? 400 : 320, 240});
        if (!top) return part(made(0), {40, 0, 320, 240}, BOTTOM);
        part(made(0), {30, 0, 200, 240}, {0, 0, 200, 240}); part(made(0), {370, 0, -200, 240}, {200, 0, 200, 240});
    }
    void rose(bool top) { part(made(3), {0, 0, top ? 400 : 320, 240}, {0, 0, top ? 400 : 320, 240}); }

    static Color black(float part) { return Color(0, 0, 0, part * 255); }

    void bevel(const Recti &a, bool sunk, Color dark = Color(44, 40, 38), Color light = Color(232, 226, 220)) {
        if (!sunk) std::swap(dark, light);
        r.box({a.x - 1, a.y - 1, a.w + 1, 1}, dark); r.box({a.x - 1, a.y, 1, a.h}, dark);
        r.box({a.x + a.w, a.y - 1, 1, a.h + 2}, light); r.box({a.x - 1, a.y + a.h, a.w + 1, 1}, light);
    }

    void fill(const Recti &a, Stuff stuff) {
        auto from = [&](int w, int h) { return Pointi(a.x * 2 % std::max(1, w - a.w + 1), a.y * 2 % std::max(1, h - a.h + 1)); };
        if (stuff == GREEN) { const Pointi p = from(400, 240); part(made(2), Recti(p, a.size()), a); }
        else if (stuff == BLUE) r.DrawQuad2D(assets->getIcon("backevt"), Recti(Pointi(18, 24), a.size()), a, WHITE);
        else if (stuff == PAPER) { const Pointi p = from(396, 288); r.DrawQuad2D(assets->getIcon("book"), Recti(Pointi(34, 26) + p, a.size()), a, WHITE); }
        else if (stuff == GRID) r.picture(assets->getIcon("fr_inven"), {3, 3, 442, 282}, a, Color(230, 230, 230));
        else { const Pointi p = from(460, 344); r.DrawQuad2D(assets->getIcon("leather"), Recti(p, a.size()), a, WHITE); }
    }

    /** A part that's sunk into the marble. */
    void inset(const Recti &a, Stuff stuff = STONE, bool corners = false) {
        fill(a, stuff);
        bevel(a, true);
        bevel({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, true, Color(96, 90, 88), Color(200, 194, 190));
        static constexpr float DARK[] = {0.55f, 0.35f, 0.18f};
        for (int k = 0; k < 3; k++) { r.box({a.x + k, a.y + k, a.w - k, 1}, black(DARK[k])); r.box({a.x + k, a.y + k + 1, 1, a.h - k - 1}, black(DARK[k])); }
        if (corners) ornaments(a);
    }

    void ornaments(const Recti &a) {
        static constexpr int Q = 20;
        for (int i = 0; i < 4; i++) part(made(4), {i % 2 * Q, i / 2 * Q, Q, Q}, {i % 2 ? a.x + a.w - Q : a.x, i / 2 ? a.y + a.h - Q : a.y, Q, Q});
    }

    void shade(const Recti &a) { // Below and to the right of something that lies on the marble.
        for (int k = 0; k < 3; k++) { const Color c = black(0.36f - k * 0.11f); r.box({a.x + 2 + k, a.y + a.h + k, a.w - 2, 1}, c); r.box({a.x + a.w + k, a.y + 2 + k, 1, a.h - 2}, c); }
    }

    /** Polished marble with the golden edge that the menu of the game has. */
    void panel(const Recti &a, float light) {
        shade(a);
        CtrTexture *stone = made(0);
        const int u = 20 + (a.x * 3 + a.y * 5) % std::max(1, 360 - a.w), v = (a.y * 3 + a.x) % std::max(1, 241 - a.h);
        const int c = 255 * light;
        part(stone, {u, v, a.w, a.h}, a, Color(c, c * 0.985f, c * 0.97f));
        static constexpr int B = 3, W = 218, H = 40;
        static constexpr float DARK[] = {0.6f, 0.42f, 0.2f};
        for (int k = 0; k < 3; k++) { r.box({a.x + B + k, a.y + B + k, a.w - 2 * B - k, 1}, black(DARK[k])); r.box({a.x + B + k, a.y + B + k + 1, 1, a.h - 2 * B - k - 1}, black(DARK[k])); }
        GraphicsImage *edge = assets->getIcon("load_up");
        for (int x = 0; x < a.w; x += W - 2 * B) { const int w = std::min(W - 2 * B, a.w - x); r.DrawQuad2D(edge, Recti(B, 0, w, B), Recti(a.x + x, a.y, w, B), WHITE); r.DrawQuad2D(edge, Recti(B, H - B, w, B), Recti(a.x + x, a.y + a.h - B, w, B), WHITE); }
        for (int y = 0; y < a.h; y += H - 2 * B) { const int h = std::min(H - 2 * B, a.h - y); r.DrawQuad2D(edge, Recti(0, B, B, h), Recti(a.x, a.y + y, B, h), WHITE); r.DrawQuad2D(edge, Recti(W - B, B, B, h), Recti(a.x + a.w - B, a.y + y, B, h), WHITE); }
        for (int i = 0; i < 4; i++) r.DrawQuad2D(edge, Recti(i % 2 ? W - B : 0, i / 2 ? H - B : 0, B, B), Recti(i % 2 ? a.x + a.w - B : a.x, i / 2 ? a.y + a.h - B : a.y, B, B), WHITE);
    }

    static bool pressed(const Recti &a) { return CtrPanel::touched && a.contains(CtrPanel::stylus); }

    /** Text that fits: the largest of the fonts that isn't too wide. */
    GUIFont *fitting(std::string_view text, int space, std::initializer_list<GUIFont *> fonts) {
        for (GUIFont *font : fonts) if (width(font, text) <= space) return font;
        return *(fonts.end() - 1);
    }

    void plate(const Recti &a, const std::string &label, bool active = false, bool dim = false) {
        const bool down = pressed(a);
        panel(a, down ? 0.5f : 0.67f);
        GUIFont *font = fitting(label, a.w - 8, {&*assets->pFontCreate, &*assets->pFontSmallnum});
        r.write(font, label, a.x + a.w / 2, a.y + (a.h - 14) / 2 - 1 + down + 2 * (font != &*assets->pFontCreate), active ? SIX_GOLD : dim ? Color(150, 146, 142) : WHITE, 1);
    }

    /** One of the bronze buttons, with its middle at (cx, cy). */
    void bronze(const std::string &name, int cx, int cy, bool lit = false, const Rectf &shape = Rectf(0.5f, 0.5f, 63, 31), bool down = false) {
        const int w = std::ceil(shape.w), h = std::ceil(shape.h), x = cx - w / 2, y = cy - h / 2;
        r.use({r._white});
        r.ellipse(Rectf(x + 0.5f, y + 1, w + 1, h + 3), 0.5f, 0.5f, 0.5f, 0.5f, Color(20, 16, 14, 60));
        r.ellipse(Rectf(x + 1.5f, y + 2.5f, w, h), 0.5f, 0.5f, 0.5f, 0.5f, Color(20, 16, 14, 90));
        r.drawOval(name.c_str(), shape, {x, y}, down ? Color(170, 160, 140) : WHITE);
        if (lit) r.ring(Rectf(x + 0.5f, y + 0.5f, w - 1, h - 1), 2.2f, Color(250, 224, 130));
    }

    void leave(const Recti &a) { bronze("buttexi1", a.x + a.w / 2, a.y + a.h / 2, false, Rectf(0.5f, 0.5f, 63, 31), pressed(a)); }

    void tabs(int active) {
        static constexpr const char *names[] = {"buttsta1", "buttski1", "buttinv1", "buttawa1", "buttexi1"};
        for (int i = 0; i < 5; i++) bronze(names[i], i * 64 + 32, SIX_TAB_Y + 15, i == active, Rectf(0.5f, 0.5f, 63, 31), pressed(sixTab(i)));
    }

    /** @return Where the next line goes. */
    int flow(GUIFont *font, const std::string &text, int x, int y, int w, int step, Color color = WHITE, bool draw = true, int bottom = 1000) {
        const std::string lines = font->WrapText(text, w, 0);
        for (size_t from = 0; from <= lines.size();) {
            const size_t to = std::min(lines.find('\n', from), lines.size());
            if (draw && y + step <= bottom + 3) r.write(font, lines.substr(from, to - from), x, y, color);
            y += step; from = to + 1;
        }
        return y;
    }

    void line(int x, int y, int w) { r.box({x, y, w, 1}, Color(24, 22, 22, 230)); r.box({x, y + 1, w, 1}, Color(130, 128, 126, 130)); }

    void head(const std::string &left, const std::string &right, const std::string &middle = "", Color rightColor = WHITE) {
        inset({16, 8, 368, 24});
        GUIFont *font = &*assets->pFontArrus;
        if (!right.empty()) r.write(font, right, 376, 10, rightColor, 2);
        if (!middle.empty()) { GUIFont *f = fitting(middle, 352, {font, &*assets->pFontCreate, &*assets->pFontSmallnum}); r.write(f, middle, 200, f == font ? 10 : 12, SIX_GOLD, 1); }
        if (!left.empty()) { GUIFont *f = fitting(left, 340 - (right.empty() ? 0 : width(font, right)), {font, &*assets->pFontCreate, &*assets->pFontSmallnum}); r.write(f, left, 24, f == font ? 10 : 12, SIX_GOLD); }
    }

    void pair(GUIFont *font, const std::string &name, const std::string &value, int x0, int x1, int y, Color color = WHITE, Color nameColor = WHITE) { r.write(font, name, x0, y, nameColor); r.write(font, value, x1, y, color, 2); }
    /** The part behind the slash is always white, like in the game. */
    void amount(GUIFont *font, const std::string &name, int now, int most, int x0, int x1, int y) {
        const std::string rest = fmt::format(" / {}", most);
        r.write(font, name, x0, y, WHITE); r.write(font, rest, x1, y, WHITE, 2);
        r.write(font, fmt::format("{}", now), x1 - width(font, rest), y, UI_GetHealthManaAndOtherQualitiesStringColor(now, most), 2);
    }

    void portraits(int y) {
        std::vector<CtrPanelPart> parts;
        for (int i = 0; i < 4; i++) ctrMm6Hero(&parts, i, 13 + i * 74, y);
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.fromCanvas(parts, WHITE);
    }

    // ---------------------------------------- What is explained ----------------------------------------

    void explained(const std::string &title, const std::string &text, const std::string &below = "", Color belowColor = WHITE) {
        inset({16, 40, 368, 192}, STONE, true);
        r.write(&*assets->pFontArrus, title, 200, 45, SIX_GOLD, 1);
        GUIFont *small = &*assets->pFontSmallnum;
        int step = 15;
        while (step > 11 && flow(small, text, 34, 70, 332, step, WHITE, false) > (below.empty() ? 228 : 206)) step--;
        const int y = flow(small, text, 34, 70, 332, step, WHITE, true, 228);
        if (!below.empty()) r.write(small, below, 200, std::max(y + 4, 212), belowColor, 1);
    }

    /** The explanations of the game say "Expert:<tab>..." or something like it, or have their own lines for that. */
    void item(Item *item, int bottom) {
        CtrItemText text;
        ctrItemText = &text;
        GameUI_DrawItemInfo(item);
        ctrItemText = nullptr;
        if (text.name.empty()) return;
        GUIFont *title = &*assets->pFontArrus, *font = &*assets->pFontCreate, *small = &*assets->pFontSmallnum;
        // Beside a picture as long as there's room for all of it, then without.
        auto write = [&](const Recti &a, bool compact, int step, bool draw) {
            const int x = a.x + 16, w = a.w - 32, x1 = x + w;
            int y = a.y + 6;
            GUIFont *f = fitting(text.name, w, {title, font, small});
            if (draw) r.write(f, text.name, a.x + a.w / 2, y, SIX_GOLD, 1);
            y += 23;
            std::string row;
            for (const auto &[name, value] : text.facts) {
                if (value.empty()) { y = flow(small, name, x, y + 1, w, step, WHITE, draw) + 2; continue; }
                if (width(font, name) + 12 + width(font, value) > w) { y = flow(small, name + ": " + value, x, y + 1, w, step, WHITE, draw) + 2; continue; }
                if (compact) { row += (row.empty() ? "" : "    ") + name + ": " + value; continue; }
                if (draw) pair(font, name, value, x, x1, y, WHITE, SIX_GOLD);
                y += 17;
            }
            if (!row.empty()) y = flow(small, row, x, y, w, step, WHITE, draw) + 2;
            if (!text.warning.empty()) { if (draw) r.write(font, text.warning, a.x + a.w / 2, text.facts.empty() ? a.y + a.h / 2 - 8 : y, SIX_RED, 1); y += 17; }
            if (!text.description.empty()) { if (draw && !text.facts.empty()) line(x, y + 2, w); y = flow(small, text.description, x, y + 6, w, step, WHITE, draw, a.y + a.h - 4); }
            return y;
        };
        const Recti beside(122, 8, 262, bottom - 8), whole(16, 8, 368, bottom - 8);
        const int low = bottom - 5;
        for (int k = 0; k < 6; k++) {
            const bool picture = k < 3, compact = k == 2 || k == 4 || k == 5;
            const int step = k % 3 == 0 ? 15 : k % 3 == 1 ? 13 : 12;
            const Recti &a = picture ? beside : whole;
            if (k < 5 && write(a, compact, step, false) > low) continue;
            if (picture) {
                const Recti window(16, 8, 96, bottom - 8);
                inset(window, BLUE, true);
                GraphicsImage *icon = assets->getImage_ColorKey(item->GetIconName());
                const float scale = std::min({1.0f, (window.w - 14.0f) / icon->width(), (window.h - 14.0f) / icon->height()});
                const int w = icon->width() * scale, h = icon->height() * scale;
                const Recti at(window.x + (window.w - w) / 2, window.y + (window.h - h) / 2, w, h);
                r.picture(icon, Recti({}, icon->size()), {at.x + 3, at.y + 4, w, h}, Color(0, 0, 0, 130));
                r.picture(icon, Recti({}, icon->size()), at, item->IsBroken() ? Color(255, 0, 0) : WHITE);
            }
            inset(a, STONE, true);
            write(a, compact, step, true);
            return;
        }
    }

    // ---------------------------------------- The character ----------------------------------------

    static const char *classIcon(Class type) {
        static constexpr const char *names[] = {"ic_knig", "ic_knig", "ic_knig", "ic_palad", "ic_arch", "ic_arch", "ic_cler", "ic_druid", "ic_sorc"};
        const int i = std::to_underlying(type) / 4;
        return i >= 0 && i < 9 ? names[i] : names[0];
    }

    void stats(bool top) {
        Character &c = pParty->activeCharacter();
        auto str = [](LstrId id) { return std::string(localization->str(id)); };
        std::string title, text;
        const bool known = hint(&title, &text);
        if (!top) {
            r.onScreen(r._bottom, true, [&] {
                ground(false, false);
                inset({6, 6, 164, 186}); inset({180, 6, 134, 82}); inset({180, 98, 134, 94});
                GUIFont *font = &*assets->pFontSmallnum;
                auto lit = [&](const Recti &a, const std::string &name) { if (known && name == title) r.box(a, Color(250, 214, 110, 60)); };
                const std::tuple<LstrId, int, int> attributes[] = {{LSTR_MIGHT, c.GetActualMight(), c.GetBaseMight()}, {LSTR_INTELLECT, c.GetActualIntelligence(), c.GetBaseIntelligence()},
                    {LSTR_PERSONALITY, c.GetActualPersonality(), c.GetBasePersonality()}, {LSTR_ENDURANCE, c.GetActualEndurance(), c.GetBaseEndurance()}, {LSTR_ACCURACY, c.GetActualAccuracy(), c.GetBaseAccuracy()},
                    {LSTR_SPEED, c.GetActualSpeed(), c.GetBaseSpeed()}, {LSTR_LUCK, c.GetActualLuck(), c.GetBaseLuck()}};
                for (int i = 0; i < 7; i++) { lit({8, 9 + i * 26, 160, 24}, str(std::get<0>(attributes[i]))); amount(font, str(std::get<0>(attributes[i])), std::get<1>(attributes[i]), std::get<2>(attributes[i]), 14, 162, 14 + i * 26); }
                const std::pair<LstrId, std::string> fight[] = {{LSTR_ATTACK, fmt::format("{:+}", c.GetActualAttack(false))}, {LSTR_DAMAGE, c.GetMeleeDamageString()}, {LSTR_SHOOT, fmt::format("{:+}", c.GetRangedAttack())}, {LSTR_DAMAGE, c.GetRangedDamageString()}};
                const LstrId fightTitles[] = {LSTR_ATTACK_BONUS, LSTR_ATTACK_DAMAGE, LSTR_SHOOT_BONUS, LSTR_SHOOT_DAMAGE};
                for (int i = 0; i < 4; i++) { lit({182, 9 + i * 19, 130, 19}, str(fightTitles[i])); pair(font, str(fight[i].first), fight[i].second, 187, 307, 11 + i * 19); }
                const std::pair<LstrId, Attribute> all[] = {{LSTR_FIRE, ATTRIBUTE_RESIST_FIRE}, {LSTR_ELECTRICITY, ATTRIBUTE_RESIST_AIR}, {LSTR_COLD, ATTRIBUTE_RESIST_WATER}, {LSTR_POISON, ATTRIBUTE_RESIST_BODY}, {LSTR_MAGIC, ATTRIBUTE_RESIST_MIND}};
                for (int i = 0; i < 5; i++) { lit({182, 100 + i * 18, 130, 18}, str(all[i].first)); amount(font, str(all[i].first), c.GetActualResistance(all[i].second), c.GetBaseResistance(all[i].second), 187, 307, 102 + i * 18); }
                tabs(0);
            });
            return;
        }
        const std::string points = fmt::format("{}: {}", str(LSTR_SKILL_POINTS), c.uSkillPoints);
        r.onScreen(r._top, true, [&] {
            ground(true);
            head(NameAndTitle(c.name, c.classType), points, "", c.uSkillPoints ? SIX_GREEN : WHITE);
            if (known) return explained(title, text);
            GUIFont *font = &*assets->pFontArrus;
            inset({16, 132, 98, 100}, GREEN);
            GraphicsImage *icon = assets->getImage_ColorKey(classIcon(c.classType));
            const Pointi at(65 - int(icon->width()) / 2, 168 - int(icon->height()) / 2);
            r.DrawQuad2D(icon, at + Pointi(2, 3), Color(0, 0, 0, 130)); r.DrawQuad2D(icon, at);
            const std::string name(localization->className(c.classType));
            GUIFont *f = fitting(name, 92, {font, &*assets->pFontCreate, &*assets->pFontSmallnum});
            r.write(f, name, 65, f == font ? 204 : 206, WHITE, 1);
            inset({124, 40, 260, 60}); inset({124, 108, 260, 60}); inset({124, 176, 260, 56});
            amount(font, str(LSTR_LEVEL), c.GetActualLevel(), c.GetBaseLevel(), 134, 374, 43);
            pair(font, str(LSTR_EXPERIENCE), fmt::format("{}", c.experience), 134, 374, 62, c.GetExperienceDisplayColor());
            amount(font, str(LSTR_AGE), c.GetActualAge(), c.GetBaseAge(), 134, 374, 81);
            amount(font, str(LSTR_HIT_POINTS), c.health, c.GetMaxHealth(), 134, 374, 111);
            amount(font, str(LSTR_SPELL_POINTS), c.mana, c.GetMaxMana(), 134, 374, 130);
            amount(font, str(LSTR_ARMOR_CLASS), c.GetActualAC(), c.GetBaseAC(), 134, 374, 149);
            const Condition condition = c.GetMajorConditionIdx();
            pair(font, str(LSTR_CONDITION), std::string(localization->characterConditionName(condition)), 134, 374, 181, GetConditionDrawColor(condition));
            pair(font, str(LSTR_QUICK_SPELL), c.uQuickSpell != SPELL_NONE ? pSpellStats->pInfos[c.uQuickSpell].pShortName : str(LSTR_NONE), 134, 374, 206);
        });
        if (known) return;
        std::vector<CtrPanelPart> hero;
        ctrMm6Hero(&hero, pParty->activeCharacterIndex(), 30, 45);
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.fromCanvas(hero, WHITE);
    }

    void skills(bool top) {
        Character &c = pParty->activeCharacter();
        const Pointi pointer = mouse->position();
        auto canRaise = [&](Skill skill) { const int level = c.getSkillValue(skill).level(); return c.uSkillPoints > level && skills_max_level[skill] > level && skills_max_level[skill] != 1; };
        static constexpr Color BLUE_INK(90, 190, 255);
        if (!top) {
            r.onScreen(r._bottom, true, [&] {
                ground(false, false);
                inset({6, 6, 150, 188}); inset({164, 6, 150, 188});
                GUIFont *font = &*assets->pFontLucida;
                for (const SkillRow &row : skillRows()) {
                    const Recti &a = row.screen;
                    const int y = a.y + (a.h - 17) / 2;
                    if (row.header || row.skill == SKILL_INVALID) { r.write(font, localization->str(row.title), a.x + (row.header ? 4 : 10), y, row.header ? SIX_GOLD : WHITE); continue; }
                    if (row.canvas.contains(pointer)) r.box(a, Color(250, 214, 110, 60));
                    const Color color = canRaise(row.skill) ? BLUE_INK : WHITE;
                    r.write(font, characterSkillName(c, row.skill), a.x + 10, y, color);
                    r.write(font, skills_max_level[row.skill] == 1 ? "-" : fmt::format("{}", c.getSkillValue(row.skill).level()), a.x + a.w - 6, y, color, 2);
                }
                tabs(1);
            });
            return;
        }
        r.onScreen(r._top, true, [&] {
            ground(true);
            head(c.name, fmt::format("{}: {}", localization->str(LSTR_SKILL_POINTS), c.uSkillPoints), "", c.uSkillPoints ? SIX_GREEN : WHITE);
            for (const SkillRow &row : skillRows()) if (row.skill != SKILL_INVALID && row.canvas.contains(pointer)) {
                const CombinedSkillValue value = c.getSkillValue(row.skill);
                inset({16, 40, 368, 192}, STONE, true);
                GUIFont *small = &*assets->pFontSmallnum;
                r.write(&*assets->pFontArrus, characterSkillName(c, row.skill), 200, 44, SIX_GOLD, 1);
                r.write(small, value.mastery() == MASTERY_NONE || value.mastery() == MASTERY_NOVICE ? fmt::format("{} {}", localization->str(LSTR_LEVEL), value.level()) : fmt::format("{} {}, {}", localization->str(LSTR_LEVEL), value.level(), localization->masteryName(value.mastery())), 370, 48, WHITE, 2);
                const int most = value.mastery() >= MASTERY_MASTER ? 3 : value.mastery() == MASTERY_EXPERT ? 2 : 1;
                const std::pair<LstrId, std::string> levels[] = {{LSTR_NORMAL, std::string(localization->skillDescriptionNormal(row.skill))}, {LSTR_EXPERT, std::string(localization->skillDescriptionExpert(row.skill))}, {LSTR_MASTER, std::string(localization->skillDescriptionMaster(row.skill))}};
                auto write = [&](int step, bool draw) {
                    int y = flow(small, std::string(localization->skillDescription(row.skill)), 32, 68, 338, step, WHITE, draw) + 3;
                    if (draw) line(34, y, 332);
                    y += 6;
                    for (int i = 0; i < 3; i++) { if (draw) r.write(small, localization->str(levels[i].first), 34, y, SIX_GOLD); y = flow(small, levels[i].second, 100, y, 266, step, i < most ? WHITE : Color(170, 168, 164), draw) + 1; }
                    return y;
                };
                int step = 15;
                while (step > 11 && write(step, false) > 212) step--;
                write(step, true);
                if (canRaise(row.skill)) r.write(small, fmt::format("Tap again to raise it to {}", value.level() + 1), 200, 214, BLUE_INK, 1);
                else if (skills_max_level[row.skill] > value.level() && skills_max_level[row.skill] != 1) r.write(small, fmt::format("The next level takes {} points", value.level() + 1), 200, 214, WHITE, 1);
                return;
            }
            inset({16, 40, 368, 192}, STONE, true);
            flow(&*assets->pFontCreate, "Tap a skill to read about it, and once more to raise it.\n\nSkill points are awarded whenever your character trains for a new level.", 36, 70, 330, 19);
        });
    }

    void awards(bool top) {
        if (!top) {
            r.onScreen(r._bottom, true, [&] { ground(false, false); });
            portraits(20);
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
            r.write(f, name, 24 + width(font, before), f == font ? 10 : 12, SIX_GOLD);
            inset({16, 40, 368, 192}, STONE, true);
            int y = 49;
            if (window) for (const std::string &text : window->awardsFromHere() | std::views::keys) { // All of them are white, there are no kinds.
                const int next = flow(font, text, 36, y, 332, 18, WHITE, false) + 6;
                if (next > 236) break;
                flow(font, text, 36, y, 332, 18);
                y = next;
            }
        });
    }

    static constexpr int CELL = 15;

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
                inset({16, 40, 368, 192}, STONE, true);
                if (casting) flow(&*assets->pFontCreate, "Touch the item that the spell is for.\n\nTap a portrait for somebody else's items.", 36, 70, 330, 19);
                else flow(&*assets->pFontCreate, "Drag an item onto the figure to put it on, or onto a portrait to give it to somebody.\n\nHold L and touch an item to only look at it.", 36, 70, 330, 19);
            });
            return;
        }
        static constexpr Recti FIGURE(224, 6, 90, 190);
        const bool rings = ringscreenactive();
        r.onScreen(r._bottom, true, [&] {
            ground(false, false);
            grid({6, 6, 14 * CELL, 9 * CELL});
            for (InventoryEntry entry : c.inventory.entries()) if (entry.zone() == INVENTORY_ZONE_GRID) {
                const Recti cells = entry.geometry();
                GraphicsImage *icon = assets->getImage_Alpha(entry->GetIconName());
                const float scale = CELL / 32.0f, w = icon->width() * scale, h = icon->height() * scale;
                const Recti at(std::lround(6 + cells.x * CELL + (cells.w * CELL - w) / 2), std::lround(6 + cells.y * CELL + (cells.h * CELL - h) / 2), std::lround(w), std::lround(h));
                r.picture(icon, Recti({}, icon->size()), at, tint(*entry.get()));
            }
            if (casting) leave({120, 200, 80, 40}); else tabs(2);
            bevel(FIGURE, true); bevel({FIGURE.x - 1, FIGURE.y - 1, FIGURE.w + 2, FIGURE.h + 2}, true, Color(96, 90, 88), Color(200, 194, 190));
        });
        std::vector<CtrPanelPart> parts;
        for (int i = 0; i < 4; i++) parts.push_back({ctrPortrait(i), portrait(i)});
        parts.push_back({{481, 8, 156, 342}, FIGURE});
        C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
        r.onScreen(r._bottom, false, [&] { r.use({r._white}); for (int i = 0; i < 4; i++) { const Recti a = portrait(i); r.ellipse(Rectf(a.x + 1.5f, a.y + 2.5f, a.w, a.h), 0.5f, 0.5f, 0.5f, 0.5f, Color(20, 16, 14, 110)); } });
        r.fromCanvas(parts, WHITE);
        r.onScreen(r._bottom, false, [&] {
            const Recti a = portrait(pParty->activeCharacterIndex());
            r.ring(Rectf(a.x + 0.5f, a.y + 0.5f, a.w - 1, a.h - 1), 1.6f, Color(250, 224, 130));
            if (rings && ui_character_inventory_magnification_glass) r.DrawQuad2D(ui_character_inventory_magnification_glass, {283, 164});
            const Item &held = pParty->pPickedItem;
            if (held.itemId == ITEM_NULL) return;
            GraphicsImage *icon = assets->getIcon(held.GetIconName()); // Under the stylus.
            const Pointi at = CtrPanel::stylus.x < 0 ? Pointi(112, 72) : CtrPanel::stylus, offset = mouse->pickedItemOffset;
            r.picture(icon, Recti({}, icon->size()), inSight({at.x + offset.x * CELL / 32, at.y + offset.y * CELL / 32, int(icon->width()) * CELL / 32, int(icon->height()) * CELL / 32}), tint(held));
        });
    }

    static bool isOval(const Recti &a) { return a.w == 64 && a.y == 200 || std::ranges::any_of(CtrRenderer::slabs(), [&](const Slab &slab) { return slab.look == LOOK_EXIT && slab.screen == a; }) || a == Recti(30, 184, 124, 50) || a == Recti(166, 184, 124, 50) || CtrPanel::layout() == LAYOUT_PARTY && a.x == 232; }
    static Recti portrait(int i) { return {10 + i * 53, 146, 41, 55}; }
    static Color tint(const Item &item) { return item.IsBroken() ? Color(255, 0, 0) : !item.IsIdentified() ? Color(0, 255, 0) : WHITE; }
    static void once(Item *item) { // Says something about it only once.
        static const Item *last = nullptr; static ItemId lastId = ITEM_NULL;
        identifyOrRepairReactionPlayed = item == last && item->itemId == lastId;
        last = item; lastId = item->itemId;
    }

    void grid(const Recti &a) { // Its own lines, as those of the picture would get lost when it's made smaller.
        fill(a, GRID);
        r.box(a, Color(40, 14, 4, 90));
        for (int x = CELL; x < a.w; x += CELL) r.box({a.x + x, a.y, 1, a.h}, Color(104, 40, 12));
        for (int y = CELL; y < a.h; y += CELL) r.box({a.x, a.y + y, a.w, 1}, Color(104, 40, 12));
        bevel(a, true); bevel({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, true, Color(96, 90, 88), Color(200, 194, 190));
    }

    // ---------------------------------------- Chests & shops ----------------------------------------

    static constexpr Recti GOODS = {6, 6, 256, 191};
    static Recti buyer(int i) { return {271, 4 + i * 58, 39, 54}; }

    void goods(bool top) {
        const bool shop = CtrPanel::layout() == LAYOUT_SHOP;
        if (!top) {
            r.onScreen(r._bottom, true, [&] {
                ground(false, false);
                bevel(GOODS, true); bevel({GOODS.x - 1, GOODS.y - 1, GOODS.w + 2, GOODS.h + 2}, true, Color(96, 90, 88), Color(200, 194, 190));
                slabs();
                inset({134, 208, 92, 22});
                r.write(&*assets->pFontCreate, fmt::format("{}", pParty->GetGold()), 180, 211, WHITE, 1);
                r.drawThing(r.thing("border1.pcx", {120, 206, 48, 40}, true, 0.9f), 247, 218);
                r.use({r._white});
                for (int i = 0; i < 4; i++) { const Recti a = buyer(i); r.ellipse(Rectf(a.x + 1.5f, a.y + 2.5f, a.w, a.h), 0.5f, 0.5f, 0.5f, 0.5f, Color(20, 16, 14, 110)); }
            });
            std::vector<CtrPanelPart> parts = {{ctrGoodsArea(), GOODS}};
            for (int i = 0; i < 4; i++) parts.push_back({ctrPortrait(i), buyer(i)});
            C3D_TexSetFilter(&r._canvasTexture, GPU_LINEAR, GPU_LINEAR);
            r.fromCanvas(parts, WHITE);
            r.onScreen(r._bottom, false, [&] {
                const Recti a = buyer(pParty->activeCharacterIndex());
                r.ring(Rectf(a.x + 0.5f, a.y + 0.5f, a.w - 1, a.h - 1), 1.6f, Color(250, 224, 130));
                const Item &held = pParty->pPickedItem;
                if (shop || held.itemId == ITEM_NULL) return;
                GraphicsImage *icon = assets->getIcon(held.GetIconName());
                const Pointi at = CtrPanel::stylus.x < 0 ? Pointi(130, 100) : CtrPanel::stylus, offset = mouse->pickedItemOffset;
                r.picture(icon, Recti({}, icon->size()), inSight({at.x + offset.x * 5 / 9, at.y + offset.y * 5 / 9, int(icon->width()) * 5 / 9, int(icon->height()) * 5 / 9}), tint(held));
            });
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
                if (item) { bottom = 232 - h - 10; inset({16, 232 - h, 368, h}); GUIWindow::DrawTitleText(font, 0, 0, WHITE, lines, 3, Recti(24, 232 - h + 4, 352, h)); }
                else { head("", "", ctrStatusText); inset({16, 40, 368, 192}, STONE, true); GUIWindow::DrawTitleText(font, 0, 0, WHITE, lines, 3, Recti(24, 136 - h / 2, 352, h)); return; }
            }
            if (item) { once(item); return this->item(item, bottom); }
            head("", "", shop ? ctrStatusText : NameAndTitle(c.name, c.classType));
            inset({16, 40, 368, 192}, STONE, true);
            flow(font, shop ? "Touch something to see what it is and what it costs. Touch it again to go ahead." : "Drag an item onto a portrait to give it to somebody. Tap the portrait of the active character to see the inventory.\n\nHold L and touch an item to only look at it.", 36, 66, 330, 19);
        });
    }

    // ---------------------------------------- Magic ----------------------------------------

    void spell(SpellId spell) {
        Character &c = pParty->activeCharacter();
        ground(true);
        head(c.name, fmt::format("{}: {} / {}", localization->str(LSTR_SPELL_POINTS), c.mana, c.GetMaxMana()));
        const Skill skill = skillForMagicSchool(c.lastOpenedSpellbookPage);
        const Mastery mastery = c.getSkillValue(skill).mastery();
        if (spell == SPELL_NONE || mastery == MASTERY_NONE) {
            const bool any = mastery != MASTERY_NONE && std::ranges::any_of(pGUIWindow_CurrentMenu->vButtons, [](GUIButton *button) { return button->msg == UIMSG_SelectSpell; });
            inset({16, 40, 368, 192}, STONE, true);
            flow(&*assets->pFontCreate, any ? "Tap a spell to read about it, and once more to cast it." : "No spells here yet. Guilds teach the skills of magic, and sell the books.", 36, 70, 330, 19);
            return;
        }
        const SpellInfo &info = pSpellStats->pInfos[spell];
        GUIFont *small = &*assets->pFontSmallnum;
        const std::pair<LstrId, std::string> levels[] = {{LSTR_NORMAL, info.pBasicSkillDesc}, {LSTR_EXPERT, info.pExpertSkillDesc}, {LSTR_MASTER, info.pMasterSkillDesc}};
        const int most = mastery >= MASTERY_MASTER ? 3 : mastery == MASTERY_EXPERT ? 2 : 1;
        const std::string cost = fmt::format("{}: {}", localization->str(LSTR_SP_COST), spellManaCost(spell, mastery));
        auto write = [&](const Recti &a, int step, bool draw) {
            const int x = a.x + 12, w = a.w - 24;
            if (draw) r.write(&*assets->pFontArrus, info.name, a.x + a.w / 2, a.y + 4, SIX_GOLD, 1);
            int y = flow(small, info.pDescription, x, a.y + 27, w, step, WHITE, draw) + 3;
            if (draw) line(x, y, w);
            y += 5;
            for (int i = 0; i < 3; i++) { if (draw) r.write(small, localization->str(levels[i].first), x, y, SIX_GOLD); y = flow(small, levels[i].second, x + 58, y, w - 58, step, i < most ? WHITE : Color(170, 168, 164), draw) + 1; }
            return y;
        };
        static constexpr Recti BESIDE(136, 40, 248, 192), WHOLE(16, 40, 368, 192);
        int step = 14;
        while (step > 11 && write(BESIDE, step, false) > 231) step--;
        if (step == 11) { // Without the picture there's more room.
            step = 14;
            while (step > 10 && write(WHOLE, step, false) > 216) step--;
            inset(WHOLE, STONE, true);
            write(WHOLE, step, true);
            r.write(small, cost, 200, 216, SIX_GOLD, 1);
            return;
        }
        inset({16, 40, 110, 192}, PAPER, true);
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_SelectSpell && static_cast<SpellId>(button->msg_param) == spell && !button->vTextures.empty() && button->vTextures[0]) {
            GraphicsImage *icon = button->vTextures[0];
            const float scale = std::min(1.3f, 94.0f / icon->width());
            const int w = icon->width() * scale, h = icon->height() * scale;
            r.picture(icon, Recti({}, icon->size()), {71 - w / 2, 112 - h / 2, w, h}, WHITE);
        }
        GUIFont *ink = notes();
        r.write(ink, localization->skillName(skill), 71, 176, SIX_INK, 1);
        r.write(ink, cost, 71, 196, SIX_INK, 1);
        inset(BESIDE, STONE, true);
        write(BESIDE, step, true);
    }

    static GUIFont *notes() { if (!assets->pFontBookOnlyShadow) assets->pFontBookOnlyShadow = GUIFont::LoadFont("autonote.fnt"); return &*assets->pFontBookOnlyShadow; }
    static GUIFont *names() { if (!assets->pFontBookLloyds) assets->pFontBookLloyds = GUIFont::LoadFont("spell.fnt"); return &*assets->pFontBookLloyds; }
    static GUIFont *titles() { if (!assets->pFontBookTitle) assets->pFontBookTitle = GUIFont::LoadFont("book2.fnt"); return &*assets->pFontBookTitle; }

    // ---------------------------------------- Books ----------------------------------------

    void slabs() {
        for (const Slab &slab : CtrRenderer::slabs()) {
            const Recti &a = slab.screen;
            switch (slab.look) {
            case LOOK_PLATE: plate(a, slab.label, slab.active, slab.dim); break;
            case LOOK_EXIT: leave(a); break;
            case LOOK_ROSE: {
                const bool down = pressed(a);
                shade(a);
                part(made(3), {20 + a.x % 40, (a.y * 3 + 17) % (240 - a.h), a.w, a.h}, a, down ? Color(205, 200, 200) : WHITE);
                bevel({a.x + 1, a.y + 1, a.w - 2, a.h - 2}, down, Color(60, 24, 18), Color(246, 220, 204));
                bevel({a.x + 2, a.y + 2, a.w - 4, a.h - 4}, down, Color(110, 60, 44), Color(226, 190, 170));
                r.write(&*assets->pFontCreate, slab.label, slab.value ? a.x + 104 : a.x + a.w / 2, a.y + (a.h - 14) / 2 - 1 + down, WHITE, 1);
                if (slab.value) { // How much food that takes.
                    const Recti food(a.x + a.w - 82, a.y + 9, 72, a.h - 18);
                    inset(food, GREEN);
                    r.drawThing(r.thing("border1.pcx", {12, 206, 34, 40}, true, 0.68f), food.x + 18, food.y + food.h / 2);
                    r.write(&*assets->pFontCreate, fmt::format("{}", foodRequiredToRest), food.x + 48, food.y + (food.h - 14) / 2 - 1, pParty->GetFood() < foodRequiredToRest ? SIX_RED : WHITE, 1);
                }
                break;
            }
            case LOOK_NOTE: {
                const int middle = a.x + a.w / 2;
                GraphicsImage *icon = assets->getImage_ColorKey(fmt::format("anot{}{}", slab.value, slab.active ? "on" : "off"));
                r.DrawQuad2D(icon, Recti(3, 3, 26, 29), Recti(middle - 13, a.y + 5, 26, 29), WHITE);
                r.write(names(), slab.label, middle, a.y + 37, slab.active ? Color(170, 30, 10) : SIX_INK, 1);
                break;
            }
            default: break;
            }
        }
    }

    void books(bool top) {
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        const bool map = type == WindowType::WINDOW_MapsBook;
        if (top) {
            r.onScreen(r._top, true, [&] { ground(true); });
            if (map) r.drawMm6Map(); else r.drawMm6Page();
            return;
        }
        r.onScreen(r._bottom, true, [&] {
            ground(false);
            // The shelf: the open one is lit.
            const Recti &a = SIX_BOOKS;
            shade(a);
            for (const Slab &slab : CtrRenderer::slabs()) if (slab.look == LOOK_BOOK) r.DrawQuad2D(assets->getImage_PCXFromIconsLOD("border1.pcx"), Recti(20 + SIX_BOOK_ENDS[slab.value], 117, slab.screen.w, a.h), slab.screen, slab.active ? WHITE : pressed(slab.screen) ? Color(210, 200, 170) : Color(135, 135, 135));
            inset({165, 10, 139, 91}, STONE, true);
            const std::string place = pMapTable->pInfos[engine->_currentLoadedMapId].name;
            const CivilTime time = pParty->GetPlayingTime().toCivilTime();
            const std::string title = map ? place : type == WindowType::WINDOW_QuestBook ? "Current Quests" : type == WindowType::WINDOW_AutonotesBook ? "Auto Notes" : "Time in Enroth";
            std::string below = fmt::format("{} {}:{:02} {}", std::string(localization->dayName(time.dayOfWeek - 1)).substr(0, 3), time.hourAmPm, time.minute, localization->amPm(time.isPm));
            for (const Slab &slab : CtrRenderer::slabs()) if (slab.look == LOOK_NOTE && slab.active) below = slab.label;
            GUIFont *font = fitting(title, 131, {&*assets->pFontArrus, &*assets->pFontCreate, &*assets->pFontSmallnum});
            r.write(font, title, 234, 33, SIX_GOLD, 1);
            r.write(&*assets->pFontCreate, below, 234, 58, WHITE, 1);
            if (type == WindowType::WINDOW_AutonotesBook) inset({16, 111, 288, 54}, PAPER);
            if (type == WindowType::WINDOW_CalendarBook) logo({16, 118, 288, 72});
            slabs();
        });
    }

    void logo(const Recti &a) {
        static CtrTexture *all[2] = {};
        CtrTexture *&t = all[a.w > 300];
        if (!t) t = r.reduced("loadsave", {10, 9, 439, 111}, a.w, a.h);
        if (!t) return;
        t->lastUse = r._frame;
        shade(a);
        r.drawTexture(t, a);
    }

    // ---------------------------------------- Rest, overview ----------------------------------------

    void rest(bool top) {
        extern GraphicsImage *rest_ui_sky_frame_current;
        extern GraphicsImage *rest_ui_hourglass_frame_current;
        if (!top) { r.onScreen(r._bottom, true, [&] { rose(false); slabs(); }); return; }
        r.onScreen(r._top, true, [&] {
            rose(true);
            const Recti sky(10, 8, 380, 102), a(72, 122, 256, 110);
            if (rest_ui_sky_frame_current) { const Sizei size = rest_ui_sky_frame_current->size(); r.picture(rest_ui_sky_frame_current, Recti(size.w * 10 / 400, 0, size.w * 380 / 400, size.h), sky, WHITE); }
            bevel(sky, true, Color(70, 20, 14), Color(240, 212, 196)); bevel({sky.x - 1, sky.y - 1, sky.w + 2, sky.h + 2}, true, Color(70, 20, 14), Color(240, 212, 196));
            inset(a, GREEN);
            if (GraphicsImage *glass = rest_ui_hourglass_frame_current) { const int h = 98, w = int(glass->width()) * h / std::max<int>(1, glass->height()); r.picture(glass, Recti({}, glass->size()), {a.x + 48 - w / 2, a.y + a.h / 2 - h / 2, w, h}, WHITE); }
            GUIFont *font = &*assets->pFontArrus;
            const CivilTime time = pParty->GetPlayingTime().toCivilTime();
            const std::pair<std::string, std::string> rows[] = {{localization->str(LSTR_TIME), fmt::format("{}:{:02} {}", time.hourAmPm, time.minute, localization->amPm(time.isPm))}, {localization->str(LSTR_DAY_CAPITALIZED), fmt::format("{}", time.day)}, {localization->str(LSTR_MONTH), fmt::format("{}", time.month)}, {localization->str(LSTR_YEAR), fmt::format("{}", time.year)}};
            for (int i = 0; i < 4; i++) pair(font, rows[i].first, rows[i].second, 178, 314, 131 + i * 23, WHITE, SIX_GOLD);
        });
    }

    void overview(bool top) {
        auto str = [](LstrId id) { return std::string(localization->str(id)); };
        if (!top) {
            r.onScreen(r._bottom, true, [&] { ground(false); });
            portraits(14);
            r.onScreen(r._bottom, false, [&] {
                GUIFont *font = &*assets->pFontArrus, *numbers = &*assets->pFontCreate;
                inset({16, 108, 288, 46});
                const int reputation = pParty->GetPartyReputation();
                pair(font, str(LSTR_REPUTATION), std::string(mm6_talk::reputationString(mm6_topics::partyReputation())), 26, 294, 111, reputation < 0 ? SIX_GREEN : reputation <= 5 ? WHITE : SIX_RED, SIX_GOLD);
                pair(font, str(LSTR_FAME), fmt::format("{}", pParty->fame()), 26, 294, 131, WHITE, SIX_GOLD);
                inset({46, 168, 70, 22}); inset({164, 168, 96, 22});
                r.drawThing(r.thing("border1.pcx", {12, 206, 34, 40}, true, 0.95f), 32, 178); r.drawThing(r.thing("border1.pcx", {120, 206, 48, 40}, true, 0.95f), 281, 178);
                r.write(numbers, fmt::format("{}", pParty->GetFood()), 81, 171, WHITE, 1); r.write(numbers, fmt::format("{}", pParty->GetGold()), 212, 171, WHITE, 1);
                slabs();
            });
            return;
        }
        r.onScreen(r._top, true, [&] {
            ground(true, false);
            GUIFont *font = &*assets->pFontSmallnum;
            static constexpr int LEFT = 60, STEP = 84, WIDTH = 80;
            inset({6, 6, 388, 20});
            inset({6, 32, 50, 202});
            for (int i = 0; i < 4; i++) inset({LEFT + i * STEP, 32, i < 3 ? WIDTH : 82, 202});
            const LstrId rows[] = {LSTR_LEVEL, LSTR_CLASS, LSTR_HP, LSTR_SP, LSTR_AC, LSTR_ATTACK, LSTR_DMG, LSTR_SHOOT, LSTR_DMG, LSTR_SKILLS, LSTR_POINTS, LSTR_COND, LSTR_QSPELL};
            for (int i = 0; i < 13; i++) r.write(font, str(rows[i]), 10, 36 + i * 15, SIX_GOLD);
            for (int n = 0; n < 4; n++) {
                Character &c = pParty->pCharacters[n];
                const int middle = LEFT + n * STEP + WIDTH / 2;
                int y = 36;
                auto fit = [&](std::string text) { // The first word becomes a letter, or the last one gets a full stop.
                    if (size_t gap = text.find(' '); width(font, text) > WIDTH - 6 && gap != text.npos && std::isalpha(text[0])) text = text.substr(0, 1) + ". " + text.substr(gap + 1);
                    if (width(font, text) > WIDTH - 6) { while (text.size() > 1 && width(font, text + ".") > WIDTH - 6) text.pop_back(); text += '.'; }
                    return text;
                };
                auto cell = [&](const std::string &text, Color color = WHITE) { r.write(font, fit(text), middle, y, color, 1); y += 15; };
                r.write(font, fit(c.name), middle, 9, SIX_GOLD, 1);
                cell(fmt::format("{}", c.GetActualLevel()), c.GetActualLevel() <= c.GetBaseLevel() ? c.GetExperienceDisplayColor() : SIX_GREEN);
                cell(std::string(localization->expand(localization->className(c.classType))));
                cell(fmt::format("{}", c.health), UI_GetHealthManaAndOtherQualitiesStringColor(c.health, c.GetMaxHealth()));
                cell(fmt::format("{}", c.mana), UI_GetHealthManaAndOtherQualitiesStringColor(c.mana, c.GetMaxMana()));
                cell(fmt::format("{}", c.GetActualAC()), UI_GetHealthManaAndOtherQualitiesStringColor(c.GetActualAC(), c.GetBaseAC()));
                cell(fmt::format("{:+}", c.GetActualAttack(false)));
                cell(c.GetMeleeDamageString());
                cell(fmt::format("{:+}", c.GetRangedAttack()));
                cell(c.GetRangedDamageString());
                cell(fmt::format("{}", int(std::ranges::count_if(allVisibleSkills(), [&](Skill skill) { return !!c.pActiveSkills[skill]; }))));
                cell(fmt::format("{}", c.uSkillPoints), c.uSkillPoints ? SIX_GREEN : WHITE);
                cell(std::string(localization->characterConditionName(c.GetMajorConditionIdx())), GetConditionDrawColor(c.GetMajorConditionIdx()));
                cell(c.uQuickSpell != SPELL_NONE ? pSpellStats->pInfos[c.uQuickSpell].pShortName : str(LSTR_NONE));
            }
        });
    }

    // ---------------------------------------- Travel ----------------------------------------

    void band(const std::string &title, int y) { // The title of a book on its ornament.
        r.DrawQuad2D(assets->getImage_ColorKey("lb_pl_bg"), Recti(45, 16, 288, 26), Recti(56, y, 288, 26), WHITE);
        r.write(titles(), title, 200, y - 1, WHITE, 1);
    }

    void beacon(bool top) {
        GUIWindow_LloydsBook *book = beaconBook();
        if (!book) return;
        const Character &c = pParty->pCharacters[book->caster()];
        const bool recalling = book->isRecalling();
        if (top) {
            r.onScreen(r._top, true, [&] {
                ground(true);
                inset({16, 8, 368, 224}, PAPER);
                band(std::string(localization->str(recalling ? LSTR_RECALL_BEACON : LSTR_SET_BEACON)), 18);
                GUIFont *ink = notes();
                int y = flow(ink, recalling ? "Touch the place that you want to return to." : "Choose a place for the beacon. Later you can return to it from anywhere.", 46, 62, 310, 18, SIX_INK) + 10;
                for (int i = 0; i < book->maxBeacons(); i++) if (c.vBeacons[i]) {
                    const CivilDuration d = (c.vBeacons[i]->uBeaconTime - pParty->GetPlayingTime()).toCivilDuration();
                    const std::string left = d.days > 0 ? fmt::format("{} {}", d.days, localization->str(d.days == 1 ? LSTR_DAY_CAPITALIZED : LSTR_DAYS)) : d.hours > 0 ? fmt::format("{} {}", d.hours, localization->str(d.hours == 1 ? LSTR_HOUR : LSTR_HOURS)) : fmt::format("{} {}", d.minutes, localization->str(d.minutes == 1 ? LSTR_MINUTE : LSTR_MINUTES));
                    pair(ink, fmt::format("{}. {}", i + 1, pMapTable->pInfos[c.vBeacons[i]->mapId].name), left, 46, 356, y, SIX_INK, SIX_INK);
                    y += 19;
                }
            });
            return;
        }
        r.onScreen(r._bottom, true, [&] {
            ground(false);
            for (int i = 0; i < book->maxBeacons(); i++) {
                const Recti a = sixBeacon(i);
                if (!c.vBeacons[i]) {
                    if (recalling) continue;
                    inset(a, PAPER);
                    r.write(names(), localization->str(LSTR_AVAILABLE), a.x + a.w / 2, a.y + a.h / 2 - 7, Color(60, 44, 30), 1);
                    continue;
                }
                inset(a, STONE);
                if (GraphicsImage *view = c.vBeacons[i]->image) r.picture(view, Recti({}, view->size()), a, WHITE);
                std::string name = pMapTable->pInfos[c.vBeacons[i]->mapId].name;
                while (name.size() > 1 && width(names(), name) > 94) name.pop_back();
                r.write(names(), name, a.x + a.w / 2, a.y + a.h + 3, SIX_INK, 1);
            }
            for (int i = 0; i < book->maxBeacons(); i++) if (pressed(sixBeacon(i)) && (c.vBeacons[i] || !recalling)) r.outline(sixBeacon(i), Color(250, 224, 130));
            slabs();
        });
    }

    static constexpr Recti PORTAL = {8, 3, 304, 234}, PORTAL_FROM = {20, 5, 401, 328}; // Of the picture, which is at (8, 8).
    void portal(bool top) {
        GraphicsImage *map = assets->getImage_ColorKey("townport", Color(255, 0, 255));
        if (top) {
            r.onScreen(r._top, true, [&] {
                ground(true);
                const Recti a(16, 8, 368, 224);
                r.DrawQuad2D(map, Recti(36, 48, a.w, a.h), a, WHITE);
                bevel(a, true); bevel({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, true, Color(96, 90, 88), Color(200, 194, 190));
                ornaments(a);
            });
            return;
        }
        r.onScreen(r._bottom, true, [&] {
            ground(false, false);
            r.picture(map, PORTAL_FROM, {PORTAL.x + 3, PORTAL.y + 3, PORTAL.w, PORTAL.h}, Color(0, 0, 0, 110));
            r.picture(map, PORTAL_FROM, PORTAL, WHITE);
            r.write(&*assets->pFontArrus, localization->str(LSTR_TOWN_PORTAL), 164, 13, WHITE, 1);
            for (const CtrPanelPart &town : towns()) if (pressed(town.screen)) r.ring(Rectf(town.screen.x, town.screen.y, town.screen.w, town.screen.h), 2, Color(200, 40, 20));
        });
    }
    static std::vector<CtrPanelPart> towns() {
        std::vector<CtrPanelPart> result;
        if (pGUIWindow_CurrentMenu) for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_ClickTownInTP) {
            const Recti &b = button->rect;
            const float sx = float(PORTAL.w) / PORTAL_FROM.w, sy = float(PORTAL.h) / PORTAL_FROM.h;
            result.push_back({b, {int(PORTAL.x + (b.x - 8 - PORTAL_FROM.x) * sx) - 3, int(PORTAL.y + (b.y - 8 - PORTAL_FROM.y) * sy) - 3, int(b.w * sx) + 6, int(b.h * sy) + 6}});
        }
        return result;
    }

    // ---------------------------------------- Menus ----------------------------------------

    static constexpr int SAVE_STEP = 23;
    void saves(bool top) {
        const bool saving = current_screen_type == SCREEN_SAVEGAME;
        GUIWindow_SaveLoad *menu = saveLoadMenu();
        const std::vector<SavegameSlot> &slots = menu->slots();
        if (!top) {
            r.onScreen(r._bottom, true, [&] {
                ground(false);
                panel({16, 8, 268, 168}, 0.67f);
                for (int i = 0; i < ROWS; i++) {
                    const int slot = menu->scrollPosition() + i, y = 11 + i * SAVE_STEP;
                    const bool selected = menu->hasSelectedSlot() && slot == menu->selectedIndex();
                    if (selected) r.box({19, y + (i > 0), 262, SAVE_STEP - 1}, Color(250, 214, 110, 115));
                    if (i) { r.box({20, y - 1, 260, 1}, Color(236, 206, 150, 230)); r.box({20, y, 260, 1}, Color(60, 50, 44, 130)); }
                    if (slot >= int(slots.size())) continue;
                    const std::string name = slots[slot].fileName.empty() ? std::string(localization->str(LSTR_NEW_SAVE)) : slots[slot].header.name;
                    r.write(fitting(name, 244, {&*assets->pFontCreate, &*assets->pFontSmallnum}), name, 28, y + 4, selected ? Color(255, 244, 190) : WHITE);
                }
                GraphicsImage *paper = assets->getIcon("loadsave"); // Its bar with both arrows.
                const Recti bar(286, 8, 21, 168);
                shade(bar);
                r.DrawQuad2D(paper, Recti(206, 184, 21, 60), Recti(bar.x, bar.y, 21, 60), WHITE);
                r.DrawQuad2D(paper, Recti(206, 224, 21, 60), Recti(bar.x, bar.y + 40, 21, 60), WHITE); r.DrawQuad2D(paper, Recti(206, 224, 21, 60), Recti(bar.x, bar.y + 90, 21, 60), WHITE);
                r.DrawQuad2D(paper, Recti(206, 310, 21, 22), Recti(bar.x, bar.y + 146, 21, 22), WHITE);
                for (const Recti &a : {Recti(281, 4, 32, 30), Recti(281, 150, 32, 30)}) if (pressed(a)) r.box({bar.x + 2, a.y < 80 ? bar.y + 2 : bar.y + 148, 17, 18}, Color(0, 0, 0, 90));
                if (int more = int(slots.size()) - ROWS; more > 0) r.DrawQuad2D(assets->getIcon("con_x"), {289, 28 + std::min(menu->scrollPosition(), more) * 106 / more});
                panel({16, 186, 288, 46}, 0.98f);
                for (int i = 0; i < 2; i++) bronze("loadsave", 92 + i * 136, 209, false, Rectf(267 + i * 100, 297, 63, 30.3f), pressed({30 + i * 136, 184, 124, 50}));
            });
            return;
        }
        r.onScreen(r._top, true, [&] {
            ground(true);
            logo({32, 8, 336, 85});
            const Recti view(19, 107, 152, 118);
            panel({view.x - 3, view.y - 3, view.w + 6, view.h + 6}, 0.3f);
            inset({184, 104, 200, 84});
            static CtrTexture *plates[2] = {};
            CtrTexture *&t = plates[saving];
            if (!t) t = r.reduced(saving ? "save_up" : "load_up", {0, 0, 218, 40}, 200, 36);
            if (t) { t->lastUse = r._frame; shade({184, 197, 200, 36}); r.drawTexture(t, {184, 197, 200, 36}); }
            if (!menu->hasSelectedSlot() || menu->selectedSlot().fileName.empty()) return;
            const SavegameSlot &slot = menu->selectedSlot();
            if (slot.thumbnail) r.picture(slot.thumbnail.get(), Recti({}, slot.thumbnail->size()), view, WHITE);
            const CivilTime time = slot.header.playingTime.toCivilTime();
            const std::string lines[] = {pMapTable->pInfos[pMapTable->GetMapInfo(slot.header.locationName)].name, fmt::format("{} {}:{:02} {}", localization->dayName(time.dayOfWeek - 1), time.hourAmPm, time.minute, localization->amPm(time.isPm)), fmt::format("{} {} {}", time.day, localization->monthName(time.month - 1), time.year)};
            for (int i = 0; i < 3; i++) { GUIFont *font = fitting(lines[i], 190, {&*assets->pFontArrus, &*assets->pFontCreate, &*assets->pFontSmallnum}); r.write(font, lines[i], 284, 111 + i * 24, i ? WHITE : SIX_GOLD, 1); }
        });
    }

    void options() { // The panels of the game, in another order.
        r.onScreen(r._bottom, true, [&] {
            ground(false);
            GraphicsImage *from = assets->getImage_ColorKey("ControlBG");
            const auto &settings = engine->config->settings;
            const int values[] = {settings.SoundLevel.value(), settings.MusicLevel.value(), settings.VoiceLevel.value()};
            static constexpr int Y[] = {7, 58, 108};
            GraphicsImage *cross = assets->getIcon("con_x");
            for (int i = 0; i < 3; i++) {
                const Recti a(16, 8 + i * 46, 198, 41);
                shade(a);
                r.DrawQuad2D(from, Recti(251, Y[i], 198, 41), a, WHITE);
                r.DrawQuad2D(cross, {a.x + 18 + std::clamp(values[i], 0, 9) * 16, a.y + 22});
            }
            panel({221, 8, 86, 133}, 0.75f);
            r.write(&*assets->pFontCreate, "Turn Rate", 264, 15, SIX_GOLD, 1);
            shade({16, 148, 228, 41});
            r.DrawQuad2D(from, Recti(10, 158, 228, 41), Recti(16, 148, 228, 41), WHITE);
            GraphicsImage *resume = assets->getIcon("con_resh");
            shade({60, 196, 200, 42});
            r.DrawQuad2D(resume, Recti(0, 0, 200, 42), Recti(60, 196, 200, 42), pressed({60, 196, 200, 42}) ? Color(190, 190, 190) : WHITE);
            static constexpr const char *speeds[] = {"con_16x", "con_32x", "con_smoo"};
            for (const Slab &slab : CtrRenderer::slabs()) {
                const Recti &a = slab.screen;
                if (slab.look == LOOK_TURN) {
                    const Recti at(228, a.y + 6, 72, 16);
                    if (slab.active) { r.outline({at.x - 2, at.y - 2, at.w + 4, at.h + 4}, Color(250, 224, 130)); r.outline({at.x - 1, at.y - 1, at.w + 2, at.h + 2}, Color(250, 224, 130)); }
                    r.DrawQuad2D(assets->getIcon(speeds[slab.value]), Recti(0, 0, 72, 16), at, slab.active ? WHITE : pressed(a) ? Color(200, 200, 200) : Color(140, 140, 140));
                } else if (slab.look == LOOK_PAINTED && slab.value && slab.active) r.DrawQuad2D(cross, {19, a.y + (slab.value == 1 ? 4 : 2)});
                else if (slab.look == LOOK_PLATE) plate(a, slab.label);
            }
        });
    }

    void guide() { // Below its text.
        ground(false);
        const bool options = ctrGuide::page() == ctrGuide::PAGES;
        static constexpr const char *names[ctrGuide::OPTIONS] = {"Gyro sensor", "Gyro speed", "Reverse left and right", "Reverse up and down", "FPS display"};
        if (options) {
            inset({16, 8, 288, 176});
            for (int i = 0; i < ctrGuide::OPTIONS; i++) {
                const Recti a = ctrGuide::optionButton(i);
                r.write(&*assets->pFontCreate, names[i], 26, a.y + 6, i == ctrGuide::row ? SIX_GOLD : WHITE);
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

    void loading(std::string_view tip) {
        ground(false);
        logo({16, 14, 288, 73});
        inset({16, 104, 288, 120}, STONE, true);
        const int count = 1 + std::ranges::count(tip, '\n');
        for (int y = 164 - count * 12; !tip.empty(); y += 24) {
            const size_t end = tip.find('\n');
            r.write(&*assets->pFontArrus, tip.substr(0, end), 160, y, WHITE, 1);
            tip = end == tip.npos ? std::string_view() : tip.substr(end + 1);
        }
    }

    // ---------------------------------------- Creating a party ----------------------------------------

    void face(int which, int cx, int y, int w, int h) {
        CtrTexture *t = r.mm6Portrait(which);
        if (!t) return;
        C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
        const Rectf at(cx - w / 2.0f, y, w, h);
        r.use({r._white});
        r.ellipse(Rectf(at.x + 2, at.y + 3, at.w, at.h - 2), 0.5f, 0.5f, 0.5f, 0.5f, Color(0, 0, 0, 110));
        r.drawTexture(t, {int(at.x), y, w, h});
    }

    void partyButton(const PartyButton &button) {
        const Recti &a = button.screen;
        switch (button.action) {
        case PARTY_ATTRIBUTE: break;
        case PARTY_FACE: r.DrawQuad2D(assets->getIcon(button.value < 0 ? "con_arrl" : "con_arrr"), Recti(0, 0, 16, 16), Recti(a.x + (button.value < 0 ? 3 : a.w - 19), a.y + a.h / 2 - 8, 16, 16), pressed(a) ? Color(180, 180, 180) : WHITE); break;
        case PARTY_OK: bronze("buttmake", a.x + a.w / 2, a.y + a.h / 2, false, Rectf(0.5f, 0.5f, 63, 29), pressed(a)); break;
        case PARTY_CLASS: {
            static constexpr const char *icons[] = {"ic_knig", "", "", "ic_palad", "ic_arch", "", "ic_cler", "ic_druid", "ic_sorc"};
            const int type = std::to_underlying(classesToChoose()[button.value]) / 4;
            GraphicsImage *icon = assets->getImage_ColorKey(icons[std::clamp(type, 0, 8)]);
            if (button.active) r.box({a.x, a.y + 2, a.w, a.h - 3}, Color(170, 134, 54, 120));
            const float scale = std::min(0.8f, 34.0f / icon->height());
            const int w = icon->width() * scale, h = icon->height() * scale;
            r.picture(icon, Recti({}, icon->size()), {a.x + (a.w - w) / 2 + 2, a.y + 22 - h / 2 + 2, w, h}, Color(0, 0, 0, 120));
            r.picture(icon, Recti({}, icon->size()), {a.x + (a.w - w) / 2, a.y + 22 - h / 2, w, h}, WHITE);
            r.write(names(), button.label, a.x + a.w / 2, a.y + 42, button.active ? SIX_GOLD : WHITE, 1);
            break;
        }
        case PARTY_SKILL: plate(a, button.label, button.active); break;
        default: plate(a, button.label, button.active); break;
        }
    }

    void party(bool top) {
        GUIFont *font = &*assets->pFontCreate, *small = &*assets->pFontSmallnum;
        const int who = partyMember();
        Character &c = pParty->pCharacters[who];
        if (!top) {
            ground(false);
            if (partyPage == 0) {
                inset({16, 40, 112, 154}, GREEN); inset({138, 40, 166, 154}, GREEN);
                face(c.uCurrentFace, 72, 44, 66, 85);
                r.write(font, localization->className(c.classType), 72, 130, SIX_GOLD, 1);
                GraphicsImage *icon = assets->getImage_ColorKey(classIcon(c.classType));
                const int w = icon->width() * 3 / 5, h = icon->height() * 3 / 5;
                r.picture(icon, Recti({}, icon->size()), {33 - w / 2, 157 - h / 2, w, h}, WHITE);
                const std::string bonus(localization->str(LSTR_BONUS_1));
                r.write(font, fmt::format("{} {}", bonus.substr(0, bonus.find(' ')), CharacterCreation_GetUnspentAttributePointCount()), 87, 150, WHITE, 1); // Without the "Pts".
                const int values[] = {c.GetActualMight(), c.GetActualIntelligence(), c.GetActualPersonality(), c.GetActualEndurance(), c.GetActualAccuracy(), c.GetActualSpeed(), c.GetActualLuck()};
                for (int i = 0; i < 7; i++) {
                    const Attribute attribute = static_cast<Attribute>(i);
                    if (partyAttribute() == i) r.box({139, 42 + i * 22, 109, 20}, Color(170, 134, 54, 120));
                    r.write(small, localization->attributeName(attribute), 144, 45 + i * 22, c.GetStatColor(attribute));
                    r.write(small, fmt::format("{}", values[i]), 245, 45 + i * 22, c.GetStatColor(attribute), 2);
                }
            } else {
                inset({16, 38, 288, 60}, GREEN);
                const std::string has = fmt::format("{}: {}, {} + 2", localization->str(LSTR_SKILLS), partySkillName(c.GetSkillIdxByOrder(0)), partySkillName(c.GetSkillIdxByOrder(1)));
                r.write(names(), has, 160, 101, SIX_INK, 1);
            }
            for (const PartyButton &button : partyButtons()) partyButton(button);
            return;
        }
        std::string title, text;
        if (!partyError.empty()) text = partyError;
        else if (partyHintOf == PARTY_CLASS) { title = localization->className(c.classType); text = localization->classDescription(c.classType); }
        else if (partyHintOf == PARTY_SKILL) { if (const Skill skill = c.GetSkillIdxByOrder(partyHintValue + 4); skill != SKILL_INVALID) { title = localization->skillName(skill); text = localization->skillDescription(skill); } }
        else { const Attribute attribute = static_cast<Attribute>(partyAttribute()); title = localization->attributeName(attribute); text = localization->attributeDescription(attribute); }
        const Color ink = partyError.empty() ? WHITE : Color(255, 150, 130);
        ground(true, false);
        if (flow(small, text, 42, 168, 316, 12, ink, false) > 234) { // Too much for the space below the others.
            inset({6, 6, 388, 26}, GREEN); inset({6, 40, 388, 194}, GREEN);
            const bool emblem = partyHintOf == PARTY_CLASS;
            r.write(font, title, emblem ? 214 : 200, 10, SIX_GOLD, 1);
            if (emblem) { GraphicsImage *icon = assets->getImage_ColorKey(classIcon(c.classType)); const int h = 22, w = icon->width() * h / icon->height(); r.picture(icon, Recti({}, icon->size()), {204 - width(font, title) / 2 - w, 8, w, h}, WHITE); }
            int step = 14;
            while (step > 10 && flow(small, text, 16, 45, 368, step, ink, false) > 232) step--;
            flow(small, text, 16, 45, 368, step, ink);
            return;
        }
        for (int i = 0; i < 4; i++) {
            Character &one = pParty->pCharacters[i];
            const Recti a(6 + i * 98, 6, 94, 132);
            if (i == who) r.box({a.x - 2, a.y - 2, a.w + 4, a.h + 4}, Color(250, 224, 130));
            inset(a, GREEN);
            face(one.uCurrentFace, a.x + 47, 9, 63, 81);
            r.write(fitting(one.name, 88, {font, small}), one.name, a.x + 47, 94, i == who ? SIX_GOLD : WHITE, 1);
            r.write(font, localization->className(one.classType), a.x + 47, 114, SIX_GOLD, 1);
            if (i == who) r.outline({a.x - 1, a.y - 1, a.w + 2, a.h + 2}, Color(250, 224, 130));
        }
        inset({6, 146, 388, 88}, GREEN);
        const int frame = svcGetSystemTick() / (SYSCLOCK_ARM11 / 15) % 30 + 1; // The flames, each of them has 30 pictures.
        for (int i = 0; i < 2; i++) {
            const Recti a(i ? 364 : 14, 158, 22, 63);
            r.DrawQuad2D(assets->getIcon(fmt::format("f{}{}", i ? "r" : "l", frame)), Recti(i ? 10 : 3, i ? 16 : 15, 22, 63), a, WHITE);
            bevel(a, true, Color(20, 24, 22), Color(150, 146, 136));
        }
        r.write(font, title, 200, 149, SIX_GOLD, 1);
        flow(small, text, 46, title.empty() ? 160 : 168, 308, 12, ink);
    }

    // ---------------------------------------- All of them ----------------------------------------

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
        case LAYOUT_PARTY: if (ctrSegue) return false; r.onScreen(top ? r._top : r._bottom, true, [&] { party(top); }); return true;
        case LAYOUT_OPTIONS: if (top || pGUIWindow_CurrentMenu->eWindowType != WindowType::WINDOW_GameOptions) return false; options(); return true;
        default: return false;
        }
    }

    static std::vector<CtrPanelPart> parts(CtrPanelLayout layout) {
        std::vector<CtrPanelPart> result;
        auto touch = [&] { for (const Slab &slab : CtrRenderer::slabs()) { const Recti &c = slab.canvas; result.push_back({{c.x + c.w / 4, c.y + c.h / 4, std::max(1, c.w / 2), std::max(1, c.h / 2)}, slab.screen}); } };
        switch (layout) {
        case LAYOUT_STATS: { // The lines of the game, see `stat_string_coord`.
            static constexpr int left[] = {0x39, 0x4A, 0x5B, 0x6C, 0x7D, 0x8E, 0x9F}, right[] = {0x7E, 0x8F, 0xA0, 0xB1, 0xCA, 0xDD, 0xF0, 0x103, 0x116};
            result = sixTabParts();
            for (int i = 0; i < 7; i++) result.push_back({{0x1A, left[i] + 4, 0xDC, 10}, {6, 8 + i * 26, 164, 26}});
            for (int i = 0; i < 9; i++) result.push_back({{0x111, right[i] + 4, 0xBA, 10}, i < 4 ? Recti(180, 8 + i * 19, 134, 19) : Recti(180, 99 + (i - 4) * 18, 134, 18)});
            break;
        }
        case LAYOUT_SKILLS:
            result = sixTabParts();
            for (const SkillRow &row : skillRows()) if (row.skill != SKILL_INVALID) result.push_back({{row.canvas.x + 2, row.canvas.y + 2, row.canvas.w - 4, row.canvas.h - 4}, row.screen});
            break;
        case LAYOUT_INVENTORY:
            if (current_screen_type != SCREEN_CASTING) result = sixTabParts();
            else if (pBtn_ExitCancel) { const Recti &r = pBtn_ExitCancel->rect; result.push_back({{r.x + 8, r.y + 8, r.w - 16, r.h - 16}, {120, 200, 80, 40}}); }
            for (int i = 0; i < 4; i++) result.push_back({ctrPortrait(i), {6 + i * 53, 142, 50, 58}});
            result.push_back({Recti(inventoryGridOrigin(), Sizei(448, 288)), {6, 6, 14 * CELL, 9 * CELL}});
            result.push_back({{481, 8, 156, 342}, {224, 6, 90, 190}});
            if (ringscreenactive()) result.push_back({{475, 449, 20, 10}, {283, 164, 32, 32}}); // Back to the figure.
            break;
        case LAYOUT_AWARDS: case LAYOUT_QUICK:
            for (int i = 0; i < 4; i++) result.push_back({ctrPortrait(i), {13 + i * 74, layout == LAYOUT_AWARDS ? 20 : 14, 55, 74}});
            touch();
            if (layout == LAYOUT_AWARDS) for (const CtrPanelPart &tab : sixTabParts()) result.push_back(tab);
            break;
        case LAYOUT_CHEST: case LAYOUT_SHOP:
            for (int i = 0; i < 4; i++) result.push_back({ctrPortrait(i), {266, 2 + i * 58, 52, 57}});
            result.push_back({ctrGoodsArea(), GOODS});
            touch();
            break;
        case LAYOUT_PORTAL:
            result = towns();
            break;
        case LAYOUT_OPTIONS:
            if (pGUIWindow_CurrentMenu->eWindowType != WindowType::WINDOW_GameOptions) return {};
            for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) // The sliders themselves.
                if ((button->msg == UIMSG_ChangeSoundVolume || button->msg == UIMSG_ChangeMusicVolume || button->msg == UIMSG_ChangeVoiceVolume) && !button->msg_param)
                    result.push_back({{button->rect.x, button->rect.y, button->rect.w, button->rect.h}, {34, 28 + (button->msg == UIMSG_ChangeSoundVolume ? 0 : button->msg == UIMSG_ChangeMusicVolume ? 46 : 92), 160, 22}});
            touch();
            break;
        case LAYOUT_SAVES:
            if (!pGUIWindow_CurrentMenu) return {};
            {
                const GUIButton *bar = nullptr;
                for (const GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
                    const Recti &b = button->rect, inner(b.x + 2, b.y + 2, b.w - 4, b.h - 4);
                    if (button->msg == UIMSG_SelectLoadSlot && int(button->msg_param) < ROWS) result.push_back({inner, {16, 10 + int(button->msg_param) * SAVE_STEP, 262, SAVE_STEP}});
                    else if (button->msg == UIMSG_SaveLoadScroll) bar = button;
                    else if (button->msg == UIMSG_SaveLoadBtn) result.push_back({inner, {30, 184, 124, 50}});
                    else if (button->msg == UIMSG_Cancel) result.push_back({inner, {166, 184, 124, 50}});
                }
                if (bar) result.push_back({{bar->rect.x, bar->rect.y + 1, bar->rect.w, bar->rect.h - 2}, {281, 34, 32, 116}});
                for (const GUIButton *button : pGUIWindow_CurrentMenu->vButtons) if (button->msg == UIMSG_ArrowUp || button->msg == UIMSG_DownArrow) result.push_back({button->rect, {281, button->msg == UIMSG_ArrowUp ? 4 : 150, 32, 30}});
            }
            break;
        case LAYOUT_BOOKS: case LAYOUT_REST: case LAYOUT_BEACON: touch(); break;
        default: break;
        }
        return result;
    }
};
