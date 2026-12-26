// Item Spawner for HITMAN World of Assassination
// Catalog logic: turns raw repository entries into categories, sub categories,
// a search index and a favorites list. No game or SDK code in here, so it can
// be built and tested on any machine.
//
// License: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace Spawner {
    // One entry as read from the game's item repository.
    struct RawItem {
        std::string Id;       // repository id ("2c037ef5-a01b-...")
        std::string Name;     // display name, may be empty
        std::string ItemType; // the entry's ItemType value, may be empty
        std::string Icon;     // the entry's InventoryCategoryIcon value, may be empty
    };

    struct Item {
        std::string Id;
        std::string Name;
        std::string Search;  // lower case text the search box matches against
        std::string RawType;
        std::string RawIcon;
        int Category = 0;
        int Sub = 0;
        bool Favorite = false;
    };

    struct SubCategory {
        std::string Name;
        std::vector<int> Items; // indices into Catalog::Items, sorted by name
    };

    struct Category {
        std::string Name;
        std::vector<SubCategory> Subs;
        std::vector<int> Items; // every item of the category, sorted by name
    };

    std::string ToLower(std::string_view p_Text);

    // "melee" + "eCC_Knife" -> "Melee". Falls back to the item type, then "Other".
    std::string CategoryNameFor(std::string_view p_Icon, std::string_view p_ItemType);

    // "eCC_FireExtinguisher_01" -> "Fire Extinguisher". Empty type -> "General".
    std::string SubCategoryNameFor(std::string_view p_ItemType);

    // True if every word of the (lower case) query appears in the text.
    bool MatchesQuery(std::string_view p_Text, std::string_view p_LowerQuery);

    class Catalog {
    public:
        void Build(std::vector<RawItem> p_Raw, const std::vector<std::string>& p_FavoriteIds);
        void Clear();

        bool Empty() const { return Items.empty(); }

        void SetFavorite(int p_Item, bool p_Favorite);

        // All favorite ids (including ones not in the current catalog), in order.
        std::vector<std::string> FavoriteIds() const;

        // Index of the item with this repository id, or -1.
        int FindById(std::string_view p_Id) const;

        // First item (by name) whose name contains one of the lower case words.
        // With p_GunsOnly, only pistols, SMGs, shotguns and rifles are looked at. -1 if none.
        int FindByWords(const std::vector<std::string>& p_Words, bool p_GunsOnly) const;

        // True for items in the gun categories (pistols, SMGs, shotguns, rifles).
        bool IsGun(int p_Item) const;

        static std::string JoinIds(const std::vector<std::string>& p_Ids);
        static std::vector<std::string> SplitIds(std::string_view p_Text);

        std::vector<Item> Items;          // sorted by name
        std::vector<Category> Categories; // sorted by name, "Other" last
        std::vector<int> Favorites;       // item indices, in the order they were added
        int Generation = 0;               // goes up whenever the lists change

    private:
        std::vector<std::string> m_UnknownFavorites;
    };
}
