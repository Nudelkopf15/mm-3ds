#include "AwardTable.h"

#include <array>
#include <string>

#include "Library/Serialization/Serialization.h"

#include "Utility/GameVariant.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

IndexedArray<AwardData, AWARD_FIRST, AWARD_LAST> pAwards;

void initializeAwards(const Blob &awards) {
    // awards.txt table structure: index | text (localized) | priority.
    for (std::string_view line : split(awards.str()).by("\r\n").drop(1).skip("")) {
        std::array<std::string_view, 3> chunks = split(line).by('\t');
        if (isMm6() ? chunks[1].empty() : chunks[2].empty()) // The last column of MM6 only has notes.
            continue; // Truncated lines with just the index exist in the file.

        AwardId awardId = static_cast<AwardId>(fromString<int>(chunks[0]));
        pAwards[awardId].pText = unquote(chunks[1]);
        pAwards[awardId].uPriority = isMm6() ? 0 : fromString<int>(chunks[2]);
    }
}
