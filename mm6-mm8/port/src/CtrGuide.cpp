#include "CtrGuide.h"
#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#include "CtrPanel.h"
#include "CtrDisk.h"
#include "CtrRenderer.h"
#include "CtrSprites.h"
#include "CtrTexture.h"
#include "Utility/GameVariant.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Party.h"
#include "Media/Audio/AudioPlayer.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"

CtrOptions ctrOptions;
#define OPTIONS_FILE ctrPath("options3ds.txt")

void CtrOptions::load() {
    if (FILE *f = fopen(OPTIONS_FILE, "r")) {
        char name[32]; int value;
        while (fscanf(f, "%31s %d", name, &value) == 2) {
            if (!strcmp(name, "gyro")) gyro = value;
            if (!strcmp(name, "gyro_speed")) gyroSpeed = std::clamp(value, 0, 3);
            if (!strcmp(name, "gyro_reverse_x")) reverseX = value;
            if (!strcmp(name, "gyro_reverse_y")) reverseY = value;
        }
        fclose(f);
    }
}

void CtrOptions::save() const {
    if (FILE *f = fopen(OPTIONS_FILE, "w")) {
        fprintf(f, "gyro %d\ngyro_speed %d\ngyro_reverse_x %d\ngyro_reverse_y %d\n", gyro, gyroSpeed, reverseX, reverseY);
        fclose(f);
    }
}

static int current = 0; // Page, or 0 if it's closed.

bool ctrGuide::isOpen() { return current; }
int ctrGuide::page() { return current; }
bool ctrNoGuide = false; // While testing.
void ctrGuide::open(int page) { if (ctrNoGuide) return; current = page; }
void ctrGuide::close() { current = 0; }

bool ctrGuide::isOffered() {
    if (!engine || pGameLoadingUI_ProgressBar && pGameLoadingUI_ProgressBar->IsActive()) return false;
    if (dynamic_cast<CtrRenderer *>(render) && !static_cast<CtrRenderer *>(render)->topArea.isEmpty()) return false; // A movie.
    return CtrPanel::layout() == LAYOUT_OPTIONS && pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType != WindowType::WINDOW_GameMenu && pGUIWindow_CurrentMenu->eWindowType != WindowType::WINDOW_KeyMappingOptions && pGUIWindow_CurrentMenu->eWindowType != WindowType::WINDOW_VideoOptions;
}

Recti ctrGuide::chapterButton(int chapter) { return {16 + chapter % 2 * 149, 8 + chapter / 2 * 30, 139, 26}; }
Recti ctrGuide::optionButton(int row) { return {214, 14 + row * 34, 82, 28}; }

std::string ctrGuide::optionValue(int row) {
    static constexpr const char *speeds[] = {"Slow", "Normal", "Fast", "Fastest"};
    switch (row) {
    case 0: return ctrOptions.gyro ? "On" : "Off";
    case 1: return speeds[ctrOptions.gyroSpeed];
    case 2: return ctrOptions.reverseX ? "On" : "Off";
    case 3: return ctrOptions.reverseY ? "On" : "Off";
    default: return CtrRenderer::overlayVisible ? "On" : "Off";
    }
}

static void change(int row) {
    switch (row) {
    case 0: ctrOptions.gyro = !ctrOptions.gyro; break;
    case 1: ctrOptions.gyroSpeed = (ctrOptions.gyroSpeed + 1) % 4; break;
    case 2: ctrOptions.reverseX = !ctrOptions.reverseX; break;
    case 3: ctrOptions.reverseY = !ctrOptions.reverseY; break;
    default: CtrRenderer::overlayVisible = !CtrRenderer::overlayVisible; break;
    }
    ctrOptions.save();
}

int ctrGuide::row = 0;
Recti ctrGuide::optionsExit() { return {218, 192, 80, 44}; }

void ctrGuide::input(unsigned down, unsigned) {
    const int before = current;
    static int chapter = 1; // The last one that was open.
    if (down & KEY_TOUCH) {
        touchPosition touch;
        hidTouchRead(&touch);
        const Pointi at(touch.px, touch.py);
        if (current == PAGES && BACK.contains(at)) current = chapter;
        else if ((current == PAGES ? optionsExit() : EXIT).contains(at)) current = 0;
        else if (current != PAGES && PREVIOUS.contains(at)) current = std::max(1, current - 1);
        else if (current != PAGES && NEXT.contains(at)) current = std::min(CHAPTERS, current + 1);
        else if (current != PAGES && SETTINGS.contains(at)) current = PAGES;
        else if (current == PAGES) { for (int i = 0; i < OPTIONS; i++) if (Recti(0, optionButton(i).y, 320, optionButton(i).h).contains(at)) { row = i; change(i); } }
        else for (int i = 0; i < CHAPTERS; i++) if (chapterButton(i).contains(at)) current = i + 1;
    }
    if (current == PAGES && before == PAGES) { // The options.
        if (down & KEY_DOWN) row = (row + 1) % OPTIONS;
        if (down & KEY_UP) row = (row + OPTIONS - 1) % OPTIONS;
        if (down & KEY_A) change(row);
    } else if (current) {
        if (down & KEY_DOWN) current = current + 2 > CHAPTERS ? PAGES : current + 2;
        if (down & KEY_UP) current = std::max(1, current - 2);
    }
    if (current && current != PAGES && down & (KEY_RIGHT | KEY_R)) current = std::min(CHAPTERS, current + 1);
    if (current && current != PAGES && down & (KEY_LEFT | KEY_L)) current = std::max(1, current - 1);
    if (down & KEY_START) current = 0;
    if (down & KEY_B) current = before == PAGES ? chapter : 0; // One step at a time.
    if (current && current != PAGES) chapter = current;
    if (current != before && pAudioPlayer) pAudioPlayer->playUISound(current ? SOUND_TurnPage1 : SOUND_closebook);
}

void ctrGyroLook(float seconds) {
    static bool running = false;
    static float biasX = 0, biasY = 0, restX = 0, restY = 0;
    static int still = 0;
    if (ctrOptions.gyro != running) {
        if (ctrOptions.gyro ? R_FAILED(HIDUSER_EnableGyroscope()) : R_FAILED(HIDUSER_DisableGyroscope())) return;
        running = ctrOptions.gyro;
        still = 0;
    }
    if (!running || current || !pParty || current_screen_type != SCREEN_GAME || CtrPanel::layout() == LAYOUT_NONE || CtrPanel::pointerVisible()) return;
    angularRate rate;
    hidGyroRead(&rate);
    // Every sensor reports some movement even when it lies still. Learn that offset whenever the values hardly change.
    static float lastX = 0, lastY = 0;
    float yaw = rate.z, pitch = rate.x;
    bool quiet = std::abs(yaw - lastX) < 12 && std::abs(pitch - lastY) < 12 && std::abs(yaw) < 120 && std::abs(pitch) < 120;
    lastX = yaw; lastY = pitch;
    still = quiet ? still + 1 : 0;
    if (still > 20) { biasX += (yaw - biasX) * 0.05f; biasY += (pitch - biasY) * 0.05f; }
    static constexpr float RAW_PER_DEGREE = 14.375f, speeds[] = {0.8f, 1.4f, 2.2f, 3.2f};
    auto turn = [&](float raw) { // In game units, 2048 for a full turn.
        float degrees = raw / RAW_PER_DEGREE, size = std::max(0.0f, std::abs(degrees) - 1.5f);
        return std::copysign(size, degrees) * speeds[ctrOptions.gyroSpeed] * std::min(seconds, 0.1f) * (2048 / 360.0f);
    };
    restX += turn(yaw - biasX) * (ctrOptions.reverseX ? -1 : 1);
    restY += turn(pitch - biasY) * (ctrOptions.reverseY ? -1 : 1);
    int x = int(restX), y = int(restY);
    restX -= x; restY -= y;
    if (x) pParty->_viewYaw = (pParty->_viewYaw + x + 2048) & 2047;
    if (y) pParty->_viewPitch = std::clamp(int(pParty->_viewPitch) + y, -256, 256);
}
