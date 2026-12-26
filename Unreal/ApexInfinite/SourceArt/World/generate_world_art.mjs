// Generates the custom native-world prop meshes (GLB) and detail textures
// (PNG) from the same procedural style used by the web world. Run from the
// repository root: node Unreal/ApexInfinite/SourceArt/World/generate_world_art.mjs
import { generateArt } from '../Shared/generate_art.mjs';

await generateArt(new URL('./world.mjs', import.meta.url));
