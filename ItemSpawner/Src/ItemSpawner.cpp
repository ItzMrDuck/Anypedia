// License: GPL-3.0-or-later
#include "ItemSpawner.h"

#include <chrono>
#include <string_view>

#include <IconsMaterialDesign.h>

#include <Logging.h>
#include <Functions.h>
#include <Globals.h>

#include <Glacier/ZContentKitManager.h>
#include <Glacier/ZInventory.h>
#include <Glacier/ZModule.h>
#include <Glacier/ZHitman5.h>
#include <Glacier/ZItem.h>
#include <Glacier/SExternalReferences.h>
#include <Glacier/ZActor.h>
#include <Glacier/ZObject.h>
#include <Glacier/THashMap.h>

namespace {
    // The text of a repository value, or "" if it is not a string.
    std::string ReadString(const ZDynamicObject& p_Value) {
        if (const ZString* s_String = p_Value.As<ZString>()) {
            return std::string(s_String->c_str(), s_String->size());
        }

        return {};
    }
}

void ItemSpawner::Init() {
    Hooks::ZEntitySceneContext_ClearScene->AddDetour(this, &ItemSpawner::OnClearScene);

    // Favorites are kept in mods/ItemSpawner.ini as a list of item ids.
    const ZString s_Saved = GetSetting("general", "favorites", "");

    m_FavoriteIds = Spawner::Catalog::SplitIds(std::string_view(s_Saved.c_str(), s_Saved.size()));

    Logger::Info("[ItemSpawner] Ready. {} favorite(s) saved.", m_FavoriteIds.size());
}

void ItemSpawner::OnDrawMenu() {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.33f, 0.17f, 0.58f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.45f, 0.25f, 0.76f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.56f, 0.33f, 0.90f, 1.00f));

    if (ImGui::Button(ICON_MD_APPS " ITEM SPAWNER")) {
        m_ShowWindow = !m_ShowWindow;
    }

    ImGui::PopStyleColor(3);
}

void ItemSpawner::OnDrawUI(bool p_HasFocus) {
    // A level unload that could not be handled right away (see OnClearScene).
    if (m_ResetPending.exchange(false)) {
        std::lock_guard s_Lock(m_Mutex);
        ResetCatalog();
    }

    if (!p_HasFocus || !m_ShowWindow) {
        return;
    }

    // What the user clicked this frame. Filled in while the lists are locked, acted on afterwards.
    Spawner::UiResult s_Result;
    std::string s_SpawnId;
    std::string s_SpawnName;

    {
        std::lock_guard s_Lock(m_Mutex);

        const char* s_EmptyMessage = nullptr;

        if (m_Catalog.Empty() && !LoadCatalog()) {
            s_EmptyMessage =
                "The game's item list isn't loaded yet.\n\n"
                "Start or load a mission, then open this menu again.";
        }

        Spawner::UiIcons s_Icons;
        s_Icons.Star = ICON_MD_STAR;
        s_Icons.StarEmpty = ICON_MD_STAR_BORDER;
        s_Icons.Search = ICON_MD_SEARCH;
        s_Icons.Clear = ICON_MD_CLOSE;

        Spawner::UiFonts s_Fonts;
        s_Fonts.Title = SDK()->GetImGuiBlackFont();
        s_Fonts.Body = SDK()->GetImGuiRegularFont();

        Spawner::PushTheme();
        Spawner::DrawWindow(m_Catalog, m_Ui, s_Icons, s_Fonts, &m_ShowWindow, s_EmptyMessage, s_Result);
        Spawner::PopTheme();

        if (s_Result.FavoritesChanged) {
            SaveFavorites();
        }

        if (s_Result.SpawnItem >= 0 && s_Result.SpawnItem < static_cast<int>(m_Catalog.Items.size())) {
            s_SpawnId = m_Catalog.Items[s_Result.SpawnItem].Id;
            s_SpawnName = m_Catalog.Items[s_Result.SpawnItem].Name;
        }
    }

    if (s_SpawnId.empty()) {
        return;
    }

    // Spawn outside the lock, the same way the SDK's Assets mod does it.
    const ZRepositoryID s_RepositoryId { ZString(s_SpawnId) };

    int s_Spawned = 0;

    for (int i = 0; i < s_Result.Count; ++i) {
        const bool s_Ok = s_Result.DropInWorld ? DropAtPlayer(s_RepositoryId) : GiveToPlayer(s_RepositoryId);

        if (!s_Ok) {
            break;
        }

        ++s_Spawned;
    }

    std::lock_guard s_Lock(m_Mutex);

    if (s_Spawned == 0) {
        Spawner::SetStatus(m_Ui, "Couldn't spawn that right now. Load into a mission first.", true);
    }
    else if (s_Result.DropInWorld) {
        Spawner::SetStatus(
            m_Ui, "Dropped " + std::to_string(s_Spawned) + " x " + s_SpawnName + " at your feet", false
        );
    }
    else {
        Spawner::SetStatus(m_Ui, "Gave you " + std::to_string(s_Spawned) + " x " + s_SpawnName, false);
    }
}

void ItemSpawner::ResetCatalog() {
    m_RepositoryResource = {};
    m_Catalog.Clear();
}

void ItemSpawner::SaveFavorites() {
    m_FavoriteIds = m_Catalog.FavoriteIds();

    SetSetting("general", "favorites", ZString(Spawner::Catalog::JoinIds(m_FavoriteIds)));
}

bool ItemSpawner::LoadCatalog() {
    if (m_RepositoryResource.m_nResourceIndex.val == -1) {
        const auto s_ID = ResId<"[assembly:/repository/pro.repo].pc_repo">;

        Globals::ResourceManager->GetResourcePtr(m_RepositoryResource, s_ID, 0);
    }

    if (m_RepositoryResource.m_nResourceIndex.val == -1) {
        return false;
    }

    if (m_RepositoryResource.GetResourceInfo().status != RESOURCE_STATUS_VALID) {
        return false;
    }

    const auto s_RepositoryData = static_cast<THashMap<
        ZRepositoryID, ZDynamicObject, TDefaultHashMapPolicy<ZRepositoryID>>*>(m_RepositoryResource.
        GetResourceData());

    if (!s_RepositoryData) {
        return false;
    }

    std::vector<Spawner::RawItem> s_Raw;

    for (const auto& [s_RepositoryID, s_DynamicObject] : *s_RepositoryData) {
        TArray<SDynamicObjectKeyValuePair>* s_Entries = s_DynamicObject.As<TArray<
            SDynamicObjectKeyValuePair>>();

        if (!s_Entries) {
            continue;
        }

        Spawner::RawItem s_Item;
        std::string s_Title, s_CommonName, s_Name;
        bool s_IsItem = false;

        for (auto& s_Entry : *s_Entries) {
            const std::string_view s_Key(s_Entry.sKey.c_str(), s_Entry.sKey.size());

            if (s_Key == "ID_") {
                s_Item.Id = ReadString(s_Entry.value);
            }
            else if (s_Key == "Title") {
                s_Title = ReadString(s_Entry.value);
            }
            else if (s_Key == "CommonName") {
                s_CommonName = ReadString(s_Entry.value);
            }
            else if (s_Key == "Name") {
                s_Name = ReadString(s_Entry.value);
            }
            else if (s_Key == "ItemType") {
                s_IsItem = true;
                s_Item.ItemType = ReadString(s_Entry.value);
            }
            else if (s_Key == "InventoryCategoryIcon") {
                s_Item.Icon = ReadString(s_Entry.value);
            }
        }

        // Only repository entries with an item type are items (the rest are outfits, NPCs and so on).
        if (s_Item.Id.empty() || !s_IsItem) {
            continue;
        }

        if (!s_Title.empty()) {
            s_Item.Name = s_Title;
        }
        else if (!s_CommonName.empty()) {
            s_Item.Name = s_CommonName;
        }
        else {
            s_Item.Name = s_Name;
        }

        s_Raw.push_back(std::move(s_Item));
    }

    if (s_Raw.empty()) {
        return false;
    }

    Logger::Info("[ItemSpawner] Loaded {} items from the repository.", s_Raw.size());

    m_Catalog.Build(std::move(s_Raw), m_FavoriteIds);

    return !m_Catalog.Empty();
}

bool ItemSpawner::GiveToPlayer(const ZRepositoryID& p_RepositoryId) {
    auto s_LocalHitman = SDK()->GetLocalPlayer();

    if (!s_LocalHitman) {
        Logger::Debug("[ItemSpawner] No local hitman.");
        return false;
    }

    if (!Functions::ZCharacterSubcontrollerInventory_CreateItem->Exists()) {
        Logger::Error("[ItemSpawner] The game function for creating items was not found.");
        return false;
    }

    const auto s_Character = s_LocalHitman.m_pInterfaceRef->m_pCharacter.m_pInterfaceRef;

    if (!s_Character) {
        return false;
    }

    const auto s_Container = s_Character->m_rSubcontrollerContainer.m_pInterfaceRef;

    if (!s_Container) {
        return false;
    }

    const auto s_Controllers = &s_Container->m_aReferencedControllers;

    if (s_Controllers->size() <= 6) {
        return false;
    }

    const auto s_Inventory = static_cast<ZCharacterSubcontrollerInventory*>((*s_Controllers)[6].m_pInterfaceRef);

    if (!s_Inventory) {
        return false;
    }

    Functions::ZCharacterSubcontrollerInventory_CreateItem->Call(
        s_Inventory,
        p_RepositoryId,
        "",
        {},
        ZCharacterSubcontrollerInventory::ECreateItemType::ECIT_ContractItem
    );

    return true;
}

bool ItemSpawner::DropAtPlayer(const ZRepositoryID& p_RepositoryId) {
    auto s_LocalHitman = SDK()->GetLocalPlayer();

    if (!s_LocalHitman) {
        Logger::Debug("[ItemSpawner] No local hitman.");
        return false;
    }

    if (!Globals::Hitman5Module || !Globals::Hitman5Module->m_pEntitySceneContext) {
        return false;
    }

    const auto s_Scene = Globals::Hitman5Module->m_pEntitySceneContext->m_pScene;

    if (!s_Scene) {
        Logger::Debug("[ItemSpawner] Scene not loaded.");
        return false;
    }

    const auto s_ID = ResId<"[modules:/zitemspawner.class].pc_entitytype">;
    const auto s_ID2 = ResId<"[modules:/zitemrepositorykeyentity.class].pc_entitytype">;

    TResourcePtr<ZTemplateEntityFactory> s_Resource, s_Resource2;

    Globals::ResourceManager->GetResourcePtr(s_Resource, s_ID, 0);
    Globals::ResourceManager->GetResourcePtr(s_Resource2, s_ID2, 0);

    if (!s_Resource || !s_Resource2) {
        Logger::Debug("[ItemSpawner] Spawner resources are not loaded.");
        return false;
    }

    ZEntityRef s_NewEntity, s_NewEntity2;
    SExternalReferences s_ExternalRefs;

    Functions::ZEntityManager_NewEntity->Call(
        Globals::EntityManager,
        s_NewEntity,
        "",
        s_Resource,
        s_Scene.m_entityRef,
        s_ExternalRefs,
        -1
    );

    Functions::ZEntityManager_NewEntity->Call(
        Globals::EntityManager,
        s_NewEntity2,
        "",
        s_Resource2,
        s_Scene.m_entityRef,
        s_ExternalRefs,
        -1
    );

    if (!s_NewEntity || !s_NewEntity2) {
        Logger::Debug("[ItemSpawner] Failed to spawn the item entities.");
        return false;
    }

    const auto s_HitmanSpatialEntity = s_LocalHitman.m_entityRef.QueryInterface<ZSpatialEntity>();
    const auto s_ItemSpawner = s_NewEntity.QueryInterface<ZItemSpawner>();
    const auto s_KeyEntity = s_NewEntity2.QueryInterface<ZItemRepositoryKeyEntity>();

    if (!s_HitmanSpatialEntity || !s_ItemSpawner || !s_KeyEntity) {
        return false;
    }

    s_ItemSpawner->m_ePhysicsMode = ZItemSpawner::EPhysicsMode::EPM_KINEMATIC;
    s_ItemSpawner->m_rMainItemKey.m_entityRef = s_NewEntity2;
    s_ItemSpawner->m_rMainItemKey.m_pInterfaceRef = s_KeyEntity;
    s_ItemSpawner->m_rMainItemKey.m_pInterfaceRef->m_RepositoryId = p_RepositoryId;
    s_ItemSpawner->m_bUsePlacementAttach = false;
    s_ItemSpawner->SetObjectToWorldMatrixFromEditor(s_HitmanSpatialEntity->GetObjectToWorldMatrix());

    Functions::ZItemSpawner_RequestContentLoad->Call(s_ItemSpawner);

    return true;
}

DEFINE_PLUGIN_DETOUR(ItemSpawner, void, OnClearScene, ZEntitySceneContext* th, bool p_FullyUnloadScene) {
    // The level is being unloaded: the item list has to be read again afterwards.
    // This runs on the game thread. The menu is drawn on another thread and holds
    // the lock for well under a millisecond, so waiting briefly is normally enough.
    // If it is not, the reset is left for the next frame instead of blocking the game.
    if (m_Mutex.try_lock_for(std::chrono::milliseconds(100))) {
        ResetCatalog();
        m_Mutex.unlock();
    }
    else {
        m_ResetPending = true;
    }

    return HookResult<void>(HookAction::Continue());
}

DEFINE_ZHM_PLUGIN(ItemSpawner);
