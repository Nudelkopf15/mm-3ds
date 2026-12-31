#pragma once

#include <vector>
#include <unordered_map>

#include "Engine/Data/AutonoteEnums.h"

#include "GUI/UI/UIBooks.h"

struct GUIWindow_AutonotesBook : public GUIWindow_Book {
    GUIWindow_AutonotesBook();
    virtual ~GUIWindow_AutonotesBook() {}

    virtual void Update() override;
    [[nodiscard]] bool canTurnPage(bool forward) const override { return forward ? _startingNotesIdx + _currentPageNotes < int(_activeNotesIdx.size()) : _startingNotesIdx > 0; }

 protected:
    void recalculateCurrentNotesTypePages();

 private:
    int _startingNotesIdx = 0;
    int _currentPage = 0;
    int _currentPageNotes = 0;
    std::vector<int> _activeNotesIdx;
    std::unordered_map<int, int> _notesPerPage;
};

extern AutonoteType autonoteBookDisplayType;
