// Item Spawner for HITMAN World of Assassination
// The menu itself (Dear ImGui). No game or SDK code in here.
//
// License: GPL-3.0-or-later
#pragma once

#include <string>
#include <vector>

#include "imgui.h"

#include "SpawnerCore.h"

namespace Spawner {
    // Text used for the little icons. The game build passes icon-font glyphs,
    // the test build passes plain characters.
    struct UiIcons {
        const char* Star = "*";
        const char* StarEmpty = "+";
        const char* Search = "";
        const char* Clear = "x";
        const char* Folder = "";
    };

    struct UiFonts {
        ImFont* Title = nullptr; // window title, may be null
        ImFont* Body = nullptr;  // everything else, may be null
    };

    struct UiState {
        char Search[128] = "";
        int View = 1;             // 0 = favorites, 1 = all items, 2 = a category
        std::string ViewCategory; // name of the selected category (View == 2)
        std::string ViewSub;      // name of the selected sub category, "" = whole category
        int Count = 1;
        bool DropInWorld = false;
        std::string Status;
        bool StatusIsError = false;
        double StatusUntil = 0.0;

        // Cached list of the items currently shown.
        std::vector<int> Shown;
        std::string ShownKey;
    };

    // What the user asked for this frame.
    struct UiResult {
        int SpawnItem = -1; // index into Catalog::Items, -1 = nothing
        int Count = 1;
        bool DropInWorld = false;
        bool FavoritesChanged = false;
    };

    // Purple and black look. Call PushTheme before ImGui::Begin and PopTheme after ImGui::End.
    void PushTheme();
    void PopTheme();

    void SetStatus(UiState& p_State, const std::string& p_Text, bool p_IsError);

    // Draws the whole Item Spawner window. p_EmptyMessage is shown instead of the
    // item list while the catalog has no items (for example on the main menu).
    void DrawWindow(
        Catalog& p_Catalog, UiState& p_State, const UiIcons& p_Icons, const UiFonts& p_Fonts,
        bool* p_Open, const char* p_EmptyMessage, UiResult& p_Result
    );
}
