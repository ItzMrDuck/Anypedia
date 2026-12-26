// License: GPL-3.0-or-later
#include "SpawnerUI.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

// The test build records where things were drawn so it can click on them.
#ifdef SPAWNER_TESTING
namespace Spawner { void TestProbe(const std::string& p_Tag); }
#define SPAWNER_PROBE(tag) ::Spawner::TestProbe(tag)
#else
#define SPAWNER_PROBE(tag) ((void) 0)
#endif

namespace Spawner {
    namespace {
        int g_ThemeColors = 0;
        int g_ThemeVars = 0;

        const ImVec4 c_Gold = ImVec4(1.00f, 0.80f, 0.25f, 1.00f);
        const ImVec4 c_Dim = ImVec4(0.60f, 0.54f, 0.72f, 1.00f);
        const ImVec4 c_Bright = ImVec4(0.80f, 0.62f, 1.00f, 1.00f);
        const ImVec4 c_Error = ImVec4(1.00f, 0.45f, 0.50f, 1.00f);
        const ImVec4 c_Good = ImVec4(0.62f, 0.95f, 0.66f, 1.00f);

        void Color(ImGuiCol p_Index, float r, float g, float b, float a = 1.0f) {
            ImGui::PushStyleColor(p_Index, ImVec4(r, g, b, a));
            ++g_ThemeColors;
        }

        void Var(ImGuiStyleVar p_Index, float p_Value) {
            ImGui::PushStyleVar(p_Index, p_Value);
            ++g_ThemeVars;
        }

        void Var(ImGuiStyleVar p_Index, const ImVec2& p_Value) {
            ImGui::PushStyleVar(p_Index, p_Value);
            ++g_ThemeVars;
        }

        const Category* FindCategory(const Catalog& p_Catalog, const std::string& p_Name) {
            for (const Category& s_Category : p_Catalog.Categories) {
                if (s_Category.Name == p_Name) return &s_Category;
            }

            return nullptr;
        }

        const SubCategory* FindSub(const Category& p_Category, const std::string& p_Name) {
            for (const SubCategory& s_Sub : p_Category.Subs) {
                if (s_Sub.Name == p_Name) return &s_Sub;
            }

            return nullptr;
        }

        // Works out which items to show for the current search text / selection.
        void RefreshShown(const Catalog& p_Catalog, UiState& p_State) {
            const std::string s_Query = ToLower(p_State.Search);
            const bool s_Searching = s_Query.find_first_not_of(' ') != std::string::npos;

            char s_Prefix[64];
            std::snprintf(s_Prefix, sizeof(s_Prefix), "%d|%d|", p_Catalog.Generation, p_State.View);

            std::string s_Key = s_Prefix;
            s_Key += p_State.ViewCategory + "|" + p_State.ViewSub + "|" + s_Query;

            if (s_Key == p_State.ShownKey) return;

            p_State.ShownKey = s_Key;
            p_State.Shown.clear();

            if (s_Searching) {
                // The search box always looks through every item.
                for (int i = 0; i < static_cast<int>(p_Catalog.Items.size()); ++i) {
                    if (MatchesQuery(p_Catalog.Items[i].Search, s_Query)) p_State.Shown.push_back(i);
                }

                return;
            }

            if (p_State.View == 0) {
                p_State.Shown = p_Catalog.Favorites;
                return;
            }

            if (p_State.View == 2) {
                if (const Category* s_Category = FindCategory(p_Catalog, p_State.ViewCategory)) {
                    const SubCategory* s_Sub = p_State.ViewSub.empty()
                        ? nullptr
                        : FindSub(*s_Category, p_State.ViewSub);

                    p_State.Shown = s_Sub ? s_Sub->Items : s_Category->Items;
                    return;
                }

                // The category no longer exists (new level with other items): show everything.
                p_State.View = 1;
                p_State.ViewCategory.clear();
                p_State.ViewSub.clear();
            }

            p_State.Shown.resize(p_Catalog.Items.size());
            for (int i = 0; i < static_cast<int>(p_State.Shown.size()); ++i) p_State.Shown[i] = i;
        }

        void DrawSidebar(const Catalog& p_Catalog, UiState& p_State, const UiIcons& p_Icons, bool p_Searching) {
            // While searching, the results come from everywhere, so nothing on the left is highlighted.
            const int s_View = p_Searching ? -1 : p_State.View;

            char s_Label[256];

            std::snprintf(
                s_Label, sizeof(s_Label), "%s Favorites (%d)###favorites", p_Icons.Star,
                static_cast<int>(p_Catalog.Favorites.size())
            );

            ImGui::PushStyleColor(ImGuiCol_Text, c_Gold);
            const bool s_FavoritesClicked = ImGui::Selectable(s_Label, s_View == 0);
            SPAWNER_PROBE("favorites");
            ImGui::PopStyleColor();

            if (s_FavoritesClicked) {
                p_State.View = 0;
                p_State.ViewCategory.clear();
                p_State.ViewSub.clear();
                p_State.Search[0] = '\0';
            }

            std::snprintf(
                s_Label, sizeof(s_Label), "All items (%d)###all", static_cast<int>(p_Catalog.Items.size())
            );

            const bool s_AllClicked = ImGui::Selectable(s_Label, s_View == 1);
            SPAWNER_PROBE("all");

            if (s_AllClicked) {
                p_State.View = 1;
                p_State.ViewCategory.clear();
                p_State.ViewSub.clear();
                p_State.Search[0] = '\0';
            }

            ImGui::Spacing();
            ImGui::TextColored(c_Dim, "CATEGORIES");
            ImGui::Separator();

            for (const Category& s_Category : p_Catalog.Categories) {
                const bool s_IsCurrent = s_View == 2 && p_State.ViewCategory == s_Category.Name;
                const bool s_HasSubs = s_Category.Subs.size() > 1;

                ImGuiTreeNodeFlags s_Flags = ImGuiTreeNodeFlags_SpanAvailWidth;

                if (!s_HasSubs) s_Flags |= ImGuiTreeNodeFlags_Leaf;
                if (s_IsCurrent && p_State.ViewSub.empty()) s_Flags |= ImGuiTreeNodeFlags_Selected;

                // Only the selected category is unfolded, so the list stays short.
                ImGui::SetNextItemOpen(s_IsCurrent && s_HasSubs, ImGuiCond_Always);

                ImGui::PushID(s_Category.Name.c_str());

                const bool s_Open = ImGui::TreeNodeEx(
                    "##category", s_Flags, "%s (%d)", s_Category.Name.c_str(),
                    static_cast<int>(s_Category.Items.size())
                );

                SPAWNER_PROBE("cat:" + s_Category.Name);

                if (ImGui::IsItemClicked()) {
                    p_State.View = 2;
                    p_State.ViewCategory = s_Category.Name;
                    p_State.ViewSub.clear();
                    p_State.Search[0] = '\0';
                }

                if (s_Open) {
                    if (s_HasSubs && s_IsCurrent) {
                        for (const SubCategory& s_Sub : s_Category.Subs) {
                            std::snprintf(
                                s_Label, sizeof(s_Label), "%s (%d)###sub_%s", s_Sub.Name.c_str(),
                                static_cast<int>(s_Sub.Items.size()), s_Sub.Name.c_str()
                            );

                            const bool s_SubClicked = ImGui::Selectable(s_Label, p_State.ViewSub == s_Sub.Name);
                            SPAWNER_PROBE("sub:" + s_Sub.Name);

                            if (s_SubClicked) {
                                p_State.View = 2;
                                p_State.ViewCategory = s_Category.Name;
                                p_State.ViewSub = s_Sub.Name;
                                p_State.Search[0] = '\0';
                            }
                        }
                    }

                    ImGui::TreePop();
                }

                ImGui::PopID();
            }
        }

        void DrawItemList(
            Catalog& p_Catalog, UiState& p_State, const UiIcons& p_Icons, bool p_Searching, UiResult& p_Result
        ) {
            const ImGuiTableFlags s_TableFlags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX;

            if (!ImGui::BeginTable("##items", 3, s_TableFlags)) return;

            const float s_StarWidth = ImGui::GetFrameHeight() + 4.0f;

            ImGui::TableSetupColumn("##star", ImGuiTableColumnFlags_WidthFixed, s_StarWidth);
            ImGui::TableSetupColumn("##name", ImGuiTableColumnFlags_WidthStretch, 0.68f);
            ImGui::TableSetupColumn("##kind", ImGuiTableColumnFlags_WidthStretch, 0.32f);

            int s_ToggleFavorite = -1;

            ImGuiListClipper s_Clipper;
            s_Clipper.Begin(static_cast<int>(p_State.Shown.size()));

            while (s_Clipper.Step()) {
                for (int s_Row = s_Clipper.DisplayStart; s_Row < s_Clipper.DisplayEnd; ++s_Row) {
                    const int s_Index = p_State.Shown[s_Row];

                    if (s_Index < 0 || s_Index >= static_cast<int>(p_Catalog.Items.size())) continue;

                    const Item& s_Item = p_Catalog.Items[s_Index];

                    ImGui::PushID(s_Index);
                    ImGui::TableNextRow();

                    // Star: add to / remove from favorites.
                    ImGui::TableSetColumnIndex(0);
                    ImGui::PushStyleColor(ImGuiCol_Text, s_Item.Favorite ? c_Gold : c_Dim);
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));

                    if (ImGui::SmallButton(s_Item.Favorite ? p_Icons.Star : p_Icons.StarEmpty)) {
                        s_ToggleFavorite = s_Index;
                    }

                    SPAWNER_PROBE("star:" + std::to_string(s_Row));

                    ImGui::PopStyleColor(2);

                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", s_Item.Favorite ? "Remove from favorites" : "Add to favorites");
                    }

                    // Name: click to spawn.
                    ImGui::TableSetColumnIndex(1);

                    if (ImGui::Selectable(s_Item.Name.c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) {
                        p_Result.SpawnItem = s_Index;
                        p_Result.Count = p_State.Count;
                        p_Result.DropInWorld = p_State.DropInWorld;
                    }

                    SPAWNER_PROBE("row:" + std::to_string(s_Row));

                    if (ImGui::IsItemHovered()) {
                        const Category& s_Category = p_Catalog.Categories[s_Item.Category];

                        ImGui::BeginTooltip();
                        ImGui::TextUnformatted(s_Item.Name.c_str());
                        ImGui::TextColored(
                            c_Bright, "%s  >  %s", s_Category.Name.c_str(), s_Category.Subs[s_Item.Sub].Name.c_str()
                        );
                        ImGui::TextColored(c_Dim, "Click to spawn");
                        ImGui::EndTooltip();
                    }

                    // Where it belongs.
                    ImGui::TableSetColumnIndex(2);

                    const Category& s_Category = p_Catalog.Categories[s_Item.Category];
                    const bool s_ShowCategory = p_Searching || p_State.View != 2;

                    ImGui::PushStyleColor(ImGuiCol_Text, c_Dim);
                    ImGui::TextUnformatted(
                        s_ShowCategory ? s_Category.Name.c_str() : s_Category.Subs[s_Item.Sub].Name.c_str()
                    );
                    ImGui::PopStyleColor();

                    ImGui::PopID();
                }
            }

            ImGui::EndTable();

            if (s_ToggleFavorite >= 0) {
                p_Catalog.SetFavorite(s_ToggleFavorite, !p_Catalog.Items[s_ToggleFavorite].Favorite);
                p_Result.FavoritesChanged = true;
            }
        }
    }

    void PushTheme() {
        g_ThemeColors = 0;
        g_ThemeVars = 0;

        Color(ImGuiCol_Text, 0.94f, 0.91f, 0.99f);
        Color(ImGuiCol_TextDisabled, 0.56f, 0.50f, 0.68f);
        Color(ImGuiCol_WindowBg, 0.045f, 0.035f, 0.075f, 0.97f);
        Color(ImGuiCol_ChildBg, 0.075f, 0.055f, 0.120f, 1.00f);
        Color(ImGuiCol_PopupBg, 0.065f, 0.045f, 0.110f, 0.98f);
        Color(ImGuiCol_Border, 0.48f, 0.27f, 0.80f, 0.65f);
        Color(ImGuiCol_BorderShadow, 0.00f, 0.00f, 0.00f, 0.00f);
        Color(ImGuiCol_FrameBg, 0.13f, 0.09f, 0.21f);
        Color(ImGuiCol_FrameBgHovered, 0.23f, 0.14f, 0.39f);
        Color(ImGuiCol_FrameBgActive, 0.32f, 0.18f, 0.54f);
        Color(ImGuiCol_TitleBg, 0.09f, 0.06f, 0.16f);
        Color(ImGuiCol_TitleBgActive, 0.29f, 0.13f, 0.52f);
        Color(ImGuiCol_TitleBgCollapsed, 0.09f, 0.06f, 0.16f, 0.90f);
        Color(ImGuiCol_ScrollbarBg, 0.04f, 0.03f, 0.07f, 0.60f);
        Color(ImGuiCol_ScrollbarGrab, 0.33f, 0.17f, 0.58f);
        Color(ImGuiCol_ScrollbarGrabHovered, 0.45f, 0.25f, 0.76f);
        Color(ImGuiCol_ScrollbarGrabActive, 0.56f, 0.33f, 0.90f);
        Color(ImGuiCol_CheckMark, 0.78f, 0.56f, 1.00f);
        Color(ImGuiCol_SliderGrab, 0.50f, 0.28f, 0.84f);
        Color(ImGuiCol_SliderGrabActive, 0.62f, 0.38f, 0.96f);
        Color(ImGuiCol_Button, 0.33f, 0.17f, 0.58f);
        Color(ImGuiCol_ButtonHovered, 0.45f, 0.25f, 0.76f);
        Color(ImGuiCol_ButtonActive, 0.56f, 0.33f, 0.90f);
        Color(ImGuiCol_Header, 0.36f, 0.18f, 0.63f, 0.90f);
        Color(ImGuiCol_HeaderHovered, 0.45f, 0.25f, 0.76f, 0.75f);
        Color(ImGuiCol_HeaderActive, 0.56f, 0.33f, 0.90f);
        Color(ImGuiCol_Separator, 0.40f, 0.22f, 0.68f, 0.60f);
        Color(ImGuiCol_SeparatorHovered, 0.52f, 0.30f, 0.84f, 0.80f);
        Color(ImGuiCol_SeparatorActive, 0.62f, 0.38f, 0.96f);
        Color(ImGuiCol_ResizeGrip, 0.40f, 0.22f, 0.68f, 0.45f);
        Color(ImGuiCol_ResizeGripHovered, 0.52f, 0.30f, 0.84f, 0.80f);
        Color(ImGuiCol_ResizeGripActive, 0.62f, 0.38f, 0.96f);
        Color(ImGuiCol_TableRowBg, 0.00f, 0.00f, 0.00f, 0.00f);
        Color(ImGuiCol_TableRowBgAlt, 0.16f, 0.10f, 0.27f, 0.35f);
        Color(ImGuiCol_TableBorderLight, 0.30f, 0.18f, 0.50f, 0.50f);
        Color(ImGuiCol_TableBorderStrong, 0.40f, 0.22f, 0.68f, 0.70f);
        Color(ImGuiCol_TextSelectedBg, 0.50f, 0.28f, 0.84f, 0.55f);

        Var(ImGuiStyleVar_WindowRounding, 8.0f);
        Var(ImGuiStyleVar_ChildRounding, 6.0f);
        Var(ImGuiStyleVar_FrameRounding, 5.0f);
        Var(ImGuiStyleVar_PopupRounding, 6.0f);
        Var(ImGuiStyleVar_ScrollbarRounding, 6.0f);
        Var(ImGuiStyleVar_GrabRounding, 4.0f);
        Var(ImGuiStyleVar_WindowBorderSize, 1.0f);
        Var(ImGuiStyleVar_ChildBorderSize, 1.0f);
        Var(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 12.0f));
        Var(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 6.0f));
    }

    void PopTheme() {
        ImGui::PopStyleVar(g_ThemeVars);
        ImGui::PopStyleColor(g_ThemeColors);

        g_ThemeColors = 0;
        g_ThemeVars = 0;
    }

    void SetStatus(UiState& p_State, const std::string& p_Text, bool p_IsError) {
        p_State.Status = p_Text;
        p_State.StatusIsError = p_IsError;
        p_State.StatusUntil = ImGui::GetTime() + 6.0;
    }

    void DrawWindow(
        Catalog& p_Catalog, UiState& p_State, const UiIcons& p_Icons, const UiFonts& p_Fonts,
        bool* p_Open, const char* p_EmptyMessage, UiResult& p_Result
    ) {
        // The SDK scales its font with the screen resolution, so sizes are measured in font heights.
        const float s_Em = ImGui::GetFontSize();

        const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
        const ImVec2 s_Size(
            std::min(s_Em * 58.0f, s_Viewport->WorkSize.x * 0.9f), std::min(s_Em * 38.0f, s_Viewport->WorkSize.y * 0.8f)
        );

        // First time: in the middle of the screen, a little below the SDK's bar at the top.
        ImGui::SetNextWindowPos(
            ImVec2(
                s_Viewport->WorkPos.x + (s_Viewport->WorkSize.x - s_Size.x) * 0.5f,
                s_Viewport->WorkPos.y + (s_Viewport->WorkSize.y - s_Size.y) * 0.55f
            ),
            ImGuiCond_FirstUseEver
        );
        ImGui::SetNextWindowSize(s_Size, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints(ImVec2(s_Em * 36.0f, s_Em * 20.0f), ImVec2(16384.0f, 16384.0f));

        if (p_Fonts.Title) ImGui::PushFont(p_Fonts.Title);
        const bool s_Visible = ImGui::Begin("ITEM SPAWNER###ItemSpawnerWindow", p_Open, ImGuiWindowFlags_NoCollapse);
        if (p_Fonts.Body) ImGui::PushFont(p_Fonts.Body);

        if (s_Visible) {
            const ImGuiStyle& s_Style = ImGui::GetStyle();

            // ---- top row: search, amount, where to put it
            const float s_ClearWidth = ImGui::CalcTextSize(p_Icons.Clear).x + s_Style.FramePadding.x * 2.0f;
            const float s_AmountWidth = ImGui::GetFrameHeight() * 4.5f;
            const float s_RightWidth = ImGui::CalcTextSize("Amount").x + s_AmountWidth +
                ImGui::CalcTextSize("Give to me").x + ImGui::CalcTextSize("Drop at my feet").x +
                ImGui::GetFrameHeight() * 2.0f + s_Style.ItemSpacing.x * 6.0f + s_Style.ItemInnerSpacing.x * 2.0f;

            float s_SearchWidth = ImGui::GetContentRegionAvail().x - s_RightWidth - s_ClearWidth -
                s_Style.ItemSpacing.x;
            if (s_SearchWidth < s_Em * 9.0f) s_SearchWidth = s_Em * 9.0f;

            char s_Hint[96];
            std::snprintf(s_Hint, sizeof(s_Hint), "%s Search all items...", p_Icons.Search);

            ImGui::SetNextItemWidth(s_SearchWidth);
            ImGui::InputTextWithHint("##search", s_Hint, p_State.Search, sizeof(p_State.Search));
            SPAWNER_PROBE("search");

            ImGui::SameLine();

            if (ImGui::Button(p_Icons.Clear)) {
                p_State.Search[0] = '\0';
            }

            SPAWNER_PROBE("clear");

            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clear the search");

            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Amount");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(s_AmountWidth);
            ImGui::InputInt("##amount", &p_State.Count);
            p_State.Count = std::clamp(p_State.Count, 1, 20);

            ImGui::SameLine();

            if (ImGui::RadioButton("Give to me", !p_State.DropInWorld)) p_State.DropInWorld = false;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Puts the item straight into your inventory");

            ImGui::SameLine();

            if (ImGui::RadioButton("Drop at my feet", p_State.DropInWorld)) p_State.DropInWorld = true;
            SPAWNER_PROBE("drop");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Spawns the item in the world where you stand");

            ImGui::Spacing();

            const float s_FooterHeight = ImGui::GetTextLineHeightWithSpacing() + s_Style.ItemSpacing.y;
            const float s_BodyHeight = std::max(ImGui::GetContentRegionAvail().y - s_FooterHeight, s_Em * 5.0f);

            if (p_Catalog.Empty()) {
                // ---- nothing to show yet
                ImGui::BeginChild("##empty", ImVec2(0.0f, s_BodyHeight), ImGuiChildFlags_Borders);
                ImGui::Spacing();
                ImGui::TextWrapped("%s", p_EmptyMessage ? p_EmptyMessage : "No items loaded yet.");
                ImGui::EndChild();
            }
            else {
                RefreshShown(p_Catalog, p_State);

                const bool s_Searching = std::strspn(p_State.Search, " ") != std::strlen(p_State.Search);
                const float s_SidebarWidth = std::clamp(
                    ImGui::GetContentRegionAvail().x * 0.30f, s_Em * 12.0f, s_Em * 19.0f
                );

                // ---- left: favorites, all items, categories and sub categories
                ImGui::BeginChild("##sidebar", ImVec2(s_SidebarWidth, s_BodyHeight), ImGuiChildFlags_Borders);
                DrawSidebar(p_Catalog, p_State, p_Icons, s_Searching);
                ImGui::EndChild();

                ImGui::SameLine();

                // ---- right: the items
                ImGui::BeginChild("##list", ImVec2(0.0f, s_BodyHeight), ImGuiChildFlags_Borders);

                // The sidebar may have changed the selection this frame.
                RefreshShown(p_Catalog, p_State);

                if (s_Searching) {
                    ImGui::TextColored(
                        c_Bright, "Search results for \"%s\" (%d)", p_State.Search,
                        static_cast<int>(p_State.Shown.size())
                    );
                }
                else if (p_State.View == 0) {
                    ImGui::TextColored(c_Gold, "%s Favorites", p_Icons.Star);
                }
                else if (p_State.View == 2) {
                    if (p_State.ViewSub.empty()) {
                        ImGui::TextColored(c_Bright, "%s", p_State.ViewCategory.c_str());
                    }
                    else {
                        ImGui::TextColored(
                            c_Bright, "%s  >  %s", p_State.ViewCategory.c_str(), p_State.ViewSub.c_str()
                        );
                    }
                }
                else {
                    ImGui::TextColored(c_Bright, "All items");
                }

                ImGui::Separator();

                if (p_State.Shown.empty()) {
                    ImGui::Spacing();

                    if (s_Searching) {
                        ImGui::TextColored(c_Dim, "Nothing matches. Try a shorter word.");
                    }
                    else if (p_State.View == 0) {
                        ImGui::TextWrapped(
                            "No favorites yet. Click the %s next to any item to keep it here.", p_Icons.StarEmpty
                        );
                    }
                    else {
                        ImGui::TextColored(c_Dim, "Nothing here.");
                    }
                }
                else {
                    DrawItemList(p_Catalog, p_State, p_Icons, s_Searching, p_Result);
                }

                ImGui::EndChild();
            }

            // ---- bottom: what just happened
            if (!p_State.Status.empty() && ImGui::GetTime() < p_State.StatusUntil) {
                ImGui::TextColored(p_State.StatusIsError ? c_Error : c_Good, "%s", p_State.Status.c_str());
            }
            else {
                ImGui::TextColored(c_Dim, "Click an item to spawn it. Click a star to save it as a favorite.");
            }
        }

        if (p_Fonts.Body) ImGui::PopFont();
        ImGui::End();
        if (p_Fonts.Title) ImGui::PopFont();
    }
}
