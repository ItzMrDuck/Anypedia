// License: GPL-3.0-or-later
#include "SpawnerCore.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <unordered_map>

namespace Spawner {
    std::string ToLower(std::string_view p_Text) {
        std::string s_Out(p_Text);

        for (char& c : s_Out) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }

        return s_Out;
    }

    static std::string Trim(std::string_view p_Text) {
        size_t s_Begin = 0;
        size_t s_End = p_Text.size();

        while (s_Begin < s_End && std::isspace(static_cast<unsigned char>(p_Text[s_Begin]))) ++s_Begin;
        while (s_End > s_Begin && std::isspace(static_cast<unsigned char>(p_Text[s_End - 1]))) --s_End;

        return std::string(p_Text.substr(s_Begin, s_End - s_Begin));
    }

    // "FireExtinguisher_01" -> "Fire Extinguisher", "sniperrifle" -> "Sniperrifle"
    static std::string Prettify(std::string_view p_Text) {
        std::string s_Out;

        for (size_t i = 0; i < p_Text.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(p_Text[i]);

            if (c == '_' || c == '-' || c == '.') {
                if (!s_Out.empty() && s_Out.back() != ' ') s_Out += ' ';
                continue;
            }

            if (i > 0 && !s_Out.empty() && s_Out.back() != ' ') {
                const unsigned char s_Prev = static_cast<unsigned char>(p_Text[i - 1]);
                const bool s_NextIsLower = i + 1 < p_Text.size() &&
                    std::islower(static_cast<unsigned char>(p_Text[i + 1]));

                // aB -> a B, ABc -> A Bc, a1 -> a 1
                if ((std::isupper(c) && (std::islower(s_Prev) || (std::isupper(s_Prev) && s_NextIsLower))) ||
                    (std::isdigit(c) && std::isalpha(s_Prev))) {
                    s_Out += ' ';
                }
            }

            s_Out += static_cast<char>(c);
        }

        s_Out = Trim(s_Out);

        // Drop a trailing number ("Fire Extinguisher 01" -> "Fire Extinguisher").
        size_t s_End = s_Out.size();
        while (s_End > 0 && std::isdigit(static_cast<unsigned char>(s_Out[s_End - 1]))) --s_End;

        if (s_End > 0 && s_End < s_Out.size() && s_Out[s_End - 1] == ' ') {
            s_Out = Trim(s_Out.substr(0, s_End));
        }

        if (!s_Out.empty()) {
            s_Out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s_Out[0])));
        }

        return s_Out;
    }

    // Splits "eCC_Knife" into family "cc" and rest "Knife".
    static void SplitItemType(std::string_view p_ItemType, std::string& p_Family, std::string& p_Rest) {
        std::string_view s_Type = p_ItemType;

        if (s_Type.size() > 1 && s_Type[0] == 'e' && std::isupper(static_cast<unsigned char>(s_Type[1]))) {
            s_Type.remove_prefix(1);
        }

        const size_t s_Underscore = s_Type.find('_');

        if (s_Underscore == std::string_view::npos) {
            p_Family = ToLower(s_Type);
            p_Rest = std::string(s_Type);
        }
        else {
            p_Family = ToLower(s_Type.substr(0, s_Underscore));
            p_Rest = std::string(s_Type.substr(s_Underscore + 1));
        }
    }

    std::string CategoryNameFor(std::string_view p_Icon, std::string_view p_ItemType) {
        static const std::unordered_map<std::string, std::string> s_IconNames = {
            { "melee", "Melee" },
            { "key", "Keys & Keycards" },
            { "explosives", "Explosives" },
            { "explosive", "Explosives" },
            { "questitem", "Mission Items" },
            { "tool", "Tools" },
            { "sniperrifle", "Sniper Rifles" },
            { "assaultrifle", "Assault Rifles" },
            { "remote", "Remotes & Detonators" },
            { "shotgun", "Shotguns" },
            { "suitcase", "Briefcases" },
            { "pistol", "Pistols" },
            { "distraction", "Distractions" },
            { "poison", "Poisons" },
            { "container", "Containers" },
            { "smg", "SMGs" },
        };

        const std::string s_Icon = ToLower(Trim(p_Icon));

        if (!s_Icon.empty() && s_Icon.find("invalid") == std::string::npos && s_Icon != "none") {
            if (const auto it = s_IconNames.find(s_Icon); it != s_IconNames.end()) {
                return it->second;
            }

            return Prettify(s_Icon);
        }

        // No usable icon: guess from the family part of the item type.
        static const std::unordered_map<std::string, std::string> s_FamilyNames = {
            { "cc", "Melee" },
            { "gun", "Pistols" },
            { "pistol", "Pistols" },
            { "revolver", "Pistols" },
            { "smg", "SMGs" },
            { "rifle", "Assault Rifles" },
            { "sniper", "Sniper Rifles" },
            { "shotgun", "Shotguns" },
            { "detonator", "Remotes & Detonators" },
            { "suitcase", "Briefcases" },
            { "syringe", "Poisons" },
            { "poison", "Poisons" },
        };

        std::string s_Family, s_Rest;
        SplitItemType(p_ItemType, s_Family, s_Rest);

        if (const auto it = s_FamilyNames.find(s_Family); it != s_FamilyNames.end()) {
            return it->second;
        }

        if (s_Family == "other" && ToLower(s_Rest).find("key") == 0) {
            return "Keys & Keycards";
        }

        return "Other";
    }

    std::string SubCategoryNameFor(std::string_view p_ItemType) {
        std::string s_Family, s_Rest;
        SplitItemType(Trim(p_ItemType), s_Family, s_Rest);

        std::string s_Name = Prettify(s_Rest);

        if (s_Name.empty()) {
            s_Name = Prettify(s_Family);
        }

        return s_Name.empty() ? "General" : s_Name;
    }

    bool MatchesQuery(std::string_view p_Text, std::string_view p_LowerQuery) {
        size_t s_Pos = 0;

        while (s_Pos < p_LowerQuery.size()) {
            while (s_Pos < p_LowerQuery.size() && p_LowerQuery[s_Pos] == ' ') ++s_Pos;

            size_t s_End = s_Pos;
            while (s_End < p_LowerQuery.size() && p_LowerQuery[s_End] != ' ') ++s_End;

            if (s_End > s_Pos && p_Text.find(p_LowerQuery.substr(s_Pos, s_End - s_Pos)) == std::string_view::npos) {
                return false;
            }

            s_Pos = s_End;
        }

        return true;
    }

    void Catalog::Clear() {
        // Remember favorites so they survive until the next Build().
        m_UnknownFavorites = FavoriteIds();

        Items.clear();
        Categories.clear();
        Favorites.clear();
        ++Generation;
    }

    void Catalog::Build(std::vector<RawItem> p_Raw, const std::vector<std::string>& p_FavoriteIds) {
        Items.clear();
        Categories.clear();
        Favorites.clear();
        m_UnknownFavorites.clear();

        // Sort by name (case-insensitive), then id, and drop duplicate ids.
        std::vector<std::pair<std::string, size_t>> s_Order;
        s_Order.reserve(p_Raw.size());

        for (size_t i = 0; i < p_Raw.size(); ++i) {
            if (p_Raw[i].Id.empty()) continue;

            // Entries without a name go to the end of the list.
            const bool s_Unnamed = Trim(p_Raw[i].Name).empty();

            if (s_Unnamed) {
                p_Raw[i].Name = "(no name) " + p_Raw[i].Id.substr(0, 8);
            }

            s_Order.emplace_back((s_Unnamed ? "\x7f" : "") + ToLower(Trim(p_Raw[i].Name)), i);
        }

        std::sort(
            s_Order.begin(), s_Order.end(), [&](const auto& a, const auto& b) {
                if (a.first != b.first) return a.first < b.first;
                return p_Raw[a.second].Id < p_Raw[b.second].Id;
            }
        );

        std::map<std::string, int> s_CategoryIndex;
        std::vector<std::map<std::string, int>> s_SubIndex;
        std::unordered_map<std::string, int> s_ItemById;

        Items.reserve(s_Order.size());

        for (const auto& [s_LowerName, s_RawIndex] : s_Order) {
            RawItem& s_Raw = p_Raw[s_RawIndex];
            const std::string s_IdKey = ToLower(s_Raw.Id);

            if (s_ItemById.count(s_IdKey)) continue;

            const std::string s_CategoryName = CategoryNameFor(s_Raw.Icon, s_Raw.ItemType);
            const std::string s_SubName = SubCategoryNameFor(s_Raw.ItemType);

            auto s_CatIt = s_CategoryIndex.find(s_CategoryName);

            if (s_CatIt == s_CategoryIndex.end()) {
                s_CatIt = s_CategoryIndex.emplace(s_CategoryName, static_cast<int>(Categories.size())).first;
                Categories.push_back(Category { s_CategoryName, {}, {} });
                s_SubIndex.emplace_back();
            }

            const int s_Cat = s_CatIt->second;
            auto s_SubIt = s_SubIndex[s_Cat].find(s_SubName);

            if (s_SubIt == s_SubIndex[s_Cat].end()) {
                s_SubIt = s_SubIndex[s_Cat].emplace(
                    s_SubName, static_cast<int>(Categories[s_Cat].Subs.size())
                ).first;
                Categories[s_Cat].Subs.push_back(SubCategory { s_SubName, {} });
            }

            Item s_Item;
            s_Item.Id = s_Raw.Id;
            s_Item.Name = Trim(s_Raw.Name);
            s_Item.RawType = s_Raw.ItemType;
            s_Item.RawIcon = s_Raw.Icon;
            s_Item.Category = s_Cat;
            s_Item.Sub = s_SubIt->second;
            s_Item.Search = ToLower(s_Item.Name) + " " + ToLower(s_SubName) + " " + ToLower(s_CategoryName) + " " +
                ToLower(s_Raw.ItemType);

            const int s_Index = static_cast<int>(Items.size());
            s_ItemById[s_IdKey] = s_Index;
            Items.push_back(std::move(s_Item));
        }

        // Put categories and sub categories in a friendly order and remap the items.
        std::vector<int> s_CatOrder(Categories.size());
        for (size_t i = 0; i < s_CatOrder.size(); ++i) s_CatOrder[i] = static_cast<int>(i);

        std::sort(
            s_CatOrder.begin(), s_CatOrder.end(), [&](int a, int b) {
                const bool s_OtherA = Categories[a].Name == "Other";
                const bool s_OtherB = Categories[b].Name == "Other";
                if (s_OtherA != s_OtherB) return s_OtherB;
                return ToLower(Categories[a].Name) < ToLower(Categories[b].Name);
            }
        );

        std::vector<Category> s_NewCategories(Categories.size());
        std::vector<int> s_CatRemap(Categories.size());
        std::vector<std::vector<int>> s_SubRemap(Categories.size());

        for (size_t s_NewCat = 0; s_NewCat < s_CatOrder.size(); ++s_NewCat) {
            const int s_OldCat = s_CatOrder[s_NewCat];
            s_CatRemap[s_OldCat] = static_cast<int>(s_NewCat);

            Category& s_Old = Categories[s_OldCat];
            std::vector<int> s_SubOrder(s_Old.Subs.size());
            for (size_t i = 0; i < s_SubOrder.size(); ++i) s_SubOrder[i] = static_cast<int>(i);

            std::sort(
                s_SubOrder.begin(), s_SubOrder.end(), [&](int a, int b) {
                    const bool s_GeneralA = s_Old.Subs[a].Name == "General";
                    const bool s_GeneralB = s_Old.Subs[b].Name == "General";
                    if (s_GeneralA != s_GeneralB) return s_GeneralB;
                    return ToLower(s_Old.Subs[a].Name) < ToLower(s_Old.Subs[b].Name);
                }
            );

            s_SubRemap[s_OldCat].resize(s_Old.Subs.size());
            s_NewCategories[s_NewCat].Name = s_Old.Name;

            for (size_t s_NewSub = 0; s_NewSub < s_SubOrder.size(); ++s_NewSub) {
                s_SubRemap[s_OldCat][s_SubOrder[s_NewSub]] = static_cast<int>(s_NewSub);
                s_NewCategories[s_NewCat].Subs.push_back(SubCategory { s_Old.Subs[s_SubOrder[s_NewSub]].Name, {} });
            }
        }

        Categories = std::move(s_NewCategories);

        for (size_t i = 0; i < Items.size(); ++i) {
            Item& s_Item = Items[i];
            const int s_OldCat = s_Item.Category;

            s_Item.Sub = s_SubRemap[s_OldCat][s_Item.Sub];
            s_Item.Category = s_CatRemap[s_OldCat];

            Categories[s_Item.Category].Items.push_back(static_cast<int>(i));
            Categories[s_Item.Category].Subs[s_Item.Sub].Items.push_back(static_cast<int>(i));
        }

        for (const std::string& s_Id : p_FavoriteIds) {
            const auto it = s_ItemById.find(ToLower(Trim(s_Id)));

            if (it == s_ItemById.end()) {
                if (!Trim(s_Id).empty()) m_UnknownFavorites.push_back(Trim(s_Id));
                continue;
            }

            if (!Items[it->second].Favorite) {
                Items[it->second].Favorite = true;
                Favorites.push_back(it->second);
            }
        }

        ++Generation;
    }

    int Catalog::FindById(std::string_view p_Id) const {
        if (p_Id.empty()) return -1;

        const std::string s_Wanted = ToLower(p_Id);

        for (size_t i = 0; i < Items.size(); ++i) {
            if (ToLower(Items[i].Id) == s_Wanted) return static_cast<int>(i);
        }

        return -1;
    }

    bool Catalog::IsGun(int p_Item) const {
        if (p_Item < 0 || p_Item >= static_cast<int>(Items.size())) return false;

        const std::string& s_Category = Categories[Items[p_Item].Category].Name;

        return s_Category == "Pistols" || s_Category == "SMGs" || s_Category == "Shotguns" ||
            s_Category == "Assault Rifles" || s_Category == "Sniper Rifles";
    }

    int Catalog::FindByWords(const std::vector<std::string>& p_Words, bool p_GunsOnly) const {
        // Words are tried in order, so the first ones are the preferred matches.
        for (const std::string& s_Word : p_Words) {
            if (s_Word.empty()) continue;

            for (size_t i = 0; i < Items.size(); ++i) {
                if (p_GunsOnly && !IsGun(static_cast<int>(i))) continue;

                if (ToLower(Items[i].Name).find(s_Word) != std::string::npos) return static_cast<int>(i);
            }
        }

        return -1;
    }

    void Catalog::SetFavorite(int p_Item, bool p_Favorite) {
        if (p_Item < 0 || p_Item >= static_cast<int>(Items.size())) return;
        if (Items[p_Item].Favorite == p_Favorite) return;

        Items[p_Item].Favorite = p_Favorite;

        if (p_Favorite) {
            Favorites.push_back(p_Item);
        }
        else {
            Favorites.erase(std::remove(Favorites.begin(), Favorites.end(), p_Item), Favorites.end());
        }

        ++Generation;
    }

    std::vector<std::string> Catalog::FavoriteIds() const {
        std::vector<std::string> s_Ids;
        s_Ids.reserve(Favorites.size() + m_UnknownFavorites.size());

        for (const int s_Index : Favorites) {
            s_Ids.push_back(Items[s_Index].Id);
        }

        for (const std::string& s_Id : m_UnknownFavorites) {
            s_Ids.push_back(s_Id);
        }

        return s_Ids;
    }

    std::string Catalog::JoinIds(const std::vector<std::string>& p_Ids) {
        std::string s_Out;

        for (const std::string& s_Id : p_Ids) {
            if (s_Id.empty()) continue;
            if (!s_Out.empty()) s_Out += ',';
            s_Out += s_Id;
        }

        return s_Out;
    }

    std::vector<std::string> Catalog::SplitIds(std::string_view p_Text) {
        std::vector<std::string> s_Ids;
        size_t s_Pos = 0;

        while (s_Pos <= p_Text.size()) {
            size_t s_End = p_Text.find(',', s_Pos);
            if (s_End == std::string_view::npos) s_End = p_Text.size();

            std::string s_Id = Trim(p_Text.substr(s_Pos, s_End - s_Pos));

            // Only keep things that look like ids (hex digits and dashes).
            const bool s_Valid = !s_Id.empty() && s_Id.size() <= 64 && std::all_of(
                s_Id.begin(), s_Id.end(), [](unsigned char c) { return std::isxdigit(c) || c == '-'; }
            );

            if (s_Valid) s_Ids.push_back(std::move(s_Id));

            s_Pos = s_End + 1;
        }

        return s_Ids;
    }
}
