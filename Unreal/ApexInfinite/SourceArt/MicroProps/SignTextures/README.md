# Micro-Props Sign Textures (`Micro_SignBlank`)

Original, non-third-party textures authored for the blank UV `0..1` sign faces in `Unreal/ApexInfinite/SourceArt/MicroProps/`.

## Target Mapping & Import Specs

| Texture File | Size (px) | Target Mesh | Target Material Slot | Panel Physical Size | Recommended UE Import Settings |
| --- | --- | --- | --- | --- | --- |
| `T_Micro_ShrineSign.png` | `1440 x 1024` | `SM_Micro_ShrineSign.glb` | Slot `1` (`Micro_SignBlank`) | `0.90 m x 0.64 m` (exact `1.40625:1`) | `sRGB = True`, `AddressX/Y = TA_CLAMP`, roughness `~0.68-0.78` |
| `T_Micro_RouteMapBoard.png` | `1680 x 1024` | `SM_Micro_RouteMapBoard.glb` | Slot `1` (`Micro_SignBlank`) | `1.76 m x 1.07 m` (`1.645:1`) | `sRGB = True`, `AddressX/Y = TA_CLAMP`, roughness `~0.45-0.60` (weather-coated park board) |

## Verified Exported GLB UV Orientation

Inspected directly from the glTF 2.0 binary accessors of both exported GLBs (`SM_Micro_ShrineSign.glb` and `SM_Micro_RouteMapBoard.glb`):

- Front sign face outward normal: `(0, 0, +1)` in glTF Y-up (`-Y` in Blender Z-up).
- Viewing the sign head-on from the front:
  - **Top-Left** (`-X, +Y_glTF`) -> `UV = (0.0, 0.0)`
  - **Top-Right** (`+X, +Y_glTF`) -> `UV = (1.0, 0.0)`
  - **Bottom-Left** (`-X, bottom`) -> `UV = (0.0, 1.0)`
  - **Bottom-Right** (`+X, bottom`) -> `UV = (1.0, 1.0)`
- **Result**: Both PNGs are standard upright, non-mirrored images in standard glTF / DirectX / Unreal top-left `(0, 0)` origin convention. No UV flip, rotation, or tiling offset is required in UE.

## Regenerating

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Unreal/ApexInfinite/SourceArt/MicroProps/SignTextures/generate_sign_textures.ps1
```
