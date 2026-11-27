// Background prefetch in lazyfs.js: cached chunks skip the network, one prefetch downloads at a time,
// and a newer prefetch replaces an older one. Run with: node tests/lazyfs_prefetch_test.js
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const context = { Module: {}, console, Uint8Array, ArrayBuffer, DataView, TextDecoder, setTimeout: () => 0, Promise };
vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../src/client/LazyFS/lazyfs.js'), 'utf8'), context);
const lazy = context.Module.LazyFS;
lazy.CHUNK_SIZE = 4;
lazy.logFetch = () => {};
lazy.setCachedChunk = async () => {};
lazy.initDB = async () => true;
lazy.connect = async () => {};
lazy.registerFile('Map.nx');

// IndexedDB holds chunk 3; the file has chunks 0..9.
lazy.hasCachedChunk = async (file, version, index) => index === 3;
const batches = [];
let inFlight = 0;
let maxInFlight = 0;
let release = null;
lazy.send = function (message) {
    if (message.type === 'get_size') {
        this.handleMessage(JSON.stringify({ type: 'size', file: message.file, size: 40, version: 'v' }));
        return;
    }
    batches.push([message.start, message.end]);
    inFlight++;
    maxInFlight = Math.max(maxInFlight, inFlight);
    const answer = () => {
        for (let index = message.start; index <= message.end; index++) {
            const name = Buffer.from(message.file);
            const frame = Buffer.alloc(5 + name.length + 4);
            frame.writeUInt32LE(index);
            frame[4] = name.length;
            name.copy(frame, 5);
            this.handleBinaryChunk(Uint8Array.from(frame).buffer);
        }
        inFlight--;
        this.handleMessage(JSON.stringify({ type: 'chunks_done', file: message.file, start: message.start, end: message.end }));
    };
    release = answer;
};
const settle = () => new Promise((resolve) => setImmediate(resolve));
const drain = async () => {
    for (let i = 0; i < 50; i++) {
        if (release) { const answer = release; release = null; answer(); }
        await settle();
    }
};

(async () => {
    assert.equal(lazy.prefetchPercent(), -1, 'nothing to show before a prefetch');

    // Cached chunks (memory, IndexedDB) and chunks past the end count as done without a download.
    await lazy.getFileSize('Map.nx');
    lazy.chunkCache.set(lazy.getChunkCacheKey('Map.nx', 'vv', 0), new Uint8Array(4));
    lazy.prefetch('Map.nx', [0, 3, 12]);
    await drain();
    assert.deepEqual(batches, [], 'a cached map downloads nothing');
    assert.equal(lazy.prefetchPercent(), -1, 'a cached map shows no pill');

    // Missing chunks download in consecutive batches and report progress until done.
    lazy.prefetch('Map.nx', [0, 1, 2, 3, 5, 6]);
    await settle(); await settle(); await settle(); await settle();
    assert.deepEqual(batches, [[1, 2]]);
    const percent = lazy.prefetchPercent();
    assert.ok(percent >= 0 && percent < 100, `progress shows while downloading (${percent})`);
    await drain();
    assert.deepEqual(batches, [[1, 2], [5, 6]]);
    assert.equal(lazy.prefetchPercent(), -1, 'the pill hides when done');
    assert.ok(lazy.chunkCache.has(lazy.getChunkCacheKey('Map.nx', 'vv', 6)));

    // A newer prefetch replaces the older one after its in-flight batch; never two at once.
    batches.length = 0;
    lazy.prefetch('Map.nx', [7, 9]);
    await settle(); await settle(); await settle(); await settle();
    assert.deepEqual(batches, [[7, 7]]);
    lazy.prefetch('Map.nx', [8]);
    await drain();
    assert.deepEqual(batches, [[7, 7], [8, 8]], 'the replaced prefetch stops; the new one runs');
    assert.equal(maxInFlight, 1);

    // Cancelling hides the pill.
    lazy.prefetch('Map.nx', [4]);
    lazy.cancelPrefetch();
    assert.equal(lazy.prefetchPercent(), -1);
    await drain();
    console.log('LazyFS prefetch cache, progress, batching and replacement checks passed.');
})().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
