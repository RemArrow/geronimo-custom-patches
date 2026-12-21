# Custom Patches for Geronimo

A [GML](https://github.com/RemArrow/geronimo-mod-loader) plugin that adds patches to the kit station's patch
menu. Each picture in `Assets\` becomes one more patch after the game's 39. This build has four: **LarpTac**,
**Rogue**, **Stripes** (the orange and black shield) and **Bi Pride**.

## Install (Windows)

Needs [GML](https://github.com/RemArrow/geronimo-mod-loader/releases) 2.4.2 or newer (2.5.1 recommended).
Close the game first, then use one of these:

- **GML Manager:** click **Install from file...** and pick `Patches-<version>.zip`, or drop the zip on the window.
  (Browse and Forge install the latest *published* version.)
- **By hand:** open the zip and drag its `GML` folder into `...\GERONIMO\Geronimo\Binaries\Win64`, replacing files
  when asked. Don't use "Extract All" with the folder it suggests: that adds an extra `Patches-<version>` folder
  and nothing loads.

The new patches are at the end of the kit station's patch menu. After a launch, GML moves the `Paks` folder to
`GML\plugins\Assets\Patches`; that's normal.

The plugin replaces the game's patch texture array with a copy that has the new patches appended. After a game
update that changes the patch list, it adds nothing until it's rebuilt.

**Multiplayer:** everyone who should see the patches needs this mod at the same version, including the host. 0.1.4
changed how patches are sent to other players; that change is **not yet confirmed** with two players.

**Updating from 0.1.3 or older:** pick your custom patches again once, and save your presets again. Older
versions saved them in a way the game couldn't read back.

## Patches show as the American flag

In versions before 0.1.4, other players saw your custom patches as the American flag. Update (everyone); the fix is not yet
confirmed.

The menu pictures are inside `Patches.dll`, but what the kit draws comes from `Paks\zzz_Patches_P`. When the game
runs without that container, the new slices don't exist and the game draws its last one, the American flag.
Install the whole zip, not just the DLL, and leave `[Paks] Sync = true` in `GML.cfg`. The plugin checks the loaded
patch array: `GML\LogOutput.log` says either `patch textures active` or `CUSTOM PATCHES WILL SHOW AS THE AMERICAN
FLAG`, followed by what it found on disk.

## Patches missing from the menu

- No mod works and the log says `GObjects ... failed validation`: GML is older than 2.4.2. Update GML.
- 0.1.2 only: it left the patches out when their textures weren't active. Update to 0.1.3 or newer.
- No `Custom Patches` line in the log: the DLL isn't in `GML\plugins\Patches`, or something blocked it
  (check the antivirus history).

## How patches work in Geronimo

Read from `BP_GearManagerComponent` and `WB_CustomizationCategoryDatabase`:

- `BP_GameInstance.Patches` is a list of 39 patch textures. The station's patch menu shows one button per
  entry.
- Picking one calls the gear manager's `ApplyPatch(Type, Patch)`, which keeps a map from patch slot to
  texture. Kit items with patch areas list their slots in their own `Patches` map.
- When the outfit is built, each patch's ID is its texture's index in `BP_GameInstance.Patches`. The outfit
  material reads that slice of `/Game/Characters/Common/PatchesTattoos`, a texture array of 1024x1024
  DXT1 slices with one mip. Each slice is an atlas: the rectangle x 28-495, y 328-991 is the patch, and
  the rest is the same in every slice.

## What the plugin does

1. **New slices.** `Paks\zzz_Patches_P` is the game's patch array package with its 39 slices untouched and
   ours appended (slice 39, 40 and so on). GML copies it to `Content\Paks\~GML` at launch, where it
   overrides the game's package.
2. **The patch list.** For each patch, in the same order, a built-in engine texture that the game never uses
   as a patch is appended to `BP_GameInstance.Patches`. That entry is what the game sends to other players and
   writes into saved presets, so it has to have the same name on every PC and in every session. If the list
   doesn't have exactly 39 entries (a game update), nothing is added, because the slices wouldn't line up.
3. **The menu buttons.** Those entries' buttons get the picture and name built into the DLL.

## Build and install

```bat
rem put the pictures in Assets\<Name>.png, upright (any size; turned 90 degrees like the game's own patches and fitted to the patch area, aspect kept, on black)
build.bat install
```

`build.bat`:
- renders the game's slice 0 to get the atlas around the patch (`Utils\UAssetParser textures`);
- builds one slice per picture (`patchprep`);
- extracts the game's array with retoc and appends the slices (`texarray add`);
- packs the container (`retoc to-zen`) and compiles the plugin.

Install copies `Patches.dll` and `Paks\` to `...\Binaries\Win64\GML\plugins\Patches\`. To remove the
plugin, delete that folder.

`tests\run_test.ps1` runs `tests\PatchesDev` in the game, flat in a window. It snapshots and restores
SaveGames, the GML configs and the plugins folder. The harness puts on a kit item with patch slots,
applies each patch to every slot, captures the player (base colour) to `build\shots`, and saves and
reloads a patch preset.

## Pictures

Only use pictures you made or have the right to use. LarpTac, Rogue and Stripes were supplied by the author; Bi Pride was drawn for this mod. The
pictures aren't in this repository (`Assets\` is gitignored); the release zip carries them built in.

## License

The code in this repository is under the [MIT License](LICENSE). Anything that comes from the game itself, such as its meshes and textures, is not covered.
