// License: GPL-3.0-or-later
#include "ItemSpawner.h"

#include <chrono>
#include <filesystem>
#include <fstream>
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
#include <Glacier/SGameUpdateEvent.h>
#include <Glacier/ZGameLoopManager.h>
#include <Glacier/ZCameraEntity.h>
#include <Glacier/ZCollision.h>
#include <Glacier/ZSetpieceEntity.h>
#include <Glacier/ZSpatialEntity.h>

namespace {
    // The text of a repository value, or "" if it is not a string.
    std::string ReadString(const ZDynamicObject& p_Value) {
        if (const ZString* s_String = p_Value.As<ZString>()) {
            return std::string(s_String->c_str(), s_String->size());
        }

        return {};
    }

    std::string ToStdString(const ZString& p_String) {
        return std::string(p_String.c_str(), p_String.size());
    }

    // Only lets through text that looks like a repository id.
    std::string CleanId(const ZString& p_String) {
        const auto s_Ids = Spawner::Catalog::SplitIds(std::string_view(p_String.c_str(), p_String.size()));

        return s_Ids.empty() ? std::string() : s_Ids[0];
    }

    // How the game records a Fun Pistol kill, in the order of Spawner::c_KillStyles.
    EDamageEvent DamageEventFor(int p_KillStyle) {
        switch (p_KillStyle) {
            case 1: return EDamageEvent::eDE_Poison;
            case 2: return EDamageEvent::eDE_Electric;
            case 3: return EDamageEvent::eDE_Burn;
            case 4: return EDamageEvent::eDE_Drown;
            case 5: return EDamageEvent::eDE_SuspendedObject;
            default: return EDamageEvent::eDE_UNDEFINED;
        }
    }

    // Any address inside this DLL, used to find the folder the mod is in.
    void ModuleAnchor() {}
}

ItemSpawner::~ItemSpawner() {
    if (m_FrameUpdateRegistered && Globals::GameLoopManager) {
        const ZMemberDelegate<ItemSpawner, void(const SGameUpdateEvent&)> s_Delegate(
            this, &ItemSpawner::OnFrameUpdate
        );

        Globals::GameLoopManager->UnregisterFrameUpdate(s_Delegate, 1, EUpdateMode::eUpdatePlayMode);
    }
}

void ItemSpawner::Init() {
    Hooks::ZEntitySceneContext_ClearScene->AddDetour(this, &ItemSpawner::OnClearScene);
    Hooks::ZHM5ItemWeapon_FireProjectiles->AddDetour(this, &ItemSpawner::OnFireProjectiles);
    Hooks::ZHM5ItemWeapon_SetBulletsInMagazine->AddDetour(this, &ItemSpawner::OnSetBulletsInMagazine);
    Hooks::ZHM5ItemWeapon_IsFiring->AddDetour(this, &ItemSpawner::OnIsFiring);

    // Favorites are kept in mods/ItemSpawner.ini as a list of item ids.
    const ZString s_Saved = GetSetting("general", "favorites", "");

    m_FavoriteIds = Spawner::Catalog::SplitIds(std::string_view(s_Saved.c_str(), s_Saved.size()));

    {
        std::lock_guard s_Lock(m_Mutex);

        LoadFunSettings();
        PublishFun();
    }

    Logger::Info("[ItemSpawner] Ready. {} favorite(s) saved.", m_FavoriteIds.size());
}

void ItemSpawner::OnEngineInitialized() {
    // The Fun Pistol does its work once per frame on the game thread.
    if (!Globals::GameLoopManager) {
        Logger::Error("[ItemSpawner] The game loop was not found, so Fun Pistol shots will have no extra effects.");
        return;
    }

    const ZMemberDelegate<ItemSpawner, void(const SGameUpdateEvent&)> s_Delegate(this, &ItemSpawner::OnFrameUpdate);

    Globals::GameLoopManager->RegisterFrameUpdate(s_Delegate, 1, EUpdateMode::eUpdatePlayMode);
    m_FrameUpdateRegistered = true;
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

    // Fun Pistol settings are written to disk a moment after the last change
    // (dragging a slider would otherwise rewrite the file every frame).
    if (m_FunDirty) {
        std::lock_guard s_Lock(m_Mutex);

        const bool s_Settled = std::chrono::steady_clock::now() - m_FunDirtySince > std::chrono::milliseconds(600);

        if (m_FunDirty && (s_Settled || !p_HasFocus || !m_ShowWindow)) {
            SaveFunSettings();
        }
    }

    if (!p_HasFocus || !m_ShowWindow) {
        return;
    }

    // What the user clicked this frame. Filled in while the lists are locked, acted on afterwards.
    Spawner::UiResult s_Result;
    std::string s_SpawnId;
    std::string s_SpawnName;
    std::string s_FunBodyId;
    std::string s_FunBodyName;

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
        s_Icons.Fun = ICON_MD_STAR;

        Spawner::UiFonts s_Fonts;
        s_Fonts.Title = SDK()->GetImGuiBlackFont();
        s_Fonts.Body = SDK()->GetImGuiRegularFont();

        Spawner::PushTheme();
        Spawner::DrawWindow(m_Catalog, m_Ui, m_Fun, s_Icons, s_Fonts, &m_ShowWindow, s_EmptyMessage, s_Result);
        Spawner::PopTheme();

        if (s_Result.FavoritesChanged) {
            SaveFavorites();
        }

        if (s_Result.FunChanged) {
            PublishFun();

            m_FunDirty = true;
            m_FunDirtySince = std::chrono::steady_clock::now();
        }

        if (s_Result.GiveFunPistol) {
            s_FunBodyId = m_Fun.BodyId;
            s_FunBodyName = m_Fun.BodyName;
        }

        if (s_Result.SpawnItem >= 0 && s_Result.SpawnItem < static_cast<int>(m_Catalog.Items.size())) {
            s_SpawnId = m_Catalog.Items[s_Result.SpawnItem].Id;
            s_SpawnName = m_Catalog.Items[s_Result.SpawnItem].Name;
        }
    }

    if (!s_FunBodyId.empty()) {
        // "Give it to me" on the Fun Pistol tab.
        const ZRepositoryID s_BodyId { ZString(s_FunBodyId) };
        const bool s_Ok = GiveToPlayer(s_BodyId);

        std::lock_guard s_Lock(m_Mutex);

        if (s_Ok) {
            Spawner::SetStatus(m_Ui, "Your Fun Pistol (" + s_FunBodyName + ") is in your inventory", false);
        }
        else {
            Spawner::SetStatus(m_Ui, "Couldn't give you the gun right now. Load into a mission first.", true);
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

    WriteItemList();

    return !m_Catalog.Empty();
}

void ItemSpawner::WriteItemList() {
    if (m_ItemListWritten || m_Catalog.Empty()) {
        return;
    }

    m_ItemListWritten = true;

    HMODULE s_Module = nullptr;

    if (!GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&ModuleAnchor), &s_Module
    )) {
        return;
    }

    wchar_t s_DllPath[1024] = {};
    const DWORD s_Length = GetModuleFileNameW(s_Module, s_DllPath, 1023);

    if (s_Length == 0 || s_Length >= 1023) {
        return;
    }

    const std::filesystem::path s_Path = std::filesystem::path(s_DllPath).parent_path() / "ItemSpawner-items.txt";

    std::ofstream s_File(s_Path, std::ios::binary | std::ios::trunc);

    if (!s_File) {
        return;
    }

    // One item per line, columns separated by tabs.
    const auto s_Clean = [](std::string p_Text) {
        for (char& c : p_Text) {
            if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        }

        return p_Text;
    };

    s_File << "id\tname\titem type\ticon\tcategory\tsub category\n";

    for (const Spawner::Item& s_Item : m_Catalog.Items) {
        const Spawner::Category& s_Category = m_Catalog.Categories[s_Item.Category];

        s_File << s_Clean(s_Item.Id) << '\t' << s_Clean(s_Item.Name) << '\t' << s_Clean(s_Item.RawType) << '\t'
            << s_Clean(s_Item.RawIcon) << '\t' << s_Category.Name << '\t' << s_Category.Subs[s_Item.Sub].Name
            << '\n';
    }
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

    const auto s_HitmanSpatialEntity = s_LocalHitman.m_entityRef.QueryInterface<ZSpatialEntity>();

    if (!s_HitmanSpatialEntity) {
        return false;
    }

    return SpawnInWorld(p_RepositoryId, s_HitmanSpatialEntity->GetObjectToWorldMatrix());
}

bool ItemSpawner::SpawnInWorld(const ZRepositoryID& p_RepositoryId, const SMatrix& p_At) {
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

    const auto s_ItemSpawner = s_NewEntity.QueryInterface<ZItemSpawner>();
    const auto s_KeyEntity = s_NewEntity2.QueryInterface<ZItemRepositoryKeyEntity>();

    if (!s_ItemSpawner || !s_KeyEntity) {
        return false;
    }

    s_ItemSpawner->m_ePhysicsMode = ZItemSpawner::EPhysicsMode::EPM_KINEMATIC;
    s_ItemSpawner->m_rMainItemKey.m_entityRef = s_NewEntity2;
    s_ItemSpawner->m_rMainItemKey.m_pInterfaceRef = s_KeyEntity;
    s_ItemSpawner->m_rMainItemKey.m_pInterfaceRef->m_RepositoryId = p_RepositoryId;
    s_ItemSpawner->m_bUsePlacementAttach = false;
    s_ItemSpawner->SetObjectToWorldMatrixFromEditor(p_At);

    Functions::ZItemSpawner_RequestContentLoad->Call(s_ItemSpawner);

    return true;
}

// ------------------------------------------------------------------ Fun Pistol

void ItemSpawner::LoadFunSettings() {
    m_Fun.Enabled = GetSettingBool("funpistol", "enabled", false);
    m_Fun.BodyId = CleanId(GetSetting("funpistol", "gun", ""));
    m_Fun.BodyName = ToStdString(GetSetting("funpistol", "gun_name", ""));
    m_Fun.Kill = GetSettingBool("funpistol", "kill", false);
    m_Fun.KillStyle = static_cast<int>(GetSettingInt("funpistol", "kill_style", 0));
    m_Fun.Launch = GetSettingBool("funpistol", "launch", false);
    m_Fun.LaunchPower = static_cast<float>(GetSettingDouble("funpistol", "launch_power", 25.0));
    m_Fun.Revive = GetSettingBool("funpistol", "revive", false);
    m_Fun.SpawnItem = GetSettingBool("funpistol", "spawn_item", false);
    m_Fun.AmmoId = CleanId(GetSetting("funpistol", "item", ""));
    m_Fun.AmmoName = ToStdString(GetSetting("funpistol", "item_name", ""));
    m_Fun.SpawnCount = static_cast<int>(GetSettingInt("funpistol", "item_count", 1));
    m_Fun.Teleport = GetSettingBool("funpistol", "teleport", false);
    m_Fun.NoReload = GetSettingBool("funpistol", "no_reload", true);
    m_Fun.RapidFire = GetSettingBool("funpistol", "rapid_fire", false);
    m_Fun.PerfectAim = GetSettingBool("funpistol", "perfect_aim", false);

    // Keep everything inside what the menu allows.
    if (m_Fun.KillStyle < 0 || m_Fun.KillStyle >= Spawner::c_KillStyleCount) m_Fun.KillStyle = 0;
    if (!(m_Fun.LaunchPower >= 5.0f && m_Fun.LaunchPower <= 80.0f)) m_Fun.LaunchPower = 25.0f;
    if (m_Fun.SpawnCount < 1 || m_Fun.SpawnCount > 5) m_Fun.SpawnCount = 1;

    m_FunSaved = m_Fun;
    m_FunDirty = false;
}

void ItemSpawner::SaveFunSettings() {
    // Every setting that gets written rewrites the ini file, so only changed ones are sent.
    const Spawner::FunConfig& a = m_Fun;
    const Spawner::FunConfig& b = m_FunSaved;

    if (a.Enabled != b.Enabled) SetSettingBool("funpistol", "enabled", a.Enabled);
    if (a.BodyId != b.BodyId) SetSetting("funpistol", "gun", ZString(a.BodyId));
    if (a.BodyName != b.BodyName) SetSetting("funpistol", "gun_name", ZString(a.BodyName));
    if (a.Kill != b.Kill) SetSettingBool("funpistol", "kill", a.Kill);
    if (a.KillStyle != b.KillStyle) SetSettingInt("funpistol", "kill_style", a.KillStyle);
    if (a.Launch != b.Launch) SetSettingBool("funpistol", "launch", a.Launch);
    if (a.LaunchPower != b.LaunchPower) SetSettingDouble("funpistol", "launch_power", a.LaunchPower);
    if (a.Revive != b.Revive) SetSettingBool("funpistol", "revive", a.Revive);
    if (a.SpawnItem != b.SpawnItem) SetSettingBool("funpistol", "spawn_item", a.SpawnItem);
    if (a.AmmoId != b.AmmoId) SetSetting("funpistol", "item", ZString(a.AmmoId));
    if (a.AmmoName != b.AmmoName) SetSetting("funpistol", "item_name", ZString(a.AmmoName));
    if (a.SpawnCount != b.SpawnCount) SetSettingInt("funpistol", "item_count", a.SpawnCount);
    if (a.Teleport != b.Teleport) SetSettingBool("funpistol", "teleport", a.Teleport);
    if (a.NoReload != b.NoReload) SetSettingBool("funpistol", "no_reload", a.NoReload);
    if (a.RapidFire != b.RapidFire) SetSettingBool("funpistol", "rapid_fire", a.RapidFire);
    if (a.PerfectAim != b.PerfectAim) SetSettingBool("funpistol", "perfect_aim", a.PerfectAim);

    m_FunSaved = m_Fun;
    m_FunDirty = false;
}

void ItemSpawner::PublishFun() {
    FunFast s_Fast;
    s_Fast.NoReload = m_Fun.NoReload;
    s_Fast.RapidFire = m_Fun.RapidFire;
    s_Fast.PerfectAim = m_Fun.PerfectAim;
    s_Fast.HasBody = !m_Fun.BodyId.empty();

    if (s_Fast.HasBody) {
        s_Fast.Body = ZRepositoryID(ZString(m_Fun.BodyId));
    }

    FunShot s_Shot;
    s_Shot.Config = m_Fun;
    s_Shot.HasAmmo = !m_Fun.AmmoId.empty();

    if (s_Shot.HasAmmo) {
        s_Shot.Ammo = ZRepositoryID(ZString(m_Fun.AmmoId));
    }

    {
        std::lock_guard s_Lock(m_FunMutex);

        m_FunFast = s_Fast;
        m_FunShot = s_Shot;
    }

    // Without a gun picked there is nothing for the hooks to do.
    m_FunEnabled = m_Fun.Enabled && s_Fast.HasBody;
}

ItemSpawner::FunFast ItemSpawner::GetFunFast() {
    std::lock_guard s_Lock(m_FunMutex);

    return m_FunFast;
}

bool ItemSpawner::IsFunWeapon(ZHM5ItemWeapon* p_Weapon, const FunFast& p_Fun) {
    if (!p_Weapon || !p_Fun.HasBody || !p_Weapon->m_pItemConfigDescriptor) {
        return false;
    }

    return p_Weapon->m_pItemConfigDescriptor->m_ItemID == p_Fun.Body;
}

void ItemSpawner::OnFrameUpdate(const SGameUpdateEvent&) {
    if (!m_FunShotPending.exchange(false)) {
        return;
    }

    // Shotguns and bursts fire several projectiles at once: one Fun Pistol shot for all of them.
    const auto s_Now = std::chrono::steady_clock::now();

    if (s_Now - m_LastFunShot < std::chrono::milliseconds(60)) {
        return;
    }

    m_LastFunShot = s_Now;

    FunShot s_Shot;

    {
        std::lock_guard s_Lock(m_FunMutex);

        s_Shot = m_FunShot;
    }

    if (s_Shot.Config.Enabled) {
        DoFunShot(s_Shot);
    }
}

void ItemSpawner::DoFunShot(const FunShot& p_Shot) {
    const Spawner::FunConfig& s_Fun = p_Shot.Config;

    auto s_LocalHitman = SDK()->GetLocalPlayer();

    if (!s_LocalHitman) {
        return;
    }

    const auto s_HitmanSpatialEntity = s_LocalHitman.m_entityRef.QueryInterface<ZSpatialEntity>();
    const auto s_Camera = Functions::GetCurrentCamera->Call();

    if (!s_HitmanSpatialEntity || !s_Camera || !Globals::CollisionManager || !*Globals::CollisionManager) {
        return;
    }

    // Find what is under the crosshair: a ray from the camera, straight ahead.
    const SMatrix s_CameraMatrix = s_Camera->GetObjectToWorldMatrix();
    const float4 s_Direction = float4(
        -s_CameraMatrix.ZAxis.x, -s_CameraMatrix.ZAxis.y, -s_CameraMatrix.ZAxis.z, 0.f
    );

    float4 s_From = s_CameraMatrix.Trans;
    const float4 s_To = s_CameraMatrix.Trans + s_Direction * 500.f;

    // The camera sits behind 47, so the ray can touch him first. If it does, try again from just past him.
    ZRayQueryOutput s_Outputs[3] {};
    ZRayQueryOutput* s_Hit = nullptr;
    ZEntityRef s_HitParent;

    for (auto& s_Output : s_Outputs) {
        ZRayQueryInput s_RayInput {
            .m_vFrom = s_From,
            .m_vTo = s_To,
        };

        if (!(*Globals::CollisionManager)->RayCastClosestHit(s_RayInput, &s_Output)) {
            break;
        }

        if (!s_Output.m_pBlockingSpatialEntity.m_pInterfaceRef) {
            break;
        }

        const ZEntityRef s_Parent = s_Output.m_pBlockingSpatialEntity.m_entityRef.GetLogicalParent();

        if (s_Parent == s_LocalHitman.m_entityRef ||
            s_Output.m_pBlockingSpatialEntity.m_entityRef == s_LocalHitman.m_entityRef) {
            s_From = s_Output.m_vPosition + s_Direction * 0.75f;
            continue;
        }

        s_Hit = &s_Output;
        s_HitParent = s_Parent;
        break;
    }

    if (!s_Hit) {
        return;
    }

    // ---- the person that was hit
    if (ZActor* s_Actor = s_HitParent.QueryInterface<ZActor>()) {
        IActor* s_ActorState = s_Actor;

        const bool s_IsDead = s_ActorState->IsDead();
        const bool s_IsDown = s_IsDead || s_ActorState->IsPacified();

        if (s_Fun.Revive && s_IsDown) {
            Functions::ZActor_ReviveActor->Call(s_Actor);
        }
        else {
            if (s_Fun.Kill && !s_IsDead) {
                TEntityRef<IItem> s_Item;
                TEntityRef<ZSetpieceEntity> s_SetPieceEntity;

                Functions::ZActor_KillActor->Call(
                    s_Actor, s_Item, s_SetPieceEntity, DamageEventFor(s_Fun.KillStyle),
                    EDeathBehavior::eDB_IMPACT_ANIM
                );
            }

            if (s_Fun.Launch && s_Actor->m_pRagdollHandler) {
                Functions::ZHM5BaseCharacter_ActivateRagdoll->Call(s_Actor, true);

                // pelvis = 1
                Functions::ZRagdollHandler_ApplyImpulseOnRagdoll->Call(
                    s_Actor->m_pRagdollHandler, {},
                    s_Direction * s_Fun.LaunchPower + float4 { 0.f, 0.f, s_Fun.LaunchPower * 0.45f, 0.f }, 1, false
                );
            }
        }
    }

    // ---- the place that was hit
    if (s_Fun.SpawnItem && p_Shot.HasAmmo) {
        // A little off the surface, so the item doesn't end up inside the wall or floor.
        float4 s_Position = s_Hit->m_vPosition + s_Hit->m_vNormal * 0.2f;
        s_Position.w = 1.f;

        SMatrix s_At = s_HitmanSpatialEntity->GetObjectToWorldMatrix();
        s_At.Trans = s_Position;

        for (int i = 0; i < s_Fun.SpawnCount; ++i) {
            if (!SpawnInWorld(p_Shot.Ammo, s_At)) {
                break;
            }
        }
    }

    if (s_Fun.Teleport) {
        SMatrix s_WorldMatrix = s_HitmanSpatialEntity->GetObjectToWorldMatrix();

        s_WorldMatrix.Trans = s_Hit->m_vPosition;

        s_HitmanSpatialEntity->SetObjectToWorldMatrixFromEditor(s_WorldMatrix);
    }
}

DEFINE_PLUGIN_DETOUR(ItemSpawner, bool, OnFireProjectiles, ZHM5ItemWeapon* th, bool bMayStartSound) {
    if (!m_FunEnabled) {
        return { HookAction::Continue() };
    }

    const auto s_LocalHitman = SDK()->GetLocalPlayer();

    if (!s_LocalHitman) {
        return { HookAction::Continue() };
    }

    if (th->m_pOwner != s_LocalHitman.m_entityRef) {
        return { HookAction::Continue() };
    }

    const FunFast s_Fun = GetFunFast();

    if (!IsFunWeapon(th, s_Fun)) {
        return { HookAction::Continue() };
    }

    bool s_Result = p_Hook->CallOriginal(th, bMayStartSound);

    if (s_Fun.PerfectAim) {
        th->m_fPrecisionFactor = 0.f;
    }

    if (s_Result) {
        // The rest happens on the next game frame, not in the middle of the gun firing.
        m_FunShotPending = true;
    }

    return { HookAction::Return(), s_Result };
}

DEFINE_PLUGIN_DETOUR(ItemSpawner, void, OnSetBulletsInMagazine, IFirearm* th, int32_t nBullets) {
    if (!m_FunEnabled) {
        return { HookAction::Continue() };
    }

    const auto s_LocalHitman = SDK()->GetLocalPlayer();

    if (!s_LocalHitman) {
        return { HookAction::Continue() };
    }

    ZHM5ItemWeapon* s_HM5ItemWeapon = static_cast<ZHM5ItemWeapon*>(th);

    if (s_HM5ItemWeapon->m_pOwner != s_LocalHitman.m_entityRef) {
        return { HookAction::Continue() };
    }

    const FunFast s_Fun = GetFunFast();

    if (!s_Fun.NoReload || !IsFunWeapon(s_HM5ItemWeapon, s_Fun)) {
        return { HookAction::Continue() };
    }

    if (s_HM5ItemWeapon->m_nBulletsFired == s_HM5ItemWeapon->m_nBulletsToFire) {
        s_HM5ItemWeapon->m_nBulletsFired = 0;
    }

    if (nBullets != 0) {
        return { HookAction::Continue() };
    }

    // The magazine just ran dry: fill it up again instead.
    nBullets = s_HM5ItemWeapon->GetMagazineCapacity();

    p_Hook->CallOriginal(th, nBullets);

    return { HookAction::Return() };
}

DEFINE_PLUGIN_DETOUR(ItemSpawner, bool, OnIsFiring, IFirearm* th) {
    if (!m_FunEnabled) {
        return { HookAction::Continue() };
    }

    const auto s_LocalHitman = SDK()->GetLocalPlayer();

    if (!s_LocalHitman) {
        return { HookAction::Continue() };
    }

    ZHM5ItemWeapon* s_HM5ItemWeapon = static_cast<ZHM5ItemWeapon*>(th);

    if (s_HM5ItemWeapon->m_pOwner != s_LocalHitman.m_entityRef) {
        return { HookAction::Continue() };
    }

    const FunFast s_Fun = GetFunFast();

    if (!s_Fun.RapidFire || !IsFunWeapon(s_HM5ItemWeapon, s_Fun)) {
        return { HookAction::Continue() };
    }

    s_HM5ItemWeapon->m_tLastShootTime = ZGameTime {};

    return { HookAction::Continue() };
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
