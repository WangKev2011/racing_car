// Node-side host for the browser-based art recipes. Run from the repository root.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { chromium } from 'playwright-core';
import { createServer } from 'vite';

async function evaluateRecipe(modulePath) {
  const server = await createServer({
    server: { host: '127.0.0.1', port: 0 },
    logLevel: 'error',
    plugins: [{
      name: 'art-export-page',
      configureServer(server) {
        server.middlewares.use('/export-art-view', (_req, res) => {
          res.setHeader('Content-Type', 'text/html');
          res.end('<html><body></body></html>');
        });
      },
    }],
  });
  try {
    await server.listen();
    const executablePath = process.env.CHROME_PATH || [
      'C:/Program Files/Google/Chrome/Application/chrome.exe',
      'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
      'C:/Program Files (x86)/Google/Chrome/Application/chrome.exe',
      'C:/Program Files/Microsoft/Edge/Application/msedge.exe',
    ].find(fs.existsSync);
    const browser = await chromium.launch({ executablePath });
    try {
      const page = await browser.newPage();
      await page.goto(server.resolvedUrls.local[0] + 'export-art-view');
      return await page.evaluate(async url => {
        const { generate } = await import(url);
        return generate();
      }, modulePath);
    } finally {
      await browser.close();
    }
  } finally {
    await server.close();
  }
}

export async function generateArt(recipeUrl) {
  const recipe = fileURLToPath(recipeUrl);
  const modulePath = '/' + path.relative(process.cwd(), recipe).split(path.sep).join('/');
  const data = await evaluateRecipe(modulePath);

  for (const [extension, entries] of [['glb', data.meshes], ['png', data.textures ?? {}]]) {
    for (const [name, base64] of Object.entries(entries)) {
      const buffer = Buffer.from(base64, 'base64');
      fs.writeFileSync(path.join(path.dirname(recipe), name + '.' + extension), buffer);
      if (data.stats && extension === 'glb') {
        console.log('MESH', name, buffer.length, JSON.stringify(data.stats[name]));
      } else if (data.stats) {
        console.log('TEX', name, buffer.length);
      } else {
        console.log(name, buffer.length);
      }
    }
  }
}
