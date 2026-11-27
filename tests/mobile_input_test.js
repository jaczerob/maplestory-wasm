const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

function target() {
    const listeners = new Map();
    return {
        addEventListener(name, listener) { listeners.set(name, [...(listeners.get(name) ?? []), listener]); },
        emit(name, data = {}) {
            let stopped = false;
            const event = { stopImmediatePropagation() { stopped = true; }, ...data };
            for (const listener of listeners.get(name) ?? []) if (!stopped) listener(event);
            return event;
        }
    };
}

const canvas = Object.assign(target(), {
    getBoundingClientRect: () => ({ left: 10, top: 20 }),
    setPointerCapture() {}
});
const editor = Object.assign(target(), {
    style: {}, hidden: true, value: '',
    focus() { this.focused = true; },
    blur() { this.focused = false; this.emit('blur'); },
    removeAttribute(name) { delete this[name]; }
});
const document = Object.assign(target(), {
    getElementById(id) { return id === 'canvas' ? canvas : editor; }
});
const window = Object.assign(target(), { MapleWasmUI: {}, PointerEvent: function () {} });
const calls = [];
const Module = { ccall(name, result, types, values) { calls.push([name, ...values]); } };
const html = fs.readFileSync('web/index.html', 'utf8');
const script = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)]
    .find(([, content]) => content.includes('createMapleBrowserInput'))[1];
vm.runInNewContext(script, { Module, document, window });
const input = window.MapleWasmUI.input;
// Emscripten's GLFW registers later, in the capture phase, and prevents Backspace.
const glfw = [];
window.addEventListener('keydown', event => {
    glfw.push(event.key);
    if (event.key === 'Backspace' || event.key === 'Tab') event.preventDefault();
}, true);
const press = (target, key, keyCode = 0, repeat = false) => window.emit('keydown', { target, key, keyCode, repeat,
    isComposing: false, prevented: false, preventDefault() { this.prevented = true; } });
const pointer = (id, x, y) => ({ pointerId: id, pointerType: 'touch',
    clientX: x, clientY: y, preventDefault() {} });

for (const target of [canvas, editor]) {
    let prevented = false;
    let stopped = false;
    window.emit('touchstart', {
        target,
        preventDefault() { prevented = true; },
        stopPropagation() { stopped = true; }
    });
    assert.equal(prevented, target === canvas);
    assert.equal(stopped, target === canvas);
}

input.beginFields();
input.addField(1, 3, 100, 40, 210, 66, 12, '');
input.endFields();
canvas.emit('pointerdown', pointer(10, 150, 70));
canvas.emit('pointerup', pointer(10, 150, 70));
assert.equal(editor.focused, true);
assert.equal(editor.type, 'password');
assert.equal(editor.hidden, false);
assert.equal(editor.style.top, '60px');
assert.deepEqual(calls, []);

editor.emit('compositionstart');
editor.value = 'pasted';
editor.emit('input');
editor.emit('compositionend');
assert.equal(press(editor, 'Enter').prevented, true);
input.flush();
assert.deepEqual(calls.splice(0), [
    ['browserText', 1, 3, '', 0],
    ['browserText', 1, 0, 'pasted', 6],
    ['browserText', 1, 1, 'pasted', 6],
    ['browserText', 1, 2, 'pasted', 6]
]);
assert.equal(editor.value, '');
assert.equal(editor.hidden, true);

// Soft-keyboard deletion stays native: iOS Backspace (held, it repeats) and Android's 229 reach the editor unprevented.
canvas.emit('pointerdown', pointer(19, 150, 70));
canvas.emit('pointerup', pointer(19, 150, 70));
editor.value = 'abc';
editor.emit('input');
for (const [key, keyCode, repeat] of [['Backspace', 8, false], ['Backspace', 8, true], ['Unidentified', 229, false]]) {
    assert.equal(press(editor, key, keyCode, repeat).prevented, false);
    editor.value = editor.value.slice(0, -1);
    editor.emit('input');
}
editor.value = 'xz';
editor.selectionEnd = 1;
assert.equal(press(editor, 'Backspace', 8).prevented, false);
editor.emit('input');
delete editor.selectionEnd;
assert.deepEqual(glfw, []);
// Game keys outside the editor still reach GLFW.
assert.equal(press(canvas, 'Backspace', 8).prevented, true);
assert.deepEqual(glfw, ['Backspace']);
assert.equal(press(editor, 'Enter').prevented, true);
input.flush();
assert.deepEqual(calls.splice(0), [
    ['browserText', 1, 3, '', 0],
    ['browserText', 1, 0, 'abc', 3],
    ['browserText', 1, 0, 'ab', 2],
    ['browserText', 1, 0, 'a', 1],
    ['browserText', 1, 0, '', 0],
    ['browserText', 1, 0, 'xz', 1],
    ['browserText', 1, 1, 'xz', 2],
    ['browserText', 1, 2, 'xz', 2]
]);
assert.equal(editor.hidden, true);

canvas.emit('pointerdown', pointer(14, 150, 70));
canvas.emit('pointerup', pointer(14, 150, 70));
input.flush();
calls.length = 0;
canvas.emit('pointerdown', pointer(15, 35, 45));
canvas.emit('pointerup', pointer(15, 35, 45));
assert.equal(editor.focused, true);
input.flush();
assert.equal(editor.focused, false);
assert.deepEqual(calls.splice(0), [
    ['browserTouch', 15, 0, 25, 25],
    ['browserTouch', 15, 2, 25, 25]
]);
input.flush();
assert.deepEqual(calls.splice(0), [['browserText', 1, 2, '', 0]]);

canvas.emit('pointerdown', pointer(11, 35, 45));
canvas.emit('pointermove', pointer(11, 40, 49));
canvas.emit('pointercancel', pointer(11, 40, 49));
canvas.emit('lostpointercapture', pointer(11, 40, 49));
input.flush();
assert.deepEqual(calls.splice(0), [
    ['browserTouch', 11, 0, 25, 25],
    ['browserTouch', 11, 1, 30, 29],
    ['browserTouch', 11, 3, 0, 0]
]);

canvas.emit('pointerdown', pointer(12, 32, 42));
input.setOrientation(true);
canvas.emit('pointerup', pointer(12, 32, 42));
canvas.emit('pointerdown', pointer(13, 150, 70));
canvas.emit('pointerup', pointer(13, 150, 70));
input.flush();
assert.deepEqual(calls.splice(0), [
    ['browserTouch', 12, 3, 0, 0]
]);
assert.equal(editor.focused, false);

input.setOrientation(false);
canvas.emit('pointerdown', pointer(16, 35, 45));
input.flush();
assert.deepEqual(calls.splice(0), [['browserTouch', 16, 0, 25, 25]]);
canvas.emit('pointermove', pointer(16, 40, 49));
canvas.emit('pointerdown', pointer(17, 35, 45));
canvas.emit('pointerup', pointer(17, 35, 45));
input.setOrientation(false, true);
canvas.emit('pointerup', pointer(16, 40, 49));
input.flush();
assert.deepEqual(calls.splice(0), [['browserTouch', 16, 3, 0, 0]]);

canvas.emit('pointerdown', pointer(18, 35, 45));
canvas.emit('pointerup', pointer(18, 35, 45));
input.flush();
assert.deepEqual(calls.splice(0), [
    ['browserTouch', 18, 0, 25, 25],
    ['browserTouch', 18, 2, 25, 25]
]);
