// Offline botanical foliage atlas (PNG) and branching 3D mesh (GLB) generator.
// Outputs into Unreal/ApexInfinite/SourceArt/Foliage/ for UE5 import under /Game/World/Foliage.
// Run from repository root:
//   node Unreal/ApexInfinite/SourceArt/Foliage/generate_foliage_art.mjs
import { generateArt } from '../Shared/generate_art.mjs';

await generateArt(new URL('./foliage.mjs', import.meta.url));
