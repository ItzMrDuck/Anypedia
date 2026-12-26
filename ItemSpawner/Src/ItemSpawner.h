// Item Spawner for HITMAN World of Assassination
// A mod menu with two jobs: find any item and spawn it, and the Fun Pistol.
//
// This file is the part that talks to the game through ZHMModSDK
// (https://github.com/OrfeasZ/ZHMModSDK). Reading the game's item repository
// and spawning items follow the SDK's "Assets" mod; the Fun Pistol's weapon
// hooks follow its "Player" mod, its raycast and teleport follow "FreeCam",
// and knocking people over follows "Clumsy".
//
// License: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <vector>

#include "IPluginInterface.h"

#include "Glacier/ZMath.h"
#include "Glacier/ZResource.h"

#include "SpawnerCore.h"
#include "SpawnerUI.h"

class ItemSpawner : public IPluginInterface {
public:
    ~ItemSpawner() override;

    void Init() override;
    void OnEngineInitialized() override;
    void OnDrawMenu() override;
    void OnDrawUI(bool p_HasFocus) override;

private:
    DECLARE_PLUGIN_DETOUR(ItemSpawner, void, OnClearScene, ZEntitySceneContext* th, bool p_FullyUnloadScene);
    DECLARE_PLUGIN_DETOUR(ItemSpawner, bool, OnFireProjectiles, ZHM5ItemWeapon* th, bool bMayStartSound);
    DECLARE_PLUGIN_DETOUR(ItemSpawner, void, OnSetBulletsInMagazine, IFirearm* th, int32_t nBullets);
    DECLARE_PLUGIN_DETOUR(ItemSpawner, bool, OnIsFiring, IFirearm* th);

    // Runs on the game thread once per frame while playing.
    void OnFrameUpdate(const SGameUpdateEvent& p_UpdateEvent);

    // ---- item list
    // Reads every item out of the game's repository. Returns false if it isn't loaded yet.
    bool LoadCatalog();
    void SaveFavorites();

    // Forgets the item list and lets go of the repository. Call with m_Mutex held.
    void ResetCatalog();

    // Writes the item list next to the mod as a text file (once per game start),
    // so categories can be checked against what the game really has.
    void WriteItemList();

    static bool GiveToPlayer(const ZRepositoryID& p_RepositoryId);
    static bool DropAtPlayer(const ZRepositoryID& p_RepositoryId);
    static bool SpawnInWorld(const ZRepositoryID& p_RepositoryId, const SMatrix& p_At);

    // ---- Fun Pistol
    // The few things the weapon hooks need. They run very often, so this stays small.
    struct FunFast {
        bool NoReload = false;
        bool RapidFire = false;
        bool PerfectAim = false;
        bool HasBody = false;
        ZRepositoryID Body;
    };

    // Everything a Fun Pistol shot needs.
    struct FunShot {
        Spawner::FunConfig Config;
        bool HasAmmo = false;
        ZRepositoryID Ammo;
    };

    void LoadFunSettings();
    void SaveFunSettings();

    // Hands the menu's settings to the game thread. Call with m_Mutex held.
    void PublishFun();

    FunFast GetFunFast();
    static bool IsFunWeapon(ZHM5ItemWeapon* p_Weapon, const FunFast& p_Fun);
    void DoFunShot(const FunShot& p_Shot);

    bool m_ShowWindow = true;

    // Guards the menu's data below. The game thread only ever waits a moment for
    // it (see OnClearScene), so the game can never get stuck on this mod.
    std::recursive_timed_mutex m_Mutex;
    std::atomic<bool> m_ResetPending { false };
    TResourcePtr<ZTemplateEntityFactory> m_RepositoryResource;
    Spawner::Catalog m_Catalog;
    Spawner::UiState m_Ui;
    std::vector<std::string> m_FavoriteIds;
    Spawner::FunConfig m_Fun;
    Spawner::FunConfig m_FunSaved;
    bool m_FunDirty = false;
    std::chrono::steady_clock::time_point m_FunDirtySince {};
    bool m_ItemListWritten = false;

    // What the game thread reads. Guarded by m_FunMutex, which is only ever held
    // for a quick copy and never while calling into the game.
    std::mutex m_FunMutex;
    FunFast m_FunFast;
    FunShot m_FunShot;
    std::atomic<bool> m_FunEnabled { false };
    std::atomic<bool> m_FunShotPending { false };
    std::chrono::steady_clock::time_point m_LastFunShot {};
    bool m_FrameUpdateRegistered = false;
};

DECLARE_ZHM_PLUGIN(ItemSpawner)
