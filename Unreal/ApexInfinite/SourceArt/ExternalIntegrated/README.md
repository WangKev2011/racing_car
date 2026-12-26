# Upgraded environment assets derived from the user-provided RacingBlenderAssets library

## Provenance

The source kit lives untouched at
`SourceArt/External/RacingBlenderAssets/` (copied into the repository from the user's
local antigravity scratch folder; includes `env_akina_modular.blend`,
`env_nordschleife_modular.blend`, per-asset GLBs under `exports/glb/akina` and
`exports/glb/nordschleife`, and `README_FOR_AI.md`). No asset from that folder was
modified in place, and no reference-game or third-party commercial content was used.

The external environment modules are stylised low-poly meshes with flat colours and no
UVs. Only the modules that add detail or place identity not already covered by the
project's CC0 photo-PBR scenery were selected. Each selected module was imported
read-only, given bevels, extra structural detail, box-projected UVs, three LODs and
target material slots, and re-materialed in Unreal with the project's existing CC0
photo PBR maps plus new helper textures authored for this integration.

## Scripts

- `generate_ext_textures.py` (run with `D:\blender\5.2\python\bin\python.exe`) writes
  `T_LandmarkExt*.png` into `SourceArt/Landmarks/`:
  - derived from project CC0 Poly Haven maps: `ExtRedSteel` (`corrugated_iron`,
    `rusty_corrugated_iron`), `ExtConcrete` / `ExtPlaster` (`white_plaster_rough_01`),
    `ExtTimber` (`wood_planks`);
  - authored procedurally with numpy: `ExtSolar` (PV cell pattern), `ExtChainlink`
    (masked diamond mesh), `ExtGantrySign` (blue route guide sign), `ExtSignCurve`
    (yellow bend warning), `ExtSignSpeed` (40 speed limit), `ExtSignWhite`,
    `ExtShoji` (washi + wooden lattice) and `ExtBanner` (grandstand banner). Text uses
    the original 5×7 bitmap font from `SourceArt/Landmarks/generate_landmark_textures.py`.
- `build_external_integrated.py` (run with `D:\blender\blender.exe -b --factory-startup -P ...`)
  imports the chosen external GLBs, rebuilds/orients/upgrades them and exports single-mesh
  GLBs (`SM_ApexExt*.glb` and the upgraded `SM_ApexUtilityPole.glb`) into this folder.
  It also saves `ExternalIntegrated.blend`.
- `generate_library_veg_textures.py` derives opaque grass-blade and neutral flower-petal
  textures with gentle normals (`T_Nat_GrassBlade(.N)`, `T_Nat_Petal(.N)` in
  `SourceArt/Natural/CardAtlases/`) from the existing CC0 Poly Haven `grass_medium_01`
  and `flower_gazania` maps.
- `build_library_vegetation.py` rebuilds the six library trees and the
  `Prop_Akina_WildflowerVerge_4m` grass/blossom sub-parts into game meshes under
  `Library/`:
  - `SM_Nat_Tree_Broadleaf_A` ← `Tree_Nord_Eifel_Broadleaf`
  - `SM_Nat_Tree_Broadleaf_B` ← `Tree_Akina_Autumn_Maple`
  - `SM_Nat_Tree_Blossom_A` ← `Tree_Akina_Sakura_Large`
  - `SM_Nat_Tree_Blossom_B` ← `Tree_Akina_Sakura_Overhang`
  - `SM_Nat_Tree_Conifer_A` ← `Tree_Akina_Japanese_Cedar`
  - `SM_Nat_Tree_Conifer_B` ← `Tree_Nord_Eifel_Pine`
  - `SM_Nat_Grass_A/B` and `SM_Nat_Flower_A/B` ← compressed tufts/clumps built from
    `WildflowerVerge_Grass` and `WildflowerVerge_Blossoms` (blades tilted/height-varied,
    blossom stems added).
  Each tree keeps the library trunk branches (plus a root flare) and its canopy blob
  layout as a pulled-in opaque leaf-atlas core (`bark` / `core` / `foliage` slots), with
  150–175 sampled leaf cards per tree using the project's CC0 leaf atlases
  (`T_Nat_Broadleaf_A/B`, `T_Nat_Blossom_A`, `T_Nat_Conifer_A/B`, and new
  `T_Nat_Maple_A` recoloured from `island_tree_02` sprites by `build_atlases.py`).
  Trunks use box-projected photo bark. Grass/flower meshes use `grass` / `petals` slots
  mapped to new opaque two-sided foliage materials (`M_NatLibraryGrass` /
  `M_NatLibraryPetal`) that carry per-instance tint and seasonal Frost.

## Orientation convention

In the Blender files authored here, **-Y is the authored front** (house veranda, booth
door, grandstand tiers, catchfence overhang). Because the Unreal glTF importer maps
UE Y = -Blender Y, directional assets are rotated 180° about Z before export so that
their fronts end up at **Blender +Y = UE -Y**, matching the existing landmark convention
(fronts face the road for `EFacing::Road` sites). Gantries and roadside signs are kept
facing **Blender -X = UE -X**, towards oncoming traffic (`EFacing::Fixed`). The utility
pole's wire span is authored along **+X** to match the 12 m pole spacing.

## Import

`Content/Python/build_landmarks_assets.py` imports any mesh name in `EXT_MESH_NAMES`
from this folder first, imports the new `T_LandmarkExt*` textures, builds the extra
`M_LandmarkExt*` materials and generates three LODs per mesh into
`/Game/World/Landmarks/Meshes`.

## Selection summary

Integrated/upgraded (15 modules): WaterTower, MountainHouse, Gantry,
RoadsideWarning (RoadSign), UtilityPole, MarshalBooth, Grandstand, FIACatchfence,
the six library trees (used as the actual in-game tree meshes) and the
Prop_Akina_WildflowerVerge_4m grass/blossom sub-parts (used as the actual in-game
grass and wildflower meshes).
Skipped (current scene already more realistic / tightly integrated): road and track
modules, Akina slope terrain, Nord verge slope and Eifel hill backdrop, standalone
Armco barrier, curb module, JP W-beam guardrail, standalone 20 m power-line module
(its catenary style was folded into the upgraded utility pole).

See `qa/antigravity-world-report.md` for per-asset decisions, placement, metrics and
ready-to-paste release notes.
