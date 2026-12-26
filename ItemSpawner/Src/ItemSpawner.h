// Item Spawner for HITMAN World of Assassination
// A mod menu with one job: find any item and spawn it.
//
// This file is the part that talks to the game through ZHMModSDK
// (https://github.com/OrfeasZ/ZHMModSDK). The way items are read from the
// game's repository and handed to the player follows the SDK's "Assets" mod.
//
// License: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "IPluginInterface.h"

#include "Glacier/ZResource.h"

#include "SpawnerCore.h"
#include "SpawnerUI.h"

class ItemSpawner : public IPluginInterface {
public:
    void Init() override;
    void OnDrawMenu() override;
    void OnDrawUI(bool p_HasFocus) override;

private:
    DECLARE_PLUGIN_DETOUR(ItemSpawner, void, OnClearScene, ZEntitySceneContext* th, bool p_FullyUnloadScene);

    // Reads every item out of the game's repository. Returns false if it isn't loaded yet.
    bool LoadCatalog();
    void SaveFavorites();

    static bool GiveToPlayer(const ZRepositoryID& p_RepositoryId);
    static bool DropAtPlayer(const ZRepositoryID& p_RepositoryId);

    // Forgets the item list and lets go of the repository. Call with m_Mutex held.
    void ResetCatalog();

    bool m_ShowWindow = true;

    // Guards everything below. The game thread only ever waits a moment for it
    // (see OnClearScene), so the game can never get stuck on this mod.
    std::recursive_timed_mutex m_Mutex;
    std::atomic<bool> m_ResetPending { false };
    TResourcePtr<ZTemplateEntityFactory> m_RepositoryResource;
    Spawner::Catalog m_Catalog;
    Spawner::UiState m_Ui;
    std::vector<std::string> m_FavoriteIds;
};

DECLARE_ZHM_PLUGIN(ItemSpawner)
