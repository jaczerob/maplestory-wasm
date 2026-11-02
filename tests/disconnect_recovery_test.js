const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

const html = fs.readFileSync('web/index.html', 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];
const iife = script.slice(script.indexOf('(function ()'), script.indexOf('})();') + 4);
const canvas = { style: {}, addEventListener() {}, focus() {} };
const recovery = { hidden: true };
let reloadCount = 0;
let focused = false;
let reloadHandler;
let resolveExit;
let rejectExit;
const storedPreferences = new Map([['kitty.hudStyle', 'classic']]);
const storageWrites = [];
const localStorage = {
    getItem(key) { return storedPreferences.get(key) ?? null; },
    setItem(key, value) { storageWrites.push([key, value]); storedPreferences.set(key, value); },
    removeItem(key) { storageWrites.push([key, null]); storedPreferences.delete(key); }
};
const disconnectReload = {
    addEventListener(name, handler) {
        assert.equal(name, 'click');
        reloadHandler = handler;
    },
    focus() { focused = true; }
};
const window = {
    innerWidth: 1280,
    innerHeight: 720,
    devicePixelRatio: 1,
    location: { reload() { reloadCount++; } },
    addEventListener() {},
    matchMedia: () => ({ addEventListener() {}, removeEventListener() {} })
};
const document = {
    documentElement: { clientWidth: 0, clientHeight: 0 },
    fullscreenElement: null,
    exitFullscreen() {
        return new Promise((resolve, reject) => {
            resolveExit = resolve;
            rejectExit = reject;
        });
    },
    getElementById(id) {
        return id === 'canvas' ? canvas : id === 'disconnect-recovery' ? recovery : disconnectReload;
    },
    addEventListener() {}
};

vm.runInNewContext(iife, { window, document, localStorage, Math });

async function main() {
    assert.equal(recovery.hidden, true);
    assert.equal(reloadCount, 0);
    assert.equal(focused, false);

    window.MapleWasmUI.showDisconnectRecovery();
    assert.equal(recovery.hidden, false);
    assert.equal(focused, true);
    assert.equal(reloadCount, 0);
    assert.equal(resolveExit, undefined);

    recovery.hidden = true;
    focused = false;
    document.fullscreenElement = canvas;
    window.MapleWasmUI.showDisconnectRecovery();
    assert.equal(recovery.hidden, true);
    resolveExit();
    await Promise.resolve();
    assert.equal(recovery.hidden, false);
    assert.equal(focused, true);

    recovery.hidden = true;
    focused = false;
    document.fullscreenElement = canvas;
    window.MapleWasmUI.showDisconnectRecovery();
    rejectExit(new Error('fullscreen exit rejected'));
    await Promise.resolve();
    assert.equal(recovery.hidden, false);
    assert.equal(focused, true);

    reloadHandler();
    assert.equal(reloadCount, 1);
    assert.deepEqual([...storedPreferences], [['kitty.hudStyle', 'classic']]);
    assert.deepEqual(storageWrites, []);
}

main().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
