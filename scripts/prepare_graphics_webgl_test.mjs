import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const output = path.join(root, 'build/tests/graphics-webgl');
const source = await fs.readFile(path.join(root, 'src/client/Graphics/GraphicsGL.cpp'), 'utf8');
const shaders = {};
for (const [stage, variable] of [['vertex', 'vs_source'], ['fragment', 'fs_source']]) {
    const start = source.indexOf(`const char *${variable} =`);
    const end = source.indexOf(`glShaderSource(${stage === 'vertex' ? 'vs' : 'fs'},`, start);
    assert(start >= 0 && end > start, `Missing ${stage} shader`);
    shaders[stage] = [...source.slice(start, end).matchAll(/"(?:\\.|[^"\\])*"/g)]
        .map(match => JSON.parse(match[0])).join('');
}
await fs.mkdir(output, { recursive: true });
await fs.writeFile(path.join(output, 'shaders.json'), JSON.stringify(shaders));
for (const name of ['graphics_webgl_test.html', 'graphics_webgl_test.js'])
    await fs.copyFile(path.join(root, 'tests', name), path.join(output, name));
console.log('Open http://localhost:8000/build/tests/graphics-webgl/graphics_webgl_test.html');
