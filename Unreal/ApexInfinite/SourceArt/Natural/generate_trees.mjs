// Run from repository root:
//   node Unreal/ApexInfinite/SourceArt/Natural/generate_trees.mjs
import { generateArt } from '../Shared/generate_art.mjs';

await generateArt(new URL('./trees.mjs', import.meta.url));
