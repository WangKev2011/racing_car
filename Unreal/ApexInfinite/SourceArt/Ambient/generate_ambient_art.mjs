// Generates the new ambient-scenery meshes (petal, leaf, hot-air balloon) for
// the native Apex world. Run from the repository root:
//   node Unreal/ApexInfinite/SourceArt/Ambient/generate_ambient_art.mjs
import { generateArt } from '../Shared/generate_art.mjs';

await generateArt(new URL('./ambient.mjs', import.meta.url));
