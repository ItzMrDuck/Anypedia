// Local test + preview for the Item Spawner menu. Runs the real UI code with a
// headless Dear ImGui, clicks through it, checks the results and writes PNG-able
// images (PPM) using a tiny software rasterizer. Not part of the mod itself.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "imgui.h"

#include "SpawnerCore.h"
#include "SpawnerUI.h"

static std::map<std::string, ImVec2> g_Probes;

namespace Spawner {
    void TestProbe(const std::string& p_Tag) {
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        g_Probes[p_Tag] = ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    }
}

static int g_Failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++g_Failures; } } while (0)

// ------------------------------------------------------------ software rasterizer
struct Frame {
    int W, H;
    std::vector<float> Px; // rgb
};

static void Rasterize(const ImDrawData* dd, Frame& fb, const unsigned char* tex, int tw, int th) {
    for (const ImDrawList* dl : dd->CmdLists) {
        const ImDrawVert* vtx = dl->VtxBuffer.Data;
        const ImDrawIdx* idx = dl->IdxBuffer.Data;

        for (const ImDrawCmd& cmd : dl->CmdBuffer) {
            if (cmd.UserCallback) continue;

            const int cx0 = std::max(0, (int) cmd.ClipRect.x), cy0 = std::max(0, (int) cmd.ClipRect.y);
            const int cx1 = std::min(fb.W, (int) cmd.ClipRect.z), cy1 = std::min(fb.H, (int) cmd.ClipRect.w);

            for (unsigned e = 0; e + 2 < cmd.ElemCount; e += 3) {
                const ImDrawVert& v0 = vtx[cmd.VtxOffset + idx[cmd.IdxOffset + e]];
                const ImDrawVert& v1 = vtx[cmd.VtxOffset + idx[cmd.IdxOffset + e + 1]];
                const ImDrawVert& v2 = vtx[cmd.VtxOffset + idx[cmd.IdxOffset + e + 2]];

                const float area = (v1.pos.x - v0.pos.x) * (v2.pos.y - v0.pos.y) -
                    (v2.pos.x - v0.pos.x) * (v1.pos.y - v0.pos.y);
                if (area == 0.0f) continue;

                const int x0 = std::max(cx0, (int) std::floor(std::min({ v0.pos.x, v1.pos.x, v2.pos.x })));
                const int x1 = std::min(cx1, (int) std::ceil(std::max({ v0.pos.x, v1.pos.x, v2.pos.x })));
                const int y0 = std::max(cy0, (int) std::floor(std::min({ v0.pos.y, v1.pos.y, v2.pos.y })));
                const int y1 = std::min(cy1, (int) std::ceil(std::max({ v0.pos.y, v1.pos.y, v2.pos.y })));

                for (int y = y0; y < y1; ++y) {
                    for (int x = x0; x < x1; ++x) {
                        // 2x2 supersampling for smoother edges
                        float cov = 0, r = 0, g = 0, b = 0, a = 0;

                        for (int s = 0; s < 4; ++s) {
                            const float px = x + 0.25f + 0.5f * (s & 1), py = y + 0.25f + 0.5f * (s >> 1);
                            const float w0 = ((v1.pos.x - px) * (v2.pos.y - py) - (v2.pos.x - px) * (v1.pos.y - py)) / area;
                            const float w1 = ((v2.pos.x - px) * (v0.pos.y - py) - (v0.pos.x - px) * (v2.pos.y - py)) / area;
                            const float w2 = 1.0f - w0 - w1;
                            if (w0 < 0 || w1 < 0 || w2 < 0) continue;

                            const float u = w0 * v0.uv.x + w1 * v1.uv.x + w2 * v2.uv.x;
                            const float v = w0 * v0.uv.y + w1 * v1.uv.y + w2 * v2.uv.y;
                            const int tx = std::min(tw - 1, std::max(0, (int) (u * tw)));
                            const int ty = std::min(th - 1, std::max(0, (int) (v * th)));
                            const unsigned char* t = tex + (ty * tw + tx) * 4;

                            float c[4];
                            for (int k = 0; k < 4; ++k) {
                                const float c0 = (v0.col >> (8 * k)) & 0xFF, c1 = (v1.col >> (8 * k)) & 0xFF,
                                    c2 = (v2.col >> (8 * k)) & 0xFF;
                                c[k] = (w0 * c0 + w1 * c1 + w2 * c2) / 255.0f * (t[k] / 255.0f);
                            }

                            r += c[0]; g += c[1]; b += c[2]; a += c[3];
                            cov += 1;
                        }

                        if (cov == 0) continue;

                        const float alpha = a / 4.0f; // uncovered samples count as transparent
                        const float n = 1.0f / cov;
                        float* p = &fb.Px[(y * fb.W + x) * 3];
                        p[0] = p[0] * (1 - alpha) + r * n * alpha;
                        p[1] = p[1] * (1 - alpha) + g * n * alpha;
                        p[2] = p[2] * (1 - alpha) + b * n * alpha;
                    }
                }
            }
        }
    }
}

static void SavePPM(const Frame& fb, const std::string& path) {
    std::ofstream f(path, std::ios::binary);
    f << "P6\n" << fb.W << " " << fb.H << "\n255\n";
    for (float v : fb.Px) f.put((char) (unsigned char) std::min(255.0f, std::max(0.0f, v * 255.0f)));
}

// ------------------------------------------------------------ fake game data
static std::vector<Spawner::RawItem> FakeRepository() {
    struct Proto { const char* icon; const char* type; const char* name; };

    const Proto protos[] = {
        { "melee", "eCC_Knife", "Kitchen Knife" }, { "melee", "eCC_Knife", "Combat Knife" },
        { "melee", "eCC_Katana", "Katana" }, { "melee", "eCC_Hammer", "Hammer" },
        { "melee", "eCC_FireExtinguisher_01", "Fire Extinguisher" }, { "melee", "eCC_Wrench", "Wrench" },
        { "melee", "eCC_Screwdriver", "Screwdriver" }, { "melee", "eCC_Crowbar", "Crowbar" },
        { "pistol", "eGun_ICA19", "ICA19" }, { "pistol", "eGun_ICA19", "ICA19 Silverballer" },
        { "pistol", "eGun_Bartoli75", "Bartoli 75R" }, { "pistol", "eGun_Krugermeier", "Krugermeier 2-2" },
        { "sniperrifle", "eSniper_Jaeger7", "Jaeger 7" }, { "sniperrifle", "eSniper_Sieger300", "Sieger 300 Ghost" },
        { "assaultrifle", "eRifle_TAC4", "TAC-4 AR Auto" }, { "smg", "eSMG_DAK", "DAK X2" },
        { "shotgun", "eShotgun_Enram", "Enram HV" }, { "explosives", "eDetonator_RubberDuck", "Explosive Rubber Duck" },
        { "explosives", "eDetonator_Breaching", "Breaching Charge" }, { "explosives", "eOther_Mine", "Proximity Mine" },
        { "remote", "eDetonator_Remote", "Remote Detonator" }, { "tool", "eOther_Lockpick", "Lockpick" },
        { "tool", "eOther_Keycard_Hacker", "Electronic Key Hacker" }, { "tool", "eOther_Camera", "Camera" },
        { "distraction", "eOther_Coin", "Coin" }, { "distraction", "eOther_AudioDistraction", "ICA Audio Distraction" },
        { "poison", "eSyringe_Lethal", "Lethal Syringe" }, { "poison", "eSyringe_Sedative", "Sedative Syringe" },
        { "poison", "eOther_PoisonVial_Emetic", "Emetic Poison Vial" }, { "key", "eOther_Keycard_A", "Keycard" },
        { "key", "eOther_Key", "Basement Key" }, { "suitcase", "eSuitcase_ICA", "ICA Briefcase" },
        { "container", "eOther_Container", "Stash Crate" }, { "questitem", "eOther_GenericPickup", "USB Stick" },
        { "questitem", "eOther_GenericPickup", "Evidence File" }, { "", "eCC_Brick", "Brick" },
        { "INVALID_CATEGORY_ICON", "eOther_GenericPickup", "Mystery Prop" }, { "", "", "Untyped Thing" },
        { "", "eItemAmmo", "Ammo Box" },
        { "pistol", "eGun_Dart_Tranq", "Kalmer 1 - Tranquilizer" }, { "pistol", "eGun_Dart_Emetic", "Sieker 1" },
    };

    std::vector<Spawner::RawItem> raw;
    unsigned seed = 12345;

    for (int i = 0; i < 2600; ++i) {
        const Proto& p = protos[i % (sizeof(protos) / sizeof(protos[0]))];
        seed = seed * 1664525u + 1013904223u;

        char id[64];
        std::snprintf(
            id, sizeof(id), "%08x-%04x-%04x-%04x-%012x", seed, (seed >> 3) & 0xffff, (seed >> 7) & 0xffff,
            (seed >> 11) & 0xffff, i
        );

        std::string name = p.name;
        if (i >= 41) name += " Mk " + std::to_string(i / 41);
        if (i % 500 == 7) name = ""; // unnamed entries exist in the real data too

        raw.push_back({ id, name, p.type, p.icon });
    }

    raw.push_back(raw[5]); // duplicate id must be ignored
    raw.push_back({ "", "No id", "eCC_Knife", "melee" }); // no id must be ignored
    return raw;
}

// ------------------------------------------------------------ the test run
int main(int argc, char** argv) {
    const std::string outDir = argc > 1 ? argv[1] : ".";
    const int W = argc > 3 ? std::atoi(argv[2]) : 1920, H = argc > 3 ? std::atoi(argv[3]) : 1080;

    // --- pure logic checks
    CHECK(Spawner::CategoryNameFor("melee", "eCC_Knife") == "Melee");
    CHECK(Spawner::CategoryNameFor("SniperRifle", "") == "Sniper Rifles");
    CHECK(Spawner::CategoryNameFor("", "eCC_Brick") == "Melee");
    CHECK(Spawner::CategoryNameFor("INVALID_CATEGORY_ICON", "eOther_GenericPickup") == "Other");
    CHECK(Spawner::CategoryNameFor("", "eOther_Keycard_A") == "Keys & Keycards");
    CHECK(Spawner::CategoryNameFor("somethingnew", "") == "Somethingnew");
    CHECK(Spawner::CategoryNameFor("", "") == "Other");
    CHECK(Spawner::SubCategoryNameFor("eCC_FireExtinguisher_01") == "Fire Extinguisher");
    CHECK(Spawner::SubCategoryNameFor("eCC_Knife") == "Knife");
    CHECK(Spawner::SubCategoryNameFor("eOther_Keycard_A") == "Keycard A");
    CHECK(Spawner::SubCategoryNameFor("eItemAmmo") == "Item Ammo");
    CHECK(Spawner::SubCategoryNameFor("eGun_ICA19") == "ICA");
    CHECK(Spawner::SubCategoryNameFor("") == "General");
    CHECK(Spawner::MatchesQuery("explosive rubber duck explosives", "duck rub"));
    CHECK(!Spawner::MatchesQuery("explosive rubber duck", "duck goose"));
    CHECK(Spawner::MatchesQuery("anything", "   "));
    CHECK(Spawner::Catalog::SplitIds("a1b2-3c, ,zz-not-hex,  DEAD-beef ,").size() == 2);
    CHECK(Spawner::Catalog::JoinIds({ "a", "", "b" }) == "a,b");

    Spawner::Catalog catalog;
    std::vector<Spawner::RawItem> raw = FakeRepository();
    const std::string favA = raw[3].Id, favB = raw[40].Id;
    catalog.Build(raw, { favB, "ffffffff-0000-0000-0000-000000000000", favA, favB });

    CHECK(catalog.Items.size() == 2600);
    CHECK(catalog.Favorites.size() == 2);
    CHECK(catalog.Items[catalog.Favorites[0]].Id == favB);
    CHECK(catalog.FavoriteIds().size() == 3); // the unknown id is kept
    CHECK(catalog.Categories.back().Name == "Other");
    for (size_t i = 1; i < catalog.Items.size(); ++i) {
        const bool unnamedA = catalog.Items[i - 1].Name.rfind("(no name)", 0) == 0;
        const bool unnamedB = catalog.Items[i].Name.rfind("(no name)", 0) == 0;
        CHECK(!unnamedA || unnamedB); // unnamed entries come last
        if (unnamedA == unnamedB) {
            CHECK(Spawner::ToLower(catalog.Items[i - 1].Name) <= Spawner::ToLower(catalog.Items[i].Name));
        }
    }
    CHECK(catalog.Items.back().Name.rfind("(no name)", 0) == 0);
    size_t inCats = 0, inSubs = 0;
    for (const auto& c : catalog.Categories) {
        inCats += c.Items.size();
        for (const auto& s : c.Subs) inSubs += s.Items.size();
        for (int idx : c.Items) CHECK(&catalog.Categories[catalog.Items[idx].Category] == &c);
    }
    CHECK(inCats == catalog.Items.size() && inSubs == catalog.Items.size());
    std::printf("catalog: %zu items, %zu categories:", catalog.Items.size(), catalog.Categories.size());
    for (const auto& c : catalog.Categories) std::printf(" %s(%zu/%zu)", c.Name.c_str(), c.Items.size(), c.Subs.size());
    std::printf("\n");

    // --- UI run
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2((float) W, (float) H);
    io.DeltaTime = 1.0f / 60.0f;

    // Same fonts idea as the SDK: Roboto 28 px, scaled with the screen height.
    static const ImWchar textRanges[] = { 0x0020, 0x00FF, 0x2010, 0x2027, 0 };
    static const ImWchar starRanges[] = { 0x2605, 0x2606, 0 };
    const char* roboto = "/usr/share/fonts/truetype/google-fonts/ofl/roboto/Roboto[wdth,wght].ttf";
    ImFont* body = io.Fonts->AddFontFromFileTTF(roboto, 28.0f, nullptr, textRanges);
    ImFontConfig merge;
    merge.MergeMode = true;
    io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 26.0f, &merge, starRanges);
    if (!body) body = io.Fonts->AddFontDefault();
    io.FontDefault = body;
    io.FontGlobalScale = H / 1800.0f;

    unsigned char* tex;
    int tw, th;
    io.Fonts->GetTexDataAsRGBA32(&tex, &tw, &th);

    // The SDK's own style values (so the preview matches the game).
    ImGuiStyle& st = ImGui::GetStyle();
    st.ChildRounding = st.FrameRounding = st.GrabRounding = st.PopupRounding = st.ScrollbarRounding = 0;
    st.TabRounding = st.WindowRounding = 0;
    st.WindowBorderSize = st.ChildBorderSize = st.PopupBorderSize = st.FrameBorderSize = 0;
    st.WindowPadding = ImVec2(12, 12);
    st.FramePadding = ImVec2(6, 6);
    st.CellPadding = ImVec2(6, 3);
    st.ItemSpacing = ImVec2(10, 6);
    st.ItemInnerSpacing = ImVec2(10, 10);
    st.IndentSpacing = 34;
    st.ScrollbarSize = 12;
    st.GrabMinSize = 12;

    Spawner::UiState ui;
    Spawner::FunConfig fun;
    Spawner::UiIcons icons;
    icons.Star = "\xE2\x98\x85";      // black star
    icons.StarEmpty = "\xE2\x98\x86"; // white star
    Spawner::UiFonts fonts;
    bool open = true;

    Spawner::UiResult last;
    int shot = 0;
    int funChanges = 0;

    auto frame = [&](bool save, const char* name) {
        g_Probes.clear();
        ImGui::NewFrame();
        Spawner::UiResult res;
        Spawner::PushTheme();
        Spawner::DrawWindow(catalog, ui, fun, icons, fonts, &open, "Load into a mission first.", res);
        Spawner::PopTheme();
        ImGui::Render();
        if (res.SpawnItem >= 0 || res.FavoritesChanged || res.GiveFunPistol) last = res;
        if (res.FunChanged) ++funChanges;

        if (save) {
            Frame fb { W, H, std::vector<float>((size_t) W * H * 3) };
            // dark "game" backdrop so the window is judged against something
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                float* p = &fb.Px[((size_t) y * W + x) * 3];
                p[0] = 0.16f + 0.10f * y / H; p[1] = 0.19f + 0.08f * x / W; p[2] = 0.20f;
            }
            Rasterize(ImGui::GetDrawData(), fb, tex, tw, th);
            char path[512];
            std::snprintf(path, sizeof(path), "%s/%02d_%s.ppm", outDir.c_str(), ++shot, name);
            SavePPM(fb, path);
        }
    };

    auto settle = [&](int n = 3) { for (int i = 0; i < n; ++i) frame(false, ""); };

    auto click = [&](const std::string& tag) {
        settle(2);
        if (!g_Probes.count(tag)) { std::printf("FAIL: nothing drawn for '%s'\n", tag.c_str()); ++g_Failures; return; }
        const ImVec2 p = g_Probes[tag];
        io.AddMousePosEvent(p.x, p.y);
        frame(false, "");
        io.AddMouseButtonEvent(0, true);
        frame(false, "");
        io.AddMouseButtonEvent(0, false);
        frame(false, "");
        settle(2);
    };

    settle(4);
    frame(true, "all_items");
    CHECK(ui.Shown.size() == catalog.Items.size());

    // Click a category: it unfolds into sub categories.
    last = {};
    click("cat:Melee");
    CHECK(ui.View == 2 && ui.ViewCategory == "Melee" && ui.ViewSub.empty());
    CHECK(g_Probes.count("sub:Knife") == 1);
    CHECK(g_Probes.count("sub:ICA") == 0); // other categories stay folded
    const Spawner::Category* melee = nullptr;
    for (const auto& c : catalog.Categories) if (c.Name == "Melee") melee = &c;
    CHECK(melee && ui.Shown.size() == melee->Items.size());
    frame(true, "category");

    // Click a sub category.
    click("sub:Knife");
    CHECK(ui.ViewSub == "Knife");
    CHECK(!ui.Shown.empty());
    for (int idx : ui.Shown) CHECK(catalog.Items[idx].RawType == "eCC_Knife");
    frame(true, "sub_category");

    // Click the first item: asks for a spawn, favorites untouched.
    last = {};
    const int firstShown = ui.Shown[0];
    click("row:0");
    CHECK(last.SpawnItem == firstShown && last.Count == 1 && !last.DropInWorld && !last.FavoritesChanged);

    // Click the star of the second item: favorite added, nothing spawned.
    last = {};
    int starRow = 1;
    while (catalog.Items[ui.Shown[starRow]].Favorite) ++starRow; // first row that is not a favorite yet
    const int second = ui.Shown[starRow];
    const size_t favBefore = catalog.Favorites.size();
    click("star:" + std::to_string(starRow));
    CHECK(last.FavoritesChanged && last.SpawnItem == -1);
    CHECK(catalog.Items[second].Favorite && catalog.Favorites.size() == favBefore + 1);
    Spawner::SetStatus(ui, "Gave you 1 x " + catalog.Items[firstShown].Name, false);
    frame(true, "favorite_added");

    // "Drop at my feet" + amount.
    click("drop");
    CHECK(ui.DropInWorld);
    ui.Count = 99;
    settle(2);
    CHECK(ui.Count == 20);
    ui.Count = 3;
    last = {};
    click("row:0");
    CHECK(last.SpawnItem == firstShown && last.Count == 3 && last.DropInWorld);

    // Favorites view.
    click("favorites");
    CHECK(ui.View == 0 && ui.Shown.size() == catalog.Favorites.size());
    frame(true, "favorites");

    // Remove a favorite from inside the favorites view.
    last = {};
    const int favFirst = ui.Shown[0];
    click("star:0");
    CHECK(last.FavoritesChanged && !catalog.Items[favFirst].Favorite);
    settle(2);
    CHECK(ui.Shown.size() == catalog.Favorites.size());

    // Search looks through everything, whatever is selected on the left.
    click("search");
    for (const char* c = "rubber duck"; *c; ++c) io.AddInputCharacter((unsigned) *c);
    settle(4);
    CHECK(std::string(ui.Search) == "rubber duck");
    CHECK(!ui.Shown.empty());
    for (int idx : ui.Shown) CHECK(catalog.Items[idx].Name.find("Rubber Duck") != std::string::npos);
    frame(true, "search");

    // Clear button.
    click("clear");
    CHECK(ui.Search[0] == '\0');

    // Search with no hits.
    click("search");
    for (const char* c = "zzzz"; *c; ++c) io.AddInputCharacter((unsigned) *c);
    settle(4);
    CHECK(ui.Shown.empty());
    frame(true, "search_nothing");
    click("clear");

    // All items again; favorites survive a rebuild (new level).
    click("all");
    CHECK(ui.View == 1 && ui.Shown.size() == catalog.Items.size());
    const std::vector<std::string> keep = catalog.FavoriteIds();
    catalog.Clear();
    settle(2);
    frame(true, "empty");
    catalog.Build(FakeRepository(), keep);
    settle(2);
    CHECK(catalog.FavoriteIds() == keep);
    CHECK(ui.Shown.size() == catalog.Items.size());

    // A category that vanished falls back to "All items".
    ui.View = 2; ui.ViewCategory = "Does Not Exist"; ui.ViewSub = "Nope";
    settle(2);
    CHECK(ui.View == 1);

    // ---------------- Fun Pistol tab
    // A default gun was picked from the pistols when the items loaded.
    CHECK(!fun.BodyId.empty());
    CHECK(catalog.IsGun(catalog.FindById(fun.BodyId)));
    CHECK(fun.BodyName.find("ICA19") != std::string::npos);
    CHECK(ui.SedativeGun >= 0 && catalog.Items[ui.SedativeGun].Name.find("Kalmer") != std::string::npos);
    CHECK(ui.EmeticGun >= 0 && catalog.Items[ui.EmeticGun].Name.find("Sieker") != std::string::npos);

    click("tab:fun");
    CHECK(ui.Tab == 1);
    frame(true, "fun_pistol_off");

    funChanges = 0;
    click("fun:on");
    CHECK(fun.Enabled && funChanges == 1);
    click("fun:kill");
    click("fun:launch");
    click("fun:teleport");
    click("fun:rapid");
    click("fun:aim");
    CHECK(fun.Kill && fun.Launch && fun.Teleport && fun.RapidFire && fun.PerfectAim && fun.NoReload && !fun.Revive);
    CHECK(funChanges == 6);

    // "Give it to me" asks the game side for the gun and changes no settings.
    last = {};
    funChanges = 0;
    click("fun:give");
    CHECK(last.GiveFunPistol && last.SpawnItem == -1 && funChanges == 0);

    // Sedative dart gun quick button.
    click("fun:sedative");
    CHECK(fun.BodyName.find("Kalmer") != std::string::npos && funChanges == 1);
    click("fun:emetic");
    CHECK(fun.BodyName.find("Sieker") != std::string::npos);

    // Pick what it fires: jumps to the item list, a click picks instead of spawning.
    click("fun:pickammo");
    CHECK(ui.Pick == 2 && ui.Tab == 0);
    frame(true, "picking_ammo");
    for (const char* c = "rubber duck"; *c; ++c) io.AddInputCharacter((unsigned) *c);
    click("search");
    for (const char* c = "rubber duck"; *c; ++c) io.AddInputCharacter((unsigned) *c);
    settle(4);
    last = {};
    const int duck = ui.Shown.empty() ? -1 : ui.Shown[0];
    CHECK(duck >= 0);
    click("row:0");
    CHECK(last.SpawnItem == -1);                       // nothing was spawned
    CHECK(duck >= 0 && fun.AmmoId == catalog.Items[duck].Id && fun.SpawnItem);
    CHECK(ui.Pick == 0 && ui.Tab == 1);                // back on the Fun Pistol tab
    frame(true, "fun_pistol_on");

    // Pick the gun: opens the pistols, cancel leaves everything as it was.
    const std::string bodyBefore = fun.BodyId;
    click("fun:pickbody");
    CHECK(ui.Pick == 1 && ui.Tab == 0 && ui.ViewCategory == "Pistols" && ui.Search[0] == '\0');
    click("pick_cancel");
    CHECK(ui.Pick == 0 && ui.Tab == 1 && fun.BodyId == bodyBefore);
    click("fun:pickbody");
    const int newBody = ui.Shown[2];
    click("row:2");
    CHECK(fun.BodyId == catalog.Items[newBody].Id && ui.Tab == 1 && ui.Pick == 0);

    // After a level change the saved ids get their names back.
    fun.BodyName = "stale";
    fun.AmmoName = "stale";
    const std::vector<std::string> keep2 = catalog.FavoriteIds();
    catalog.Clear();
    settle(2);
    catalog.Build(FakeRepository(), keep2);
    settle(2);
    CHECK(fun.BodyName == catalog.Items[catalog.FindById(fun.BodyId)].Name);
    CHECK(fun.AmmoName.find("Rubber Duck") != std::string::npos);

    // Back to the items tab: a click spawns again.
    click("tab:items");
    click("clear");
    click("all");
    last = {};
    click("row:0");
    CHECK(last.SpawnItem == ui.Shown[0]);

    // Closing the window.
    open = false;
    settle(2);

    ImGui::DestroyContext();
    std::printf(g_Failures ? "%d CHECK(S) FAILED\n" : "all checks passed\n", g_Failures);
    return g_Failures ? 1 : 0;
}
