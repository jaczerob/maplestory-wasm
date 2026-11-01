import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const directory = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(directory, '../..');
const output = path.join(root, 'build/responsive-viewport');
const check = process.argv.includes('--check');
assert(process.argv.slice(2).every(arg => arg === '--check'), 'Only --check is supported');
const planText = fs.readFileSync(path.join(directory, 'plan.json'), 'utf8');
const plan = JSON.parse(planText);
const contract = fs.readFileSync(path.join(directory, 'contract.md'), 'utf8').trim();
const revision = execFileSync('git', ['rev-parse', 'HEAD'], { cwd: root, encoding: 'utf8' }).trim();
const branch = execFileSync('git', ['branch', '--show-current'], { cwd: root, encoding: 'utf8' }).trim();
const hash = text => createHash('sha256').update(text).digest('hex');
const planHash = hash(planText);
const linesOf = text => text.replaceAll('\r\n', '\n').replace(/\n$/, '').split('\n');
const nonblank = lines => lines.filter(line => line.trim()).length;
const csv = rows => rows.map(row => row.map(cell => '"' + String(cell).replaceAll('"', '""') + '"').join(',')).join('\n') + '\n';
const bullets = items => items.map(item => '- ' + item).join('\n');
const cache = new Map();

function read(relative) {
  assert(!path.isAbsolute(relative) && !relative.split(/[\\/]/).includes('..'), 'Invalid source path: ' + relative);
  if (!cache.has(relative)) {
    const bytes = fs.readFileSync(path.join(root, relative));
    const text = bytes.toString('utf8');
    cache.set(relative, { relative, text, lines: text ? linesOf(text) : [], sha: hash(bytes) });
  }
  return cache.get(relative);
}

function selected(source, ranges) {
  const numbers = new Set();
  for (const range of ranges.split(',')) {
    const match = /^(\d+)-(\d*)$/.exec(range);
    assert(match, 'Invalid range: ' + range);
    const start = Number(match[1]), end = Number(match[2] || source.lines.length);
    assert(start > 0 && end >= start && end <= source.lines.length, source.relative + ': invalid range ' + range);
    for (let line = start; line <= end; ++line) numbers.add(line);
  }
  return [...numbers].sort((a, b) => a - b);
}

function groups(numbers) {
  const result = [];
  for (const line of numbers) {
    const last = result.at(-1);
    if (last && line === last[1] + 1) last[1] = line;
    else result.push([line, line]);
  }
  return result;
}

const stubSymbols = {
  '01-surface': ['Window'], '02-render-spaces': ['GraphicsGL', 'Stage'],
  '03-text-density': ['GraphicsGL', 'Text'], '05-ui-lifecycle': ['UIElement', 'UIWindow'],
  '06-edge-hud': ['UIChatbar', 'UIStatusbar'], '07-status-hud': ['UIChatbar', 'UIStatusbar'],
  '08-key-labels': ['UIStatusbar']
};
const compatibility = [];
for (const name of fs.readdirSync(path.join(root, 'tests')).filter(name => name.endsWith('.cpp'))) {
  const source = read('tests/' + name);
  source.lines.forEach((line, index) => {
    const match = /^\s*(?:(?:[\w:<>*&]+\s+)+)?(GraphicsGL|Text|UIElement|UIWindow|UI|Window|Camera|Stage|UIChatbar|UIStatusbar)::(~?\w+)\s*\(/.exec(line);
    if (match) compatibility.push({ file: source.relative, line: index + 1, owner: match[1], symbol: match[1] + '::' + match[2] });
  });
}

const entries = [];
const artifacts = new Map();
const summaries = [];
const ids = new Set(plan.slices.map(slice => slice.id));
assert.equal(ids.size, plan.slices.length, 'Duplicate slice id');
for (const slice of plan.slices) {
  assert(/^[0-9]{2}-[a-z-]+$/.test(slice.id), 'Invalid slice id');
  assert(slice.depends.every(id => ids.has(id) && id < slice.id), slice.id + ': invalid or unordered dependency');
  const rows = [];
  const blocks = [];
  const focusByFile = new Map();
  const existingTests = slice.new_tests.filter(file => fs.existsSync(path.join(root, file)));
  const shared = slice.id >= plan.shared_context.from_slice ? plan.shared_context.files.filter(([file]) => !slice.files.some(entry => entry[0] === file)) : [];
  const sliceFiles = [...slice.files, ...shared, ...existingTests.map(file => [file, 'verify', '1-', 'Behavior test added since the analysis baseline.'])];
  for (const [file, role, ranges, purpose] of sliceFiles) {
    assert(['edit', 'conditional', 'verify', 'context'].includes(role), 'Invalid role');
    const source = read(file), numbers = selected(source, ranges);
    const focus = numbers.map(number => source.lines[number - 1]);
    entries.push({ slice: slice.id, file, role, ranges, purpose, numbers });
    rows.push('| ' + [file, role, ranges, source.lines.length, numbers.length, nonblank(focus)].join(' | ') + ' |');
    if (!focusByFile.has(file)) focusByFile.set(file, new Set());
    for (const number of numbers) focusByFile.get(file).add(number);
    blocks.push('## ' + file + ' (' + role + ')\n\n' + purpose + '\n\nSHA-256: ' + source.sha);
    const language = /\.(h|cpp)$/.test(file) ? 'cpp' : file.endsWith('.html') ? 'html' : file.endsWith('.js') ? 'javascript' : file.endsWith('.txt') ? 'cmake' : 'markdown';
    for (const [start, end] of groups(numbers)) {
      blocks.push('Lines ' + start + '–' + end + ':\n\n```' + language + '\n' + source.lines.slice(start - 1, end).join('\n') + '\n```');
    }
  }
  const editable = entries.filter(entry => entry.slice === slice.id && entry.role === 'edit');
  const editLines = editable.reduce((sum, entry) => sum + entry.numbers.length, 0);
  const contextLines = [...focusByFile.values()].reduce((sum, numbers) => sum + numbers.size, 0);
  const relevantStubs = compatibility.filter(item => (stubSymbols[slice.id] || []).includes(item.owner));
  const stubFiles = [...new Set(relevantStubs.map(item => item.file))];
  const packet = [
    '# ' + slice.id + ' ' + slice.title,
    'Implement only when assigned by the root. Checkout: ' + root.replaceAll('\\', '/') + '.\n\nBranch: ' + branch + '. Source revision: ' + revision + '. Analysis baseline: ' + plan.baseline + '. Plan SHA-256: ' + planHash + '.\n\nPlanned edit focus: ' + editLines + ' physical lines across ' + new Set(editable.map(entry => entry.file)).size + ' files. Total selected source context: ' + contextLines + ' unique lines. These are existing lines to inspect, not proposed diff LOC.',
    '## Objective\n\n' + slice.goal,
    '## Dependencies\n\n' + (slice.depends.length ? slice.depends.join(', ') + '. Require the root’s current interfaces and regenerated excerpts after these land.' : 'None. Establish the foundation interface for subsequent slices.'),
    '## Assigned work\n\n' + bullets(slice.work),
    '## Current source facts\n\n' + bullets(slice.facts),
    '## Allowed files and source counts\n\nRoles: edit = planned candidate; conditional = edit only when the stated dependency requires it; verify = relevant regression, extend for behavior if needed; context = read only. Ranges are inclusive source lines at the recorded revision.\n\n| File | Role | Ranges | Full physical LOC | Focus LOC | Focus nonblank |\n| --- | --- | --- | ---: | ---: | ---: |\n' + rows.join('\n'),
    '## Proposed new behavior tests\n\n' + (slice.new_tests.length ? bullets(slice.new_tests.map(file => file + ' (' + (existingTests.includes(file) ? read(file).lines.length + ' current physical LOC; included above' : 'not created; 0 current LOC') + ')')) + '\n\nUse the smallest tests that exercise production behavior; root integrates target registration.' : 'Extend the listed existing behavior tests; no new test executable is planned.'),
    '## Acceptance\n\n' + bullets(slice.acceptance),
    '## Validation commands\n\nRun from the frontend root. Asset commands require the read-only workspace asset root; set TEST_ASSET_DIR to its absolute path. Commands describe required future checks, not checks already run. The root arranges a local WASM build/browser check; do not start Docker.\n\n' + bullets(slice.checks),
    '## API compatibility watch\n\n' + (stubFiles.length ? 'Preserve public signatures where possible. These existing files define relevant boundary doubles; inspect/update exact definitions if a public signature changes. They are conditional compatibility work, not permission to rewrite unrelated tests.\n\n' + stubFiles.map(file => '- ' + file + ': ' + relevantStubs.filter(item => item.file === file).map(item => item.line + ' ' + item.symbol).join(', ')).join('\n') : 'No matching native boundary doubles were found for this slice’s owned APIs. Its listed tests/context still apply.'),
    contract,
    '# Scoped source excerpts\n\nRead-only excerpts are dependency context. They do not expand ownership. Standard/project transitive includes are available in the checkout; if a missing implementation detail is essential, report the exact file/method to the root rather than loading unrelated slices.',
    ...blocks
  ].join('\n\n') + '\n';
  artifacts.set(slice.id + '.md', packet);
  summaries.push({ slice, editFiles: new Set(editable.map(entry => entry.file)).size, editLines, contextLines, packetBytes: Buffer.byteLength(packet) });
}

const consumers = new Set(plan.consumer_files);
for (const file of consumers) read(file);
const scopedPaths = new Set([...entries.map(entry => entry.file), ...consumers, ...compatibility.map(item => item.file)]);
const files = [...scopedPaths].sort().map(file => {
  const source = read(file), uses = entries.filter(entry => entry.file === file);
  return [file, source.lines.length, nonblank(source.lines), ...['edit', 'conditional', 'verify', 'context'].map(role => [...new Set(uses.filter(entry => entry.role === role).map(entry => entry.slice))].join(';')), consumers.has(file), compatibility.some(item => item.file === file), source.sha];
});
artifacts.set('files.csv', csv([['path', 'physical_loc', 'nonblank_loc', 'edit_slices', 'conditional_slices', 'verify_slices', 'context_slices', 'transform_consumer', 'api_double', 'sha256'], ...files]));
artifacts.set('ranges.csv', csv([['slice', 'path', 'role', 'ranges', 'focus_physical_loc', 'focus_nonblank_loc', 'purpose'], ...entries.map(entry => [entry.slice, entry.file, entry.role, entry.ranges, entry.numbers.length, nonblank(entry.numbers.map(number => read(entry.file).lines[number - 1])), entry.purpose])]));
artifacts.set('compatibility.csv', csv([['path', 'line', 'symbol'], ...compatibility.map(item => [item.file, item.line, item.symbol])]));

const plannedPaths = [...new Set(entries.filter(entry => entry.role === 'edit').map(entry => entry.file))];
const production = plannedPaths.filter(file => file.startsWith('src/') || file.startsWith('web/'));
const totalLines = paths => paths.reduce((sum, file) => sum + read(file).lines.length, 0);
const focusUnion = new Map();
for (const entry of entries.filter(entry => entry.role === 'edit')) {
  if (!focusUnion.has(entry.file)) focusUnion.set(entry.file, new Set());
  for (const line of entry.numbers) focusUnion.get(entry.file).add(line);
}
const overlaps = files.filter(row => new Set(entries.filter(entry => entry.file === row[0] && ['edit', 'conditional', 'verify'].includes(entry.role)).map(entry => entry.slice)).size > 1);
const index = [
  '# Responsive viewport slice inventory',
  'Branch: ' + branch + '. Source revision: ' + revision + '.\n\nAnalysis baseline: ' + plan.baseline + '. Plan SHA-256: ' + planHash + '. Counts are existing source context, not predicted diff sizes. Physical LOC includes blank/comment lines; nonblank LOC includes comments.',
  'Planned production edit candidates: ' + production.length + ' unique files, ' + totalLines(production) + ' full-file physical lines.\n\nAll planned edit focus ranges: ' + [...focusUnion.values()].reduce((sum, numbers) => sum + numbers.size, 0) + ' unique physical lines.\n\nInventory coverage: ' + scopedPaths.size + ' unique files, including conditional changes, tests, read-only dependencies and transform consumers. See files.csv for classifications and docs/responsive-viewport/progress.md for implementation/review status.',
  '| Slice | Dependencies | Planned edit files | Edit focus LOC | All context LOC | Packet KiB |\n| --- | --- | ---: | ---: | ---: | ---: |\n' + summaries.map(item => '| [' + item.slice.id + ' ' + item.slice.title + '](' + item.slice.id + '.md) | ' + (item.slice.depends.join(', ') || 'none') + ' | ' + item.editFiles + ' | ' + item.editLines + ' | ' + item.contextLines + ' | ' + (item.packetBytes / 1024).toFixed(1) + ' |').join('\n'),
  '## Shared file scheduling\n\nThese files have multiple edit/conditional/regression owners. Serialize their changes; shared-file ranges do not make concurrent writes safe.\n\n' + overlaps.map(row => '- ' + row[0] + ': ' + [...new Set(entries.filter(entry => entry.file === row[0] && ['edit', 'conditional', 'verify'].includes(entry.role)).map(entry => entry.slice))].join(', ')).join('\n'),
  '## Proposed new files\n\n' + plan.slices.flatMap(slice => slice.new_tests.map(file => '- ' + file + ' (' + slice.id + ', ' + (fs.existsSync(path.join(root, file)) ? read(file).lines.length : 0) + ' current physical LOC)')).join('\n'),
  '## Sending a slice\n\nRegenerate against the integrated upstream work, review shifted ranges, then send only the assigned packet and concrete assignment to a fresh Luna agent without a conversation fork. Full source fingerprints are included in each packet. The scope inventory records broader transform consumers for root verification; those are not individual implementation assignments.',
  '## Checks\n\nnode docs/responsive-viewport/pack.mjs --check validates current source, range bounds, packet contents, dependency order and inventory. It does not build or test the game.'
].join('\n\n') + '\n';
artifacts.set('index.md', index);

// Exercise range union and newline handling used for every reported LOC count.
assert.deepEqual(linesOf('a\r\n\r\nb\r\n'), ['a', '', 'b']);
assert.deepEqual(selected({ relative: 'probe', lines: ['a', '', 'b'] }, '1-2,2-3'), [1, 2, 3]);
assert.throws(() => selected({ relative: 'probe', lines: ['a'] }, '0-1'));
assert.throws(() => selected({ relative: 'probe', lines: ['a'] }, '1-2'));
assert.equal(nonblank(['a', '', '  ', 'b']), 2);
assert.deepEqual(groups([1, 2, 4]), [[1, 2], [4, 4]]);
assert.deepEqual(groups([]), []);
assert.deepEqual(selected({ relative: 'probe', lines: ['a', 'b'] }, '2-'), [2]);
assert.throws(() => read('../outside-the-repository'));

if (!check) fs.mkdirSync(output, { recursive: true });
for (const [name, content] of artifacts) {
  const destination = path.join(output, name);
  if (check) assert(hash(fs.readFileSync(destination)) === hash(content), 'Stale artifact: ' + name + '; review ranges and regenerate');
  else fs.writeFileSync(destination, content);
}
console.log((check ? 'Verified ' : 'Generated ') + plan.slices.length + ' slice packets and ' + (artifacts.size - plan.slices.length) + ' inventories.');
console.log(production.length + ' production edit candidates; ' + totalLines(production) + ' full-file LOC; ' + scopedPaths.size + ' inventoried files.');
console.log(summaries.map(item => item.slice.id + ': ' + item.editLines + ' edit-focus LOC / ' + item.contextLines + ' context LOC').join('\n'));
