// Custom Patches - GML plugin (com.remarrow.patches).
//
// Adds patches to the kit station's patch menu.
//
// How the game does patches (read from BP_GearManagerComponent and WB_CustomizationCategoryDatabase):
// BP_GameInstance.Patches is a list of patch textures (39); the station's menu shows one button per entry.
// Picking one calls the gear manager's ApplyPatch(Type, Patch), which keeps a map patch slot -> texture.
// Building the outfit, each patch's ID is its texture's index in BP_GameInstance.Patches, and the outfit
// material reads that slice of /Game/Characters/Common/PatchesTattoos (1024x1024 DXT1, an atlas whose
// rectangle x 28-495, y 328-991 is the patch; the rest is shared by every slice).
//
// So each new patch is:
//   1. a slice in PatchesTattoos - Paks\zzz_Patches_P is that package with the game's 39 slices untouched
//      and ours appended (build.bat; Utils\UAssetParser patchprep + texarray add); GML installs it;
//   2. an entry in BP_GameInstance.Patches, in the same order. The entry is what the game sends to other
//      players and writes into saved presets, so it must be an object with the same name on every PC and in
//      every session: a built-in engine texture the game never uses as a patch (kStandIns). A texture made at
//      runtime arrives as nothing on the other machine, which draws it as the American flag (0.1.0 - 0.1.3);
//   3. its picture and name on the menu button, from the images built into this DLL.
// If the list doesn't have the 39 entries the array was built against (a game update), nothing is added:
// the slices wouldn't match.
#include <GML/GML.hpp>
#include <windows.h>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <iterator>
#include "version.h"

using namespace gml;

GML_PLUGIN("com.remarrow.patches", "Custom Patches", PATCHES_VERSION);

static constexpr int kGamePatches = 39;
static std::vector<std::string> s_names;
static std::vector<GUObject*> s_tex;  // menu pictures
static std::vector<GUObject*> s_key;  // what stands for each patch in the game's list

// One per patch, in order. Never reorder or reuse: saved presets and other players refer to them.
static constexpr const char* kStandIns[] = {
    "/Engine/EngineResources/GradientTexture0.GradientTexture0",
    "/Engine/EngineMaterials/DefaultWhiteGrid.DefaultWhiteGrid",
    "/Engine/EngineMaterials/Good64x64TilingNoiseHighFreq.Good64x64TilingNoiseHighFreq",
    "/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture",
};
static bool s_done = false, s_refused = false;

static bool MakeTextures() {
    if (!s_tex.empty()) return true;
    Blob names = Resource("NAMES");
    if (!names) { Error("the patch list is missing from the DLL"); return false; }
    std::istringstream in(std::string((const char*)names.data, names.size));
    for (std::string n; std::getline(in, n);) {
        while (!n.empty() && (n.back() == '\r' || n.back() == ' ')) n.pop_back();
        if (!n.empty()) s_names.push_back(n);
    }
    for (size_t i = 0; i < s_names.size(); i++) {
        Blob b = Resource(std::format("PATCH{}", i).c_str());
        GUObject* t = b ? API->ImportTextureFromMemory(b.data, b.size, ("Patch_" + s_names[i]).c_str()) : nullptr;
        if (!t) { Error("could not make the texture for patch '{}'", s_names[i]); s_tex.clear(); return false; }
        s_tex.push_back(t);
    }
    return true;
}

static bool FindStandIns() {
    if (!s_key.empty()) return true;
    if (s_names.size() > std::size(kStandIns)) { Error("more patches than stand-in textures"); s_refused = true; return false; }
    for (size_t i = 0; i < s_names.size(); i++) {
        Object o = FindObject(kStandIns[i]);
        if (!o) { s_key.clear(); return false; }
        s_key.push_back(o.ptr);
    }
    return true;
}

// ------------------------------------------------------------------ is our patch array the one in use?
//
// The menu pictures are built into this DLL, but what the kit draws comes from Paks\zzz_Patches_P. Without it
// (not installed, not deployed, or overridden by another container) the game keeps its own 39-slice array,
// and the GPU clamps our slices 39+ to the last one: every custom patch is drawn as the American flag.
//
// The patches are listed either way: hiding them (0.1.2) only swapped a wrong picture for a missing one. This
// reads the slice count of the array the game actually loaded and, if ours isn't it, logs what is on disk.

static bool Peek(const void* from, void* to, size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), from, to, size, &got) && got == size;
}

// Slices in the loaded PatchesTattoos array, or 0 if it isn't loaded or can't be read. Its
// FTexturePlatformData (not a reflected property) starts SizeX, SizeY, PackedData (low 30 bits: slices).
static int LoadedSlices() {
    Object array = FindObject("/Game/Characters/Common/PatchesTattoos.PatchesTattoos");
    if (!array) return 0;
    for (size_t off = 0x28; off < 0x400; off += sizeof(void*)) {
        void* data = nullptr;
        struct { int32_t x, y; uint32_t packed; } head{};
        if (!Peek((const uint8_t*)array.ptr + off, &data, sizeof data) || !data || !Peek(data, &head, sizeof head)) continue;
        int n = (int)(head.packed & 0x3FFFFFFF);
        if (head.x == 1024 && head.y == 1024 && n >= kGamePatches && n < 256) return n;
    }
    return 0;
}

namespace fs = std::filesystem;

static std::string Utf8(const fs::path& p) {
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}

// "pak 347, ucas 22020689, utoc 4487" for our container in dir, with "missing" for absent parts.
static std::string Container(const fs::path& dir) {
    std::string out;
    for (const char* ext : {"pak", "ucas", "utoc"}) {
        std::error_code ec;
        auto size = fs::file_size(dir / (std::string("zzz_Patches_P.") + ext), ec);
        out += std::format("{}{} {}", out.empty() ? "" : ", ", ext, ec ? std::string("missing") : std::to_string(size));
    }
    return out;
}

// Other containers whose index names the patch array: another mod (or an old hand-installed copy) overriding it.
static std::string Rivals(const fs::path& game) {
    std::string out;
    for (const fs::path& root : {game / "Content" / "Paks", game / "Mods"}) {
        std::error_code ec;
        for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
            const fs::path& f = it->path();
            if (f.extension() != L".utoc" || f.filename() == L"zzz_Patches_P.utoc" || f.filename() == L"Geronimo-Windows.utoc") continue;
            std::ifstream in(f, std::ios::binary);
            std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (data.find("PatchesTattoos") != std::string::npos) out += " " + Utf8(f.lexically_relative(game));
        }
    }
    return out.empty() ? " none found" : out;
}

static void LogDiskState() {
    wchar_t self[MAX_PATH] = L"";
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&LogDiskState, &module);
    GetModuleFileNameW(module, self, MAX_PATH);
    const fs::path plugin = fs::path(self).parent_path();               // ...\Win64\GML\plugins\Patches
    const fs::path plugins = plugin.parent_path();
    const fs::path game = plugins.parent_path().parent_path().parent_path().parent_path();  // ...\Geronimo
    try {
        Error("on disk, Content\\Paks\\~GML: {}", Container(game / "Content" / "Paks" / "~GML"));
        Error("on disk, GML\\plugins\\Assets\\Patches: {}", Container(plugins / "Assets" / "Patches"));
        Error("on disk, {}\\Paks: {}", Utf8(plugin.filename()), Container(plugin / "Paks"));
        Error("other containers with the patch array:{}", Rivals(game));
    } catch (...) {
        Error("could not look through the game folder");
    }
}

// Once, as soon as the array is loaded: say whether the custom patches will draw.
static void CheckArray() {
    static bool checked = false;
    static int tries = 0;
    if (checked) return;
    const int want = kGamePatches + (int)s_names.size();
    const int have = LoadedSlices();
    if (have == 0) {
        if (++tries == 60) {
            checked = true;
            Warn("could not read the game's patch array; if custom patches show as the American flag, send this log");
        }
        return;
    }
    checked = true;
    if (have >= want) {
        Log("patch textures active: the game's patch array has {} slices", have);
        return;
    }
    Error("CUSTOM PATCHES WILL SHOW AS THE AMERICAN FLAG: the game's patch array has {} slices, not {}. Close the game, "
          "install the whole Patches zip (Patches.dll AND Paks), keep [Paks] Sync = true in GML.cfg, and start again. "
          "If it stays like this, send this log.", have, want);
    LogDiskState();
}

static void AddToPatchList(Object gi) {
    auto* raw = (GML_TArray*)gi.PropPtr("Patches");
    if (!raw || !MakeTextures() || !FindStandIns()) return;
    TArrayView<GUObject*> list{raw};
    if (list.Contains(s_key[0])) {
        s_done = true;
        for (size_t i = 0; i < s_key.size(); i++)
            if (list.Num() <= kGamePatches + (int)i || list[kGamePatches + (int)i] != s_key[i]) s_done = false;
        return;
    }
    if (list.Num() != kGamePatches) {
        if (!s_refused) Error("the game's patch list has {} entries, not {}: the patch array in this plugin was built for "
                              "another version of the game, so no patches are added (their slices wouldn't match)", list.Num(), kGamePatches);
        s_refused = true;
        return;
    }
    for (size_t i = 0; i < s_key.size(); i++) {
        if (!list.Add(s_key[i])) { Error("could not add patch '{}'", s_names[i]); return; }
        Log("patch list: '{}' added as patch {}", s_names[i], kGamePatches + i);
    }
    s_done = true;
}

// ------------------------------------------------------------------ menu buttons
//
// The station's button (WB_CustomizationPatch) binds its picture and label to its Patch, which for ours is a
// stand-in. So each such button gets our picture and name instead (setting them replaces the binding).

static bool Shows(Object image, GUObject* texture) {
    GML_PropInfo pi{};
    GFProperty* p = API->FindProperty(image.Struct(), "Brush");
    if (!p || !API->GetPropertyInfo(p, &pi)) return false;
    const uint8_t* brush = (const uint8_t*)image.PropPtr("Brush");
    for (int off = 0; off + 8 <= pi.size; off += 8)
        if (*(GUObject* const*)(brush + off) == texture) return true;
    return false;
}

static void DressButton(Object button) {
    if (s_key.empty() || s_tex.size() != s_key.size()) return;
    GUObject* patch = button.GetObj("Patch").ptr;
    for (size_t i = 0; i < s_key.size(); i++) {
        if (patch != s_key[i]) continue;
        Object image = button.GetObj("Image_30"), label = button.GetObj("TextBlock_4");
        if (!image || Shows(image, s_tex[i])) return;
        Params pic(image, "SetBrushFromTexture");
        pic.SetObj("Texture", Object(s_tex[i])).Set("bMatchSize", true).Call();
        if (!label) return;
        Object lib = Lib("KismetTextLibrary");
        Params conv(lib, "Conv_StringToText");
        conv.SetString("InString", std::wstring(s_names[i].begin(), s_names[i].end())).Call();
        Params set(label, "SetText");
        GML_PropInfo pi{};
        GFProperty* p = conv ? API->FindProperty((GUStruct*)API->FindFunction(lib.Struct(), "Conv_StringToText"), "ReturnValue") : nullptr;
        if (p && API->GetPropertyInfo(p, &pi) && set.Ptr("InText")) {
            std::memcpy(set.Ptr("InText"), conv.Ptr("ReturnValue"), pi.size);
            set.Call();
        }
        return;
    }
}

static void Check() {
    if (s_refused) return;
    if (!s_done)
        if (Object gi = FindFirstOf("BP_GameInstance_C")) AddToPatchList(gi);
    if (s_done) CheckArray();
}

GML_AWAKE() {
    if (API->size < offsetof(GML_API, ImportTextureFromMemory) + sizeof(void*)) {
        Error("this plugin needs GML 2.2 or newer");
        return 1;
    }
    HookAfter("WB_CustomizationPatch_C:Tick", [](Object self, GUFunction*, void*) { DressButton(self); });
    On(GML_EVENT_WORLD_BEGIN_PLAY, [](void*) { Check(); });
    On(GML_EVENT_TICK, [](void*) {
        static ULONGLONG next = 0;
        if (GetTickCount64() < next) return;
        next = GetTickCount64() + 2000;
        Check();
    });
    Log("Custom Patches {}", PATCHES_VERSION);
    return 0;
}
