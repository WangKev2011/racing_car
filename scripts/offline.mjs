// Inline the production bundle and its resources so file:// needs no server.
import { readFileSync, readdirSync, writeFileSync } from 'node:fs'
const read = (path) => readFileSync('dist/' + path)
const data = (path, mime) => 'data:' + mime + ';base64,' + read(path).toString('base64')
const scenery = {}
for (const name of readdirSync('dist/scenery')) {
  if (name.endsWith('.hdr')) scenery['./scenery/' + name] = data('scenery/' + name, 'application/octet-stream')
  if (name.endsWith('.jpg')) scenery['./scenery/' + name] = data('scenery/' + name, 'image/jpeg')
}
const page = read('index.html').toString()
  .replace('./favicon.svg', () => data('favicon.svg', 'image/svg+xml'))
  .replace(/<link rel="stylesheet" crossorigin href="([^"]+)">/, (_, path) => {
    const css = read(path).toString().replace(/url\(["']?(?:\.\.\/|\.\/)?([^/"')]+\.(woff2?))["']?\)/g,
      (_, file, type) => 'url(' + data('assets/' + file, 'font/' + type) + ')')
    if (css.includes('.woff')) throw new Error('Unexpected external font')
    return '<style>' + css + '</style>'
  })
  .replace(/<script type="module" crossorigin src="([^"]+)"><\/script>/, (_, path) => {
    const js = read(path).toString().replace(/<\/script/gi,'<\\/script')
    return '<script type="application/json" id="local-textures">'+JSON.stringify(scenery)+'</script>\n<script type="module">'+js+'</script>'
  })
if (!page.includes('id="local-textures"') || page.includes('./assets/')) throw new Error('Incomplete offline build')
writeFileSync('dist/无尽驾驶.html',page)
// Existing local shortcuts still open the renamed game.
writeFileSync('dist/APEX-INFINITE.html','<!doctype html><meta charset="utf-8"><meta http-equiv="refresh" content="0; url=无尽驾驶.html"><title>无尽驾驶</title><a href="无尽驾驶.html">打开无尽驾驶</a>')

