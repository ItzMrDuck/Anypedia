# Hitman Item Spawner

A mod menu for **HITMAN World of Assassination** with one job: find any item and spawn it.

- Search box that looks through every item
- Categories with sub categories, for when you don't know an item's name
- Favorites (click the star) that are remembered between sessions
- Give the item to yourself or drop it at your feet, one or several at a time
- Purple and black theme

This branch is separate from the Anypedia website, which lives on `main`.

## How it is put together

| Part | What it is |
| --- | --- |
| `ItemSpawner/Src/SpawnerCore.*` | Turns the game's item list into categories, sub categories, search and favorites |
| `ItemSpawner/Src/SpawnerUI.*` | The menu itself (Dear ImGui) |
| `ItemSpawner/Src/ItemSpawner.*` | Reads the items from the game and spawns them |
| `test/harness.cpp` | Runs the menu without the game, clicks through it and checks the results |
| `.github/workflows/build-item-spawner.yml` | Builds `ItemSpawner.dll` on GitHub's Windows machines |

The mod plugs into the game through [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) v4.2.1 by Orfeas Zafeiris and
contributors, which acts as its loader (like Fabric for a Minecraft mod). Reading the game's item repository and
handing items to the player follow that SDK's "Assets" mod.

## Building

Every push to this branch builds the mod. The result lands on the `hitman-item-spawner-build` branch and as a
download on the workflow run.

## License

GPL-3.0-or-later, see `LICENSE`. Not affiliated with or endorsed by IO Interactive. HITMAN is a trademark of
IO Interactive A/S.
