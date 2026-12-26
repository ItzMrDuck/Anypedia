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
        const char* Fun = "";
    };

    struct UiFonts {
        ImFont* Title = nullptr; // window title, may be null
        ImFont* Body = nullptr;  // everything else, may be null
    };

    // How the game records a Fun Pistol kill. The game build maps these to the engine's damage types.
    inline constexpr const char* c_KillStyles[] = {
        "Normal", "Lethal poison", "Electric shock", "Fire", "Drowning", "Falling object"
    };
    inline constexpr int c_KillStyleCount = 6;

    // Everything the Fun Pistol does. Saved between game sessions.
    struct FunConfig {
        bool Enabled = false;

        std::string BodyId;   // the gun that is the Fun Pistol
        std::string BodyName;

        // on the person the shot hits
        bool Kill = false;
        int KillStyle = 0;
        bool Launch = false;
        float LaunchPower = 25.0f;
        bool Revive = false;

        // where the shot lands
        bool SpawnItem = false;
        std::string AmmoId;   // the item it fires
        std::string AmmoName;
        int SpawnCount = 1;
        bool Teleport = false;

        // the gun itself
        bool NoReload = true;
        bool RapidFire = false;
        bool PerfectAim = false;
    };

    struct UiState {
        int Tab = 0;       // 0 = items, 1 = Fun Pistol
        int ForceTab = -1; // switch to this tab on the next frame, -1 = leave it to the user
        int Pick = 0;      // 0 = clicking an item spawns it, 1 = picks the Fun Pistol gun, 2 = picks what it fires

        // Fun Pistol helpers, worked out again whenever the item list changes.
        int FunGeneration = -1;
        int SedativeGun = -1;
        int EmeticGun = -1;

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
        bool FunChanged = false;     // a Fun Pistol setting changed
        bool GiveFunPistol = false;  // the "Give it to me" button was clicked
    };

    // Purple and black look. Call PushTheme before ImGui::Begin and PopTheme after ImGui::End.
    void PushTheme();
    void PopTheme();

    void SetStatus(UiState& p_State, const std::string& p_Text, bool p_IsError);

    // Draws the whole Item Spawner window. p_EmptyMessage is shown instead of the
    // item list while the catalog has no items (for example on the main menu).
    void DrawWindow(
        Catalog& p_Catalog, UiState& p_State, FunConfig& p_Fun, const UiIcons& p_Icons, const UiFonts& p_Fonts,
        bool* p_Open, const char* p_EmptyMessage, UiResult& p_Result
    );
}
