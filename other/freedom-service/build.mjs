// Makes one file for pasting into the Cloudflare dashboard (Workers → freedom-client → Edit code):
// the page is put into the worker instead of being imported. Run: node build.mjs
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
const page = readFileSync(new URL('./page.html', import.meta.url), 'utf8');
const worker = readFileSync(new URL('./worker.js', import.meta.url), 'utf8');
const line = "import PAGE from './page.html';";
if (!worker.includes(line)) throw new Error('import line not found');
mkdirSync(new URL('./dist/', import.meta.url), { recursive: true });
writeFileSync(new URL('./dist/worker.js', import.meta.url), worker.replace(line, `const PAGE = ${JSON.stringify(page)};`));
console.log('dist/worker.js ready');
