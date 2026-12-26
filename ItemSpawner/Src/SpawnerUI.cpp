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
            Catalog& p_Catalog, UiState& p_State, FunConfig& p_Fun, const UiIcons& p_Icons, bool p_Searching,
            UiResult& p_Result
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
                        if (p_State.Pick == 1) {
                            // Picking which gun is the Fun Pistol.
                            p_Fun.BodyId = s_Item.Id;
                            p_Fun.BodyName = s_Item.Name;
                            p_Result.FunChanged = true;
                            p_State.Pick = 0;
                            p_State.ForceTab = 1;
                        }
                        else if (p_State.Pick == 2) {
                            // Picking what the Fun Pistol fires.
                            p_Fun.AmmoId = s_Item.Id;
                            p_Fun.AmmoName = s_Item.Name;
                            p_Fun.SpawnItem = true;
                            p_Result.FunChanged = true;
                            p_State.Pick = 0;
                            p_State.ForceTab = 1;
                        }
                        else {
                            p_Result.SpawnItem = s_Index;
                            p_Result.Count = p_State.Count;
                            p_Result.DropInWorld = p_State.DropInWorld;
                        }
                    }

                    SPAWNER_PROBE("row:" + std::to_string(s_Row));

                    if (ImGui::IsItemHovered()) {
                        const Category& s_Category = p_Catalog.Categories[s_Item.Category];

                        ImGui::BeginTooltip();
                        ImGui::TextUnformatted(s_Item.Name.c_str());
                        ImGui::TextColored(
                            c_Bright, "%s  >  %s", s_Category.Name.c_str(), s_Category.Subs[s_Item.Sub].Name.c_str()
                        );
                        ImGui::TextColored(c_Dim, "%s", p_State.Pick != 0 ? "Click to pick" : "Click to spawn");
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
        Color(ImGuiCol_Tab, 0.16f, 0.10f, 0.28f);
        Color(ImGuiCol_TabHovered, 0.45f, 0.25f, 0.76f);
        Color(ImGuiCol_TabSelected, 0.36f, 0.18f, 0.63f);
        Color(ImGuiCol_TabSelectedOverline, 0.78f, 0.56f, 1.00f);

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

    namespace {
        // Looks things up again after the item list changed: names for the saved
        // ids, a default gun, and the dart guns for the quick buttons.
        void RefreshFun(const Catalog& p_Catalog, UiState& p_State, FunConfig& p_Fun, UiResult& p_Result) {
            if (p_Catalog.Empty() || p_State.FunGeneration == p_Catalog.Generation) return;

            p_State.FunGeneration = p_Catalog.Generation;
            p_State.SedativeGun = p_Catalog.FindByWords({ "kalmer", "tranquil", "sedative" }, true);
            p_State.EmeticGun = p_Catalog.FindByWords({ "sieker", "emetic" }, true);

            if (p_Fun.BodyId.empty()) {
                // Nothing picked yet: start with an ordinary pistol.
                int s_Default = p_Catalog.FindByWords({ "ica19", "silverballer", "pistol" }, true);

                if (s_Default < 0) {
                    for (const Category& s_Category : p_Catalog.Categories) {
                        if (s_Category.Name == "Pistols" && !s_Category.Items.empty()) {
                            s_Default = s_Category.Items[0];
                        }
                    }
                }

                if (s_Default >= 0) {
                    p_Fun.BodyId = p_Catalog.Items[s_Default].Id;
                    p_Fun.BodyName = p_Catalog.Items[s_Default].Name;
                    p_Result.FunChanged = true;
                }
            }
            else if (const int s_Body = p_Catalog.FindById(p_Fun.BodyId); s_Body >= 0) {
                p_Fun.BodyName = p_Catalog.Items[s_Body].Name;
            }

            if (const int s_Ammo = p_Catalog.FindById(p_Fun.AmmoId); s_Ammo >= 0) {
                p_Fun.AmmoName = p_Catalog.Items[s_Ammo].Name;
            }
        }

        void StartPicking(const Catalog& p_Catalog, UiState& p_State, int p_What) {
            p_State.Pick = p_What;
            p_State.ForceTab = 0;
            p_State.Search[0] = '\0';

            if (p_What == 1 && FindCategory(p_Catalog, "Pistols")) {
                // Guns are what you want here, so open the pistols.
                p_State.View = 2;
                p_State.ViewCategory = "Pistols";
                p_State.ViewSub.clear();
            }
        }

        void DrawItemsTab(
            Catalog& p_Catalog, UiState& p_State, FunConfig& p_Fun, const UiIcons& p_Icons, float p_Em,
            float p_FooterHeight, const char* p_EmptyMessage, UiResult& p_Result
        ) {
            const ImGuiStyle& s_Style = ImGui::GetStyle();

            if (p_State.Pick != 0) {
                // ---- picking something for the Fun Pistol
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(
                    c_Gold, "%s",
                    p_State.Pick == 1
                        ? "Click the gun that should be your Fun Pistol."
                        : "Click the item your Fun Pistol should fire."
                );
                ImGui::SameLine();

                if (ImGui::Button("Cancel")) {
                    p_State.Pick = 0;
                    p_State.ForceTab = 1;
                }

                SPAWNER_PROBE("pick_cancel");
            }

            // ---- top row: search, amount, where to put it
            const float s_ClearWidth = ImGui::CalcTextSize(p_Icons.Clear).x + s_Style.FramePadding.x * 2.0f;
            const float s_AmountWidth = ImGui::GetFrameHeight() * 4.5f;
            const float s_RightWidth = p_State.Pick != 0
                ? 0.0f
                : ImGui::CalcTextSize("Amount").x + s_AmountWidth +
                ImGui::CalcTextSize("Give to me").x + ImGui::CalcTextSize("Drop at my feet").x +
                ImGui::GetFrameHeight() * 2.0f + s_Style.ItemSpacing.x * 6.0f + s_Style.ItemInnerSpacing.x * 2.0f;

            float s_SearchWidth = ImGui::GetContentRegionAvail().x - s_RightWidth - s_ClearWidth -
                s_Style.ItemSpacing.x;
            if (s_SearchWidth < p_Em * 9.0f) s_SearchWidth = p_Em * 9.0f;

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

            if (p_State.Pick == 0) {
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
            }

            ImGui::Spacing();

            const float s_BodyHeight = std::max(ImGui::GetContentRegionAvail().y - p_FooterHeight, p_Em * 5.0f);

            if (p_Catalog.Empty()) {
                // ---- nothing to show yet
                ImGui::BeginChild("##empty", ImVec2(0.0f, s_BodyHeight), ImGuiChildFlags_Borders);
                ImGui::Spacing();
                ImGui::TextWrapped("%s", p_EmptyMessage ? p_EmptyMessage : "No items loaded yet.");
                ImGui::EndChild();
                return;
            }

            RefreshShown(p_Catalog, p_State);

            const bool s_Searching = std::strspn(p_State.Search, " ") != std::strlen(p_State.Search);
            const float s_SidebarWidth = std::clamp(
                ImGui::GetContentRegionAvail().x * 0.30f, p_Em * 12.0f, p_Em * 19.0f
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
                DrawItemList(p_Catalog, p_State, p_Fun, p_Icons, s_Searching, p_Result);
            }

            ImGui::EndChild();
        }

        void SectionTitle(const char* p_Text) {
            ImGui::Spacing();
            ImGui::TextColored(c_Dim, "%s", p_Text);
            ImGui::Separator();
        }

        void DrawFunTab(
            const Catalog& p_Catalog, UiState& p_State, FunConfig& p_Fun, float p_Em, float p_FooterHeight,
            UiResult& p_Result
        ) {
            const float s_Height = std::max(ImGui::GetContentRegionAvail().y - p_FooterHeight, p_Em * 5.0f);

            ImGui::BeginChild("##fun", ImVec2(0.0f, s_Height), ImGuiChildFlags_Borders);

            bool s_Changed = false;

            // ---- on / off
            s_Changed |= ImGui::Checkbox("Fun Pistol is ON", &p_Fun.Enabled);
            SPAWNER_PROBE("fun:on");
            ImGui::SameLine();
            ImGui::TextColored(c_Dim, "Turn it on, hold your Fun Pistol and shoot.");

            // ---- which gun it is
            SectionTitle("YOUR FUN PISTOL");

            ImGui::AlignTextToFramePadding();

            if (p_Fun.BodyId.empty()) {
                ImGui::TextColored(c_Dim, "No gun picked yet");
            }
            else {
                ImGui::TextColored(c_Bright, "%s", p_Fun.BodyName.empty() ? "(picked gun)" : p_Fun.BodyName.c_str());
            }

            ImGui::SameLine();

            ImGui::BeginDisabled(p_Catalog.Empty());

            if (ImGui::Button("Pick a gun...")) {
                StartPicking(p_Catalog, p_State, 1);
            }

            SPAWNER_PROBE("fun:pickbody");
            ImGui::EndDisabled();

            ImGui::SameLine();
            ImGui::BeginDisabled(p_Fun.BodyId.empty());

            if (ImGui::Button("Give it to me")) {
                p_Result.GiveFunPistol = true;
            }

            SPAWNER_PROBE("fun:give");
            ImGui::EndDisabled();

            if (p_State.SedativeGun >= 0 || p_State.EmeticGun >= 0) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(c_Dim, "Poison darts:");

                if (p_State.SedativeGun >= 0 && p_State.SedativeGun < static_cast<int>(p_Catalog.Items.size())) {
                    ImGui::SameLine();

                    if (ImGui::Button("Use the sedative dart gun")) {
                        p_Fun.BodyId = p_Catalog.Items[p_State.SedativeGun].Id;
                        p_Fun.BodyName = p_Catalog.Items[p_State.SedativeGun].Name;
                        s_Changed = true;
                    }

                    SPAWNER_PROBE("fun:sedative");
                }

                if (p_State.EmeticGun >= 0 && p_State.EmeticGun < static_cast<int>(p_Catalog.Items.size())) {
                    ImGui::SameLine();

                    if (ImGui::Button("Use the emetic dart gun")) {
                        p_Fun.BodyId = p_Catalog.Items[p_State.EmeticGun].Id;
                        p_Fun.BodyName = p_Catalog.Items[p_State.EmeticGun].Name;
                        s_Changed = true;
                    }

                    SPAWNER_PROBE("fun:emetic");
                }
            }

            ImGui::PushStyleColor(ImGuiCol_Text, c_Dim);
            ImGui::TextWrapped(
                "The Fun Pistol keeps this gun's own bullets or darts and adds everything you tick below. "
                "In your inventory it still shows the gun's normal name."
            );
            ImGui::PopStyleColor();

            // ---- the person it hits
            SectionTitle("WHEN YOU HIT SOMEONE");

            s_Changed |= ImGui::Checkbox("Kill instantly", &p_Fun.Kill);
            SPAWNER_PROBE("fun:kill");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(p_Em * 12.0f);
            p_Fun.KillStyle = std::clamp(p_Fun.KillStyle, 0, c_KillStyleCount - 1);
            s_Changed |= ImGui::Combo("##killstyle", &p_Fun.KillStyle, c_KillStyles, c_KillStyleCount);
            SPAWNER_PROBE("fun:killstyle");

            s_Changed |= ImGui::Checkbox("Knock down and launch", &p_Fun.Launch);
            SPAWNER_PROBE("fun:launch");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(p_Em * 12.0f);
            s_Changed |= ImGui::SliderFloat("##launchpower", &p_Fun.LaunchPower, 5.0f, 80.0f, "power %.0f");
            p_Fun.LaunchPower = std::clamp(p_Fun.LaunchPower, 5.0f, 80.0f);

            s_Changed |= ImGui::Checkbox("Revive (shoot a body or someone knocked out)", &p_Fun.Revive);
            SPAWNER_PROBE("fun:revive");

            // ---- the place it hits
            SectionTitle("WHERE THE SHOT LANDS");

            s_Changed |= ImGui::Checkbox("Spawn an item there:", &p_Fun.SpawnItem);
            SPAWNER_PROBE("fun:spawn");
            ImGui::SameLine();

            if (p_Fun.AmmoId.empty()) {
                ImGui::TextColored(c_Dim, "nothing picked");
            }
            else {
                ImGui::TextColored(c_Bright, "%s", p_Fun.AmmoName.empty() ? "(picked item)" : p_Fun.AmmoName.c_str());
            }

            ImGui::SameLine();
            ImGui::BeginDisabled(p_Catalog.Empty());

            if (ImGui::Button("Pick an item...")) {
                StartPicking(p_Catalog, p_State, 2);
            }

            SPAWNER_PROBE("fun:pickammo");
            ImGui::EndDisabled();

            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFrameHeight() * 4.5f);
            s_Changed |= ImGui::InputInt("##spawncount", &p_Fun.SpawnCount);
            p_Fun.SpawnCount = std::clamp(p_Fun.SpawnCount, 1, 5);

            s_Changed |= ImGui::Checkbox("Teleport me there", &p_Fun.Teleport);
            SPAWNER_PROBE("fun:teleport");

            // ---- the gun
            SectionTitle("THE GUN ITSELF");

            s_Changed |= ImGui::Checkbox("Never needs reloading", &p_Fun.NoReload);
            SPAWNER_PROBE("fun:noreload");
            ImGui::SameLine();
            s_Changed |= ImGui::Checkbox("Rapid fire", &p_Fun.RapidFire);
            SPAWNER_PROBE("fun:rapid");
            ImGui::SameLine();
            s_Changed |= ImGui::Checkbox("Perfect aim", &p_Fun.PerfectAim);
            SPAWNER_PROBE("fun:aim");

            ImGui::EndChild();

            if (s_Changed) {
                p_Result.FunChanged = true;
            }
        }
    }

    void DrawWindow(
        Catalog& p_Catalog, UiState& p_State, FunConfig& p_Fun, const UiIcons& p_Icons, const UiFonts& p_Fonts,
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

        RefreshFun(p_Catalog, p_State, p_Fun, p_Result);

        if (p_Fonts.Title) ImGui::PushFont(p_Fonts.Title);
        const bool s_Visible = ImGui::Begin("ITEM SPAWNER###ItemSpawnerWindow", p_Open, ImGuiWindowFlags_NoCollapse);
        if (p_Fonts.Body) ImGui::PushFont(p_Fonts.Body);

        if (s_Visible) {
            const ImGuiStyle& s_Style = ImGui::GetStyle();
            const float s_FooterHeight = ImGui::GetTextLineHeightWithSpacing() + s_Style.ItemSpacing.y;

            // ---- tabs
            const int s_ForceTab = p_State.ForceTab;
            p_State.ForceTab = -1;

            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem(
                    "Items###tab_items", nullptr, s_ForceTab == 0 ? ImGuiTabItemFlags_SetSelected : 0
                )) {
                    p_State.Tab = 0;
                    ImGui::EndTabItem();
                }

                SPAWNER_PROBE("tab:items");

                char s_FunLabel[96];
                std::snprintf(
                    s_FunLabel, sizeof(s_FunLabel), "%s Fun Pistol%s###tab_fun", p_Icons.Fun,
                    p_Fun.Enabled ? " (ON)" : ""
                );

                if (ImGui::BeginTabItem(s_FunLabel, nullptr, s_ForceTab == 1 ? ImGuiTabItemFlags_SetSelected : 0)) {
                    p_State.Tab = 1;
                    ImGui::EndTabItem();
                }

                SPAWNER_PROBE("tab:fun");

                ImGui::EndTabBar();
            }

            if (p_State.Tab == 1) {
                DrawFunTab(p_Catalog, p_State, p_Fun, s_Em, s_FooterHeight, p_Result);
            }
            else {
                DrawItemsTab(p_Catalog, p_State, p_Fun, p_Icons, s_Em, s_FooterHeight, p_EmptyMessage, p_Result);
            }

            // ---- bottom: what just happened
            if (!p_State.Status.empty() && ImGui::GetTime() < p_State.StatusUntil) {
                ImGui::TextColored(p_State.StatusIsError ? c_Error : c_Good, "%s", p_State.Status.c_str());
            }
            else if (p_State.Tab == 1) {
                ImGui::TextColored(c_Dim, "Tick as many boxes as you like. They all happen on every shot.");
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
