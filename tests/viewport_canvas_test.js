const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

const html = fs.readFileSync('web/index.html', 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];
const iife = script.slice(script.indexOf('(function ()'), script.indexOf('})();') + 4);
const canvas = { style: {}, addEventListener() {}, focus() {} };
const windowEvents = {};
const documentEvents = {};
const touchQuery = { matches: false, addEventListener() {} };
const window = {
    innerWidth: 1920,
    innerHeight: 1080,
    devicePixelRatio: 2,
    addEventListener: (name, callback) => windowEvents[name] = callback,
    matchMedia: name => name.includes('pointer') ? touchQuery : ({ addEventListener() {}, removeEventListener() {} })
};
const document = {
    documentElement: { clientWidth: 0, clientHeight: 0 },
    getElementById: () => canvas,
    addEventListener: (name, callback) => documentEvents[name] = callback
};
const calls = [];
const Module = {
    setCanvasSize(width, height) {
        calls.push(['size', width, height]);
        canvas.width = width;
        canvas.height = height;
        canvas.style.width = '';
        canvas.style.height = '';
    },
    ccall(...args) { calls.push(['metrics', ...structuredClone(args)]); }
};
vm.runInNewContext(iife, { window, document, Module, Math });

assert.equal(calls.length, 0);
assert.equal(canvas.style.width, '1920px');
window.MapleWasmUI.flushResize();
assert.equal(calls.length, 0);
window.MapleWasmUI.setRuntimeReady();
window.MapleWasmUI.flushResize();
assert.equal(calls.length, 0);
window.MapleWasmUI.applyScale();
assert.equal(calls.length, 0);
window.MapleWasmUI.flushResize();
assert.deepEqual(calls[0], ['size', 3840, 2160]);
assert.equal(canvas.style.width, '1920px');
assert.equal(canvas.style.height, '1080px');

window.devicePixelRatio = 1.25;
windowEvents.resize();
assert.equal(calls.length, 2);
window.MapleWasmUI.flushResize();
assert.deepEqual(calls[2], ['size', 2400, 1350]);
assert.equal(canvas.style.width, '1920px');

window.innerWidth = 4000;
window.innerHeight = 3000;
windowEvents.resize();
window.MapleWasmUI.flushResize();
const [width, height] = calls[4].slice(1);
assert.ok(width * height <= 8294400);
assert.equal(canvas.style.width, '4000px');
assert.equal(canvas.style.height, '3000px');

canvas.style.width = '75vw';
documentEvents.fullscreenchange();
window.MapleWasmUI.flushResize();
assert.equal(canvas.style.width, '4000px');

// Narrow desktop windows fit their canvas without opting into touch controls.
window.devicePixelRatio = 1;
window.innerWidth = 1000;
window.innerHeight = 600;
windowEvents.resize();
window.MapleWasmUI.flushResize();
assert.equal(canvas.style.width, '1000px');
assert.equal(canvas.style.height, '600px');
assert.deepEqual(calls.filter(call => call[0] === 'size').at(-1), ['size', 1000, 600]);
assert.deepEqual(calls.at(-1)[4].slice(7, 9), [0, 0]);
const minimumCalls = calls.length;
windowEvents.resize();
window.MapleWasmUI.flushResize();
assert.equal(calls.length, minimumCalls);

// Fit the usable viewport when scrollbars consume part of the browser width.
document.documentElement.clientWidth = 1485;
document.documentElement.clientHeight = 700;
window.innerWidth = 1500;
window.innerHeight = 700;
windowEvents.resize();
window.MapleWasmUI.flushResize();
assert.equal(canvas.style.width, '1485px');
assert.equal(canvas.style.height, '700px');
document.documentElement.clientWidth = 0;
document.documentElement.clientHeight = 0;
window.innerWidth = 0;
window.innerHeight = 0;
const validCalls = calls.length;
windowEvents.resize();
assert.equal(calls.length, validCalls);

// A suspended asset read must not receive WASM resize callbacks. Apply only the latest size.
window.innerWidth = 1600;
window.innerHeight = 900;
windowEvents.resize();
window.innerWidth = 1920;
window.innerHeight = 1080;
windowEvents.resize();
assert.equal(calls.length, validCalls);
window.MapleWasmUI.flushResize();
assert.deepEqual(calls.at(-2), ['size', 1920, 1080]);
assert.deepEqual(calls.at(-1)[4], [1920, 1080, 1, 0, 0, 1920, 1080, 0, 0, 0]);
assert.equal(calls.length, validCalls + 2);
window.MapleWasmUI.flushResize();
assert.equal(calls.length, validCalls + 2);

// Returning to the applied size before the next game tick cancels a queued resize.
window.innerWidth = 1600;
windowEvents.resize();
window.innerWidth = 1920;
windowEvents.resize();
window.MapleWasmUI.flushResize();
assert.equal(calls.length, validCalls + 2);

// A real rotation and the visible keyboard rectangle are separate signals.
window.innerWidth = 568;
window.innerHeight = 320;
window.navigator = { maxTouchPoints: 5 };
window.screen = { orientation: { type: 'landscape-primary' } };
touchQuery.matches = true;
window.getComputedStyle = () => ({ getPropertyValue: key => key === '--safe-left' ? '21px' : '0px' });
window.visualViewport = { width: 568, height: 190, offsetLeft: 0, offsetTop: 8 };
windowEvents.resize();
window.MapleWasmUI.flushResize();
assert.deepEqual(calls.at(-1)[4], [568, 320, 1, 21, 8, 568, 198, 1, 0, 0]);
const countBeforeKeyboardResize = calls.length;
window.visualViewport.height = 145;
windowEvents.resize();
window.MapleWasmUI.flushResize();
assert.equal(calls.length, countBeforeKeyboardResize + 1);
assert.deepEqual(calls.at(-1)[4], [568, 320, 1, 21, 8, 568, 153, 1, 0, 0]);
window.screen.orientation.type = 'portrait-primary';
windowEvents.resize();
window.MapleWasmUI.flushResize();
assert.equal(calls.at(-1)[4][8], 1);
