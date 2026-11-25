const assert = require('node:assert/strict');
const { spawn, spawnSync } = require('node:child_process');
const { once } = require('node:events');
const readline = require('node:readline');
const { setTimeout: sleep } = require('node:timers/promises');

const executable = process.argv[2];
assert.ok(executable, 'Pass the kitty-bot fixture executable path.');
const args = ['--assets', 'fixture-assets', '--character', 'Fixture'];
const env = {
    ...process.env,
    KITTY_BOT_ACCOUNT: 'fixture-account',
    KITTY_BOT_PASSWORD: 'fixture-password'
};

async function testInteractiveCommands() {
    const child = spawn(executable, args, { env, timeout: 5000 });
    const exit = once(child, 'close');
    const lines = readline.createInterface({ input: child.stdout });
    const responses = lines[Symbol.asyncIterator]();
    async function command(text) {
        child.stdin.write(`${text}\n`);
        const { done, value } = await responses.next();
        assert.equal(done, false, `Missing response for ${text}`);
        return JSON.parse(value);
    }

    try {
        const ready = await command('wait map-ready 2000');
        assert.equal(ready.ok, true);
        assert.equal(ready.map_ready, true);
        assert.equal(ready.map_id, 100000000);
        assert.equal(ready.connected, true);
        assert.deepEqual(await command('inspect'), { ok: true, fixture: true });
        assert.equal((await command('act fixture valid')).ok, true);
        assert.equal((await command('act fixture invalid')).error, 'invalid-action');

        const pressed = await command('press ArrowRight');
        assert.equal(pressed.ok, true);
        assert.ok(pressed.x > ready.x);
        const held = await command('hold ArrowRight 32');
        assert.equal(held.ok, true);
        assert.ok(held.x >= pressed.x + 4);

        let later;
        do {
            await sleep(10);
            later = await command('state');
        } while (later.tick <= held.tick);
        assert.equal(later.x, held.x, 'Hold did not release its key.');

        assert.equal((await command('press ArrowUp')).ok, true);
        const destination = await command('wait map 200000000 2000');
        assert.equal(destination.ok, true);
        assert.equal(destination.map_id, 200000000);
        assert.equal((await command('wait map 300000000 40')).error, 'timeout');

        assert.equal((await command('hold ArrowRight -1')).error, 'invalid-command');
        assert.equal((await command('press UnknownKey')).error, 'invalid-command');
        assert.equal((await command('quit')).ok, true);
        assert.deepEqual(await exit, [0, null]);
    } finally {
        lines.close();
        if (child.exitCode === null)
            child.kill();
        await exit;
    }
}

function testStartupAndTimeout() {
    const assets = spawnSync(executable, ['--check-assets', 'fixture-assets'], { encoding: 'utf8', timeout: 5000 });
    assert.equal(assets.status, 0, assets.stderr);
    assert.deepEqual(JSON.parse(assets.stdout), { ok: true });
    const missing = spawnSync(executable, ['--check-assets', 'missing-assets'], { encoding: 'utf8', timeout: 5000 });
    assert.equal(missing.status, 1);
    assert.match(missing.stderr, /Asset directory unavailable/);

    const offline = spawnSync(executable, [...args, '--host', 'offline'], { env, encoding: 'utf8', timeout: 5000 });
    assert.equal(offline.status, 1);
    assert.equal(offline.stdout, '');
    assert.match(offline.stderr, /Server unavailable/);
    assert.doesNotMatch(offline.stderr, /fixture-account|fixture-password/);

    const stalled = spawnSync(executable, [...args, '--host', 'stalled'], {
        env, encoding: 'utf8', timeout: 5000, input: 'press ArrowRight\nwait map-ready 40\nstate\n'
    });
    assert.equal(stalled.status, 0, stalled.stderr);
    const [press, timeout, state] = stalled.stdout.trim().split('\n').map(JSON.parse);
    assert.equal(press.error, 'map-not-ready');
    assert.equal(timeout.error, 'timeout');
    assert.equal(timeout.map_ready, false);
    assert.equal(state.x, 0);
    assert.ok(state.tick > 0, 'The client stopped ticking while waiting.');
}

testStartupAndTimeout();
testInteractiveCommands().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
