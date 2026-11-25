import { spawn } from 'node:child_process';
import { readFile, writeFile } from 'node:fs/promises';
import { createInterface } from 'node:readline';
import { setTimeout as delay } from 'node:timers/promises';

const [profilesPath, catalogPath, reportPath] = process.argv.slice(2);
if (!reportPath || !process.env.KITTY_BOT || !process.env.KITTY_ASSETS) {
    console.error('Use KITTY_BOT and KITTY_ASSETS with maple-island-qa.mjs PROFILES CATALOG REPORT.');
    process.exit(2);
}

const profiles = JSON.parse(await readFile(profilesPath));
const catalog = catalogPath === '-' ? { fields: {}, quests: [] } : JSON.parse(await readFile(catalogPath));
const results = [];
const visited = new Set();
const runStarted = new Date().toISOString();

function assert(condition, message) {
    if (!condition) throw new Error(message);
}

function sanitize(value) {
    let message = String(value);
    for (const profile of Object.values(profiles)) {
        for (const secret of [profile.account, profile.password, profile.character]) {
            if (secret) message = message.replaceAll(secret, '<fixture>');
        }
    }
    return message;
}

class Bot {
    constructor(role) {
        this.role = role;
        this.profile = profiles[role];
        assert(this.profile, `Missing ${role} fixture`);
        this.child = spawn(process.env.KITTY_BOT, [
            '--assets', process.env.KITTY_ASSETS, '--host', process.env.KITTY_BOT_HOST || '127.0.0.1',
            '--character', this.profile.character, '--channel', String(this.profile.channel ?? 1)
        ], {
            env: { ...process.env, KITTY_BOT_ACCOUNT: this.profile.account, KITTY_BOT_PASSWORD: this.profile.password },
            stdio: ['pipe', 'pipe', 'pipe']
        });
        this.child.stdin.on('error', () => {});
        this.error = '';
        this.child.stderr.on('data', bytes => { this.error = (this.error + sanitize(bytes.toString())).slice(-800); });
        this.exited = new Promise(resolve => {
            this.child.once('close', (code, signal) => { this.exitStatus = signal ?? code; resolve(); });
            this.child.once('error', error => { this.error = sanitize(error.message); resolve(-1); });
        });
        this.lines = createInterface({ input: this.child.stdout })[Symbol.asyncIterator]();
    }

    async send(command, expectedError) {
        const safe = sanitize(command);
        assert(this.child.exitCode === null && !this.child.killed, `${this.role} already exited: ${this.error}`);
        this.child.stdin.write(`${command}\n`);
        const { value, done } = await this.lines.next();
        if (done) {
            await Promise.race([this.exited, delay(500)]);
            const last = this.lastObservation;
            const location = last ? ` after map ${last.map_id} at ${last.x},${last.y} with HP ${last.hp}` : '';
            throw new Error(`${this.role} exited (${this.exitStatus ?? 'unknown'}) during ${safe}${location}: ${this.error}`);
        }
        const reply = JSON.parse(value);
        if (command === 'inspect' && reply.ok) this.lastObservation = reply;
        if (expectedError) assert(reply.error === expectedError, `${safe}: expected ${expectedError}, got ${reply.error ?? 'ok'}`);
        else assert(reply.ok, `${safe}: ${reply.error ?? reply.phase ?? 'command failed'}${reply.login_error ? ` (${reply.login_error})` : ''}`);
        if (reply.map_id != null && reply.map_id >= 0 && reply.ok && reply.map_ready !== false) visited.add(reply.map_id);
        return reply;
    }

    inspect() { return this.send('inspect'); }
    async close() {
        this.child.stdin.end();
        const exited = await Promise.race([this.exited.then(() => true), delay(2000, false, { ref: false })]);
        if (!exited) this.child.kill();
        await this.exited;
    }
}

async function check(role, name, task) {
    try {
        const evidence = await task();
        results.push({ role, name, status: 'pass', evidence: sanitize(evidence ?? '') });
        console.log(`PASS ${role} · ${name}`);
        return true;
    } catch (error) {
        results.push({ role, name, status: 'fail', evidence: sanitize(error.message) });
        console.log(`FAIL ${role} · ${name} · ${sanitize(error.message)}`);
        return false;
    }
}

function blocked(role, name, evidence) {
    results.push({ role, name, status: 'blocked', evidence });
    console.log(`BLOCKED ${role} · ${name} · ${evidence}`);
}

async function until(bot, predicate, ms = 3000, description = 'state change') {
    const deadline = Date.now() + ms;
    for (;;) {
        const state = await bot.inspect();
        if (predicate(state)) return state;
        assert(Date.now() < deadline, `${description} timed out on map ${state.map_id} at ${state.x},${state.y}`);
        await delay(90);
    }
}

const count = (state, id, tab) => state.inventory.filter(item => item.item === id && (tab == null || item.tab === tab))
    .reduce((total, item) => total + item.count, 0);
const active = state => [...state.started, ...state.progress];
const metric = state => state.inventory.reduce((total, item) => total + item.count, state.meso);
const dist = (a, b) => Math.abs(a.x - b.x) + Math.abs(a.y - b.y) * 2;

function offerable(quest, state) {
    const start = quest.Start;
    return state.level >= start.MinLevel && (!start.MaxLevel || state.level <= start.MaxLevel) &&
        !active(state).includes(quest.ID) && !state.complete.includes(quest.ID) &&
        (start.Items ?? []).every(item => count(state, item.ID) >= item.Count) &&
        (start.Quests ?? []).every(required => required.Status === 2 ? state.complete.includes(required.ID)
            : required.Status === 1 ? active(state).includes(required.ID)
                : !state.complete.includes(required.ID) && !active(state).includes(required.ID));
}

async function walk(bot, goal, tolerance = 17) {
    let previous;
    let still = 0;
    for (let attempt = 0; attempt < 22; attempt++) {
        const state = await bot.inspect();
        if (Math.abs(goal.x - state.x) <= tolerance) return state;
        if (previous && Math.abs(state.x - previous.x) < 3) still++;
        else still = 0;
        previous = state;
        const dx = goal.x - state.x;
        const key = dx > 0 ? 'ArrowRight' : 'ArrowLeft';
        if (state.dialog || state.notice) await bot.send('press Escape');
        await bot.send(`hold ${key}${still ? '+Alt' : ''} ${Math.min(950, Math.max(85, Math.abs(dx) * 6 - 45))}`);
    }
    const state = await bot.inspect();
    throw new Error(`could not reach x=${goal.x} from ${state.x},${state.y} on map ${state.map_id}`);
}

async function approach(bot, target, tolerance = 18) {
    let state = await bot.inspect();
    if (target.y < state.y - 75) {
        const candidates = state.climbs.filter(climb => Math.abs(state.y - climb.y2) < 75 && climb.y1 < state.y - 40);
        candidates.sort((a, b) => Math.abs(a.x - target.x) - Math.abs(b.x - target.x));
        if (candidates.length) {
            await walk(bot, candidates[0], 5);
            await bot.send('hold ArrowUp 1500');
        }
    } else if (target.y > state.y + 90) {
        await bot.send('hold ArrowDown+Alt 250');
        await delay(240);
    }
    state = await walk(bot, target, tolerance);
    return state;
}

async function talk(bot, npcId) {
    const state = await bot.inspect();
    if (state.dialog || state.notice) await bot.send('press Escape');
    await until(bot, now => now.npcs.some(candidate => candidate.id === npcId), 2500, `NPC ${npcId} spawn`);
    await bot.send(`act talk ${npcId}`);
    return until(bot, observed => observed.dialog || observed.shop.length || observed.notice, 2000, `NPC ${npcId} response`);
}

async function dialogue(bot, initial, desired, maxSteps = 14, answers = []) {
    let state = initial;
    let question = 0;
    for (let step = 0; step < maxSteps; step++) {
        if (!state.dialog || desired?.(state)) return state;
        if (state.dialog.options.length) {
            const options = state.dialog.options;
            const option = options.findIndex(text => /quest|accept|help|training|yes|go on/i.test(text));
            await bot.send(`act dialog-select ${answers[question++] ?? Math.max(option, 0)}`);
        } else {
            await bot.send('act dialog-next');
        }
        const deadline = Date.now() + 1100;
        do {
            await delay(95);
            state = await bot.inspect();
        } while (!state.dialog && !desired?.(state) && Date.now() < deadline);
    }
    return state;
}

async function usePortal(bot, portal) {
    await delay(420);
    let before, after;
    for (let attempt = 0; attempt < 3; attempt++) {
        before = await approach(bot, portal, 10);
        await bot.send('press ArrowUp');
        try {
            return await bot.send(`wait map ${portal.to} 1450`);
        } catch {
            after = await bot.inspect();
            if (after.map_id !== before.map_id || after.dialog) break;
        }
    }
    throw new Error(`portal ${portal.name} ${before.map_id}→${portal.to} near ${before.x},${before.y} returned map ${after.map_id}${after.dialog ? ' with dialogue' : ''}`);
}

async function tryQuest(bot, start) {
    const prior = await bot.inspect();
    const initial = await talk(bot, start);
    assert(initial.dialog, `NPC ${start} did not open a quest conversation`);
    const changed = await dialogue(bot, initial,
        state => active(state).some(id => !active(prior).includes(id)) || state.complete.some(id => !prior.complete.includes(id)));
    const done = changed.complete.find(id => !prior.complete.includes(id));
    if (done != null) return { id: done, complete: true };
    const started = active(changed).find(id => !active(prior).includes(id));
    assert(started != null, `NPC ${start} dialogue closed or stalled without a new quest record`);
    return { id: started, complete: false };
}

async function questBranches(bot) {
    if (!await ready(bot)) return;
    for (const [id, npc, stage, actions = {}] of bot.profile.checks) {
        const name = catalog.questNames?.[id];
        await check(bot.role, `quest ${id} ${stage}`, async () => {
            for (let i = 0; i < (actions.kills ?? 0); i++) await killMob(bot);
            for (const field of [actions.field].flat().filter(Boolean)) {
                if ((await bot.inspect()).map_id !== field) await travelTo(bot, field);
            }
            const before = await bot.inspect();
            const isDone = stage === 'complete' ? state => state.complete.includes(id)
                : state => active(state).includes(id);
            assert(!isDone(before), 'fixture already has the target status');
            const initial = await talk(bot, npc);
            assert(initial.dialog, `NPC ${npc} did not open dialogue`);
            const options = initial.dialog.options;
            const label = stage === 'complete' ? /^(Complete|Check completion): / : /^Available: /;
            const index = options.findIndex(option => label.test(option) && option.replace(label, '') === name);
            const hasMenu = options.some(option => /^(Available|Complete|Check completion|In progress): /.test(option));
            if (stage === 'unavailable') {
                assert(index === -1, `${name} appeared before its prerequisites`);
                return `NPC ${npc} offered no available option for ${name}`;
            }
            if (hasMenu) {
                assert(index >= 0, `NPC ${npc} choices were ${options.join(' | ')}`);
                await bot.send(`act dialog-select ${index}`);
            }
            const after = await dialogue(bot, hasMenu ? await bot.inspect() : initial, isDone, 20, actions.answers);
            assert(isDone(after), `quest state did not change at NPC ${npc}. Last prompt: ${after.dialog?.prompt ?? 'closed'}`);
            return `${name} updated in the journal. EXP ${before.exp}→${after.exp}, level ${before.level}→${after.level}`;
        });
    }
}

async function travelTo(bot, destination) {
    const current = await bot.inspect();
    if (current.dialog) await bot.send('press Escape');
    const training = [1010100, 1010200, 1010300, 1010400].includes(destination);
    const portal = current.portals.find(entry => training ? entry.script === 'entertraining' : entry.to === destination);
    assert(portal, `map ${current.map_id} has no visible portal for ${destination}`);
    const next = await usePortal(bot, { ...portal, to: destination });
    return `${current.map_id} → ${next.map_id} via ${portal.name}`;
}

async function sideFields(bot) {
    if (!await ready(bot)) return;
    for (const destination of bot.profile.portals) {
        const passed = await check(bot.role, `side field portal to ${destination}`, () => travelTo(bot, destination));
        if (!passed) break;
    }
}

async function trainingGate(bot) {
    if (!await ready(bot)) return;
    await check(bot.role, 'Mai training entrance rejects an untrained character', async () => {
        const current = await bot.inspect();
        const portal = current.portals.find(entry => entry.script === 'entertraining');
        assert(portal, 'training portal missing');
        const at = await approach(bot, portal, 8);
        assert(dist(at, portal) < 40, `training entrance is at ${portal.x},${portal.y}. Reached ${at.x},${at.y}`);
        await bot.send('press ArrowUp');
        const after = await until(bot, observed => observed.chat_lines > at.chat_lines, 1800, 'training rejection message');
        assert(after.map_id === current.map_id, `unexpected destination ${after.map_id}`);
        return 'received a rejection message and remained on the same field';
    });
}

async function explore(bot) {
    if (!await ready(bot)) return;
    await check(bot.role, 'walk, reverse and face both directions', async () => {
        const start = await bot.inspect();
        const left = await bot.send('hold ArrowLeft 640');
        const right = await bot.send('hold ArrowRight 700');
        assert(left.x < start.x && right.x > left.x, `observed ${start.x} → ${left.x} → ${right.x}`);
        return `x ${start.x} → ${left.x} → ${right.x}`;
    });
    await check(bot.role, 'standing jump and landing', async () => {
        const floor = await bot.inspect();
        const airborne = await bot.send('hold Alt 150');
        assert(airborne.y < floor.y - 5, `y ${floor.y} → ${airborne.y}`);
        const landed = await until(bot, state => Math.abs(state.y - floor.y) < 5, 2200, 'landing');
        return `y ${floor.y} → ${airborne.y} → ${landed.y}`;
    });
    await check(bot.role, 'directional jump', async () => {
        const start = await bot.inspect();
        const airborne = await bot.send('hold ArrowRight+Alt 210');
        assert(airborne.x > start.x && airborne.y < start.y, `position ${start.x},${start.y} → ${airborne.x},${airborne.y}`);
        return `position ${start.x},${start.y} → ${airborne.x},${airborne.y}`;
    });
    await climbTest(bot, true);
    await check(bot.role, 'reject an NPC interaction outside the current field', async () => {
        await bot.send('act talk 9999999', 'npc-not-on-field');
        return 'NPC absent from the current field rejected';
    });

    const state = await bot.inspect();
    const startNPCs = [...new Set((catalog.quests ?? []).filter(q => offerable(q, state))
        .map(q => q.Start.NPC).filter(id => state.npcs.some(npc => npc.id === id)))];
    const local = [...startNPCs, ...state.npcs.map(npc => npc.id).filter(id => !startNPCs.includes(id))];
    let accepted = null;
    for (const id of local.slice(0, 3)) {
        await check(bot.role, `NPC ${id} conversation and quest offer`, async () => {
            const offered = await tryQuest(bot, id);
            accepted = offered;
            return `quest ${offered.id} ${offered.complete ? 'completed' : 'accepted'}`;
        });
        if (accepted) break;
    }
    if (accepted?.complete) results.push({ role: bot.role, name: 'quest completion', status: 'pass', evidence: `quest ${accepted.id} completed` });
    else if (accepted) {
        const quest = catalog.quests.find(q => q.ID === accepted.id);
        const target = quest?.Complete.NPC || quest?.EndAct.NPC;
        if (target && (await bot.inspect()).npcs.some(npc => npc.id === target)) {
            await check(bot.role, `hand in quest ${accepted.id}`, async () => {
                await dialogue(bot, await talk(bot, target), now => now.complete.includes(accepted.id));
                await until(bot, now => now.complete.includes(accepted.id), 1500, 'quest completion');
                return `quest ${accepted.id} in completed journal`;
            });
        } else blocked(bot.role, 'quest hand-in', `quest ${accepted.id} requires travel or an outside objective`);
    } else blocked(bot.role, 'quest hand-in', 'no starter quest reached the active journal');

    if ((await bot.inspect()).dialog) await bot.send('press Escape');
    const route = new Set();
    for (let step = 0; step < 9; step++) {
        const current = await bot.inspect();
        route.add(current.map_id);
        if (current.map_id !== state.map_id) {
            const localQuests = catalog.quests.filter(q => offerable(q, current) && current.npcs.some(npc => npc.id === q.Start.NPC));
            const npc = localQuests[0]?.Start.NPC;
            if (npc) {
                let acceptedHere;
                await check(bot.role, `quest at NPC ${npc} on map ${current.map_id}`, async () => {
                    acceptedHere = await tryQuest(bot, npc);
                    if (!acceptedHere.complete && localQuests.some(q => q.ID === acceptedHere.id && q.Complete.NPC === npc)) {
                        if (acceptedHere.id === 1021) {
                            const before = await bot.inspect();
                            await bot.send('act use 2010007');
                            await until(bot, now => now.hp > before.hp && count(now, 2010007) < count(before, 2010007), 3000, 'Roger’s Apple restore');
                        }
                        const after = await dialogue(bot, await talk(bot, npc), now => now.complete.includes(acceptedHere.id));
                        acceptedHere.complete = after.complete.includes(acceptedHere.id);
                    }
                    return `quest ${acceptedHere.id} ${acceptedHere.complete ? 'completed' : 'accepted'}`;
                });
                if ((await bot.inspect()).dialog) await bot.send('press Escape');
            }
        }
        const candidate = current.portals.filter(p => p.type !== 0 && p.to !== current.map_id
            && (catalog.fields[p.to] || catalogPath === '-' && p.to <= 3000000)
            && !route.has(p.to) && !p.script && p.to !== 0)
            .sort((a, b) => b.to - a.to || dist(current, a) - dist(current, b))[0];
        if (!candidate) break;
        const passed = await check(bot.role, `field portal ${current.map_id} → ${candidate.to}`, async () => {
            const next = await usePortal(bot, candidate);
            return `loaded destination ${next.map_id}`;
        });
        if (!passed) break;
    }
}

async function climbTest(bot, ladder) {
    const name = ladder ? 'ladder ascent and descent' : 'rope ascent and descent';
    const geometry = await bot.inspect();
    const climb = geometry.climbs.filter(item => item.ladder === ladder && item.y2 - item.y1 > 45)
        .sort((a, b) => Math.abs(a.y2 - geometry.y) * 2 + Math.abs(a.x - geometry.x) -
            Math.abs(b.y2 - geometry.y) * 2 - Math.abs(b.x - geometry.x))[0];
    if (!climb) { blocked(bot.role, name, `no ${ladder ? 'ladder' : 'rope'} on current field`); return; }
    await check(bot.role, name, async () => {
        await approach(bot, { x: climb.x, y: climb.y2 }, 6);
        const repeat = await bot.inspect();
        if (climb.y1 > repeat.y - 20) await bot.send('hold ArrowDown 380');
        const before = await bot.inspect();
        await bot.send('hold ArrowUp 420');
        let ascent = await bot.inspect();
        if (!ascent.climbing) {
            await bot.send('hold ArrowUp+Alt 430');
            ascent = await bot.inspect();
        }
        assert(ascent.climbing && ascent.y < before.y, `did not ascend at x=${climb.x}, y=${before.y}→${ascent.y}`);
        await bot.send('hold ArrowDown 220');
        const descent = await bot.inspect();
        assert(descent.y > ascent.y, `did not descend y=${ascent.y}→${descent.y}`);
        await bot.send('hold ArrowDown 530');
        return `y ${before.y} → ${ascent.y} → ${descent.y}`;
    });
}

async function trail(bot) {
    if (!await ready(bot)) return;
    let current = await bot.inspect();
    const seat = current.seats.slice().sort((a, b) => dist(current, a) - dist(current, b))[0];
    if (seat) {
        await check(bot.role, 'map seating and standing', async () => {
            for (const x of [432, 602]) {
                const here = await bot.inspect();
                const ladder = here.climbs.find(item => item.x === x);
                if (!ladder || here.y < ladder.y1 + 35) continue;
                await walk(bot, ladder, 6);
                await bot.send('hold ArrowUp 2600');
            }
            await walk(bot, seat, 6);
            await bot.send('act sit');
            await until(bot, state => state.sitting, 1500, 'seated pose');
            await bot.send('press Alt');
            await until(bot, state => !state.sitting, 1500, 'standing pose');
            return 'seated and stood via normal controls';
        });
    } else blocked(bot.role, 'map seating and standing', 'fixture field has no seats');

    for (const nextId of [1020000, 2000000]) {
        current = await bot.inspect();
        if (current.map_id >= nextId) continue;
        const p = current.portals.find(portal => portal.to === nextId && portal.type === 2);
        if (!p) { blocked(bot.role, `route to ${nextId}`, `no connecting portal from ${current.map_id}`); break; }
        const passed = await check(bot.role, `field portal ${current.map_id} → ${nextId}`, async () => {
            const mapped = await usePortal(bot, p);
            return `loaded destination ${mapped.map_id}`;
        });
        if (!passed) break;
        if (nextId === 1020000) await upperDeck(bot);
    }

    current = await bot.inspect();
    if (current.map_id === 2000000) await harbor(bot);
    else blocked(bot.role, 'Southperry and ship to Victoria Island', 'Southperry was not reached');
}

async function harbor(bot) {
    const current = await bot.inspect();
    if (catalog.quests.some(quest => quest.Start.NPC === 20002 && offerable(quest, current))) {
        await check(bot.role, 'Southperry quest conversation', async () => {
            const offered = await tryQuest(bot, 20002);
            return `quest ${offered.id} ${offered.complete ? 'completed' : 'accepted'}`;
        });
    }
    const reached = await check(bot.role, 'Shanks departure and declining travel', async () => {
        const offer = await talk(bot, 22000);
        assert(offer.dialog, 'Shanks did not open departure dialogue');
        await bot.send('act dialog-decline');
        const declined = await until(bot, state => /things to do here/i.test(state.dialog?.prompt ?? ''), 2600, 'Shanks decline response');
        await dialogue(bot, declined);
        const result = await until(bot, state => !state.dialog, 1500, 'departure dismissed');
        assert(result.map_id === 2000000, 'declining departure changed map');
        return 'opened departure dialogue and stayed on Maple Island after dismissal';
    });
    if (reached) await check(bot.role, 'Shanks launch gate preserves the fare', async () => {
        const prior = await bot.inspect();
        await talk(bot, 22000);
        const fresh = await until(bot, state => /take this ship/i.test(state.dialog?.prompt ?? ''), 2600, 'fresh departure offer');
        const result = await dialogue(bot, fresh, state => /Victoria Island is not open yet/i.test(state.dialog?.prompt ?? '') || state.map_id !== prior.map_id);
        if (result.map_id !== prior.map_id) {
            assert(result.meso < prior.meso, 'fare did not reduce mesos');
            return `arrived at ${result.map_id}; mesos ${prior.meso}→${result.meso}`;
        }
        assert(/Victoria Island is not open yet/i.test(result.dialog?.prompt ?? '') && result.meso === prior.meso,
            `Shanks left map ${result.map_id}, mesos ${prior.meso}→${result.meso}, dialogue ${result.dialog?.prompt?.slice(0, 100) ?? 'closed'}`);
        return 'authored Victoria Island launch gate kept the character and fare on Maple Island';
    });
}

async function upperDeck(bot) {
    await check(bot.role, 'same-field portal to the upper deck', async () => {
        const start = await bot.inspect();
        const bottom = start.portals.find(portal => portal.name === 'bottom00');
        assert(bottom, 'bottom deck portal not present');
        await delay(430);
        await approach(bot, bottom, 8);
        const lower = await bot.inspect();
        await bot.send('press ArrowUp');
        const upper = await until(bot, state => state.map_id === start.map_id && state.y < lower.y - 100, 1800, 'upper-deck arrival');
        return `same field, y ${lower.y}→${upper.y}`;
    });
}

async function skillCast(bot) {
    if (!await ready(bot)) return;
    await check(bot.role, 'cast the learned Three Snails skill', async () => {
        const before = await until(bot, state => state.mobs.length && state.snails > 0, 4500, 'learned skill and live targets');
        for (let attempt = 0; attempt < 4; attempt++) {
            const current = await bot.inspect();
            if (current.mp < before.mp) return `server updated MP ${before.mp}→${current.mp}`;
            const target = current.mobs.slice().sort((a, b) => dist(current, a) - dist(current, b))[0];
            if (target && dist(current, target) > 120) await approach(bot, target, 25);
            if (target) await bot.send(`press ${target.x > current.x ? 'ArrowRight' : 'ArrowLeft'}`);
            await bot.send('act use-skill 1000');
            await delay(650);
        }
        const after = await bot.inspect();
        assert(after.mp < before.mp, `MP ${before.mp}→${after.mp} after holding an eligible skill`);
        return `server updated MP ${before.mp}→${after.mp}`;
    });
}

async function ready(bot) {
    return check(bot.role, 'login and initial map', async () => {
        const state = await bot.send('wait map-ready 15000');
        assert(state.map_id === bot.profile.map, `observed ${state.map_id}, expected fixture map ${bot.profile.map}`);
        return `loaded map ${state.map_id}`;
    });
}

async function killMob(bot) {
    const before = await until(bot, state => state.mobs.length, 3000, 'field mobs');
    let state = before;
    for (let attempt = 0; attempt < 12; attempt++) {
        assert(!state.dead, 'character died before the kill');
        const target = [...state.mobs].sort((a, b) => dist(state, a) - dist(state, b))[0];
        if (!target) break;
        const facing = target.x < state.x ? 'ArrowLeft' : 'ArrowRight';
        if (dist(state, target) > 100) await approach(bot, { x: target.x + (target.x < state.x ? 24 : -24), y: target.y }, 22);
        await bot.send(`press ${facing}`);
        await bot.send('hold Control 900');
        await delay(160);
        state = await bot.inspect();
        if (state.exp > before.exp || state.level > before.level) return state;
    }
    throw new Error(`EXP did not increase on map ${state.map_id}`);
}

async function partyExperience(attacker, observer) {
    if (!(await Promise.all([ready(attacker), ready(observer)])).every(Boolean)) return;
    await check('xp', 'same-field nonmember receives no kill experience', async () => {
        const before = await observer.inspect();
        const won = await killMob(attacker);
        const after = await observer.inspect();
        assert(after.exp === before.exp && after.level === before.level && after.map_id === won.map_id,
            'nonmember gained experience or left the hunting field');
        return `attacker EXP ${won.exp}, separate character EXP ${before.exp}→${after.exp}`;
    });
    const joined = await check('xp', 'both hunting characters join one party', async () => {
        await attacker.send('act party-create');
        const group = await until(attacker, current => current.party_id > 0, 3000, 'party creation');
        await attacker.send(`act party-invite ${observer.profile.character}`);
        await until(observer, current => current.invite === group.party_id, 3000, 'hunting party invite');
        await observer.send('act party-accept');
        await Promise.all([attacker, observer].map(bot => until(bot,
            current => current.party_id === group.party_id && current.party_size === 2, 3500, 'hunting party roster')));
        return 'both clients showed the same two-member hunting party';
    });
    if (!joined) {
        blocked('xp', 'party experience sharing', 'the second character did not join');
        return;
    }
    try {
        await check('xp', 'an idle party member receives kill experience', async () => {
            const [beforeAttacker, beforeObserver] = await Promise.all([attacker.inspect(), observer.inspect()]);
            const won = await killMob(attacker);
            const rewarded = await until(observer, current => current.exp > beforeObserver.exp || current.level > beforeObserver.level,
                3500, 'party experience sharing');
            assert(rewarded.map_id === won.map_id && !rewarded.dead, 'observer left the field or died');
            return `attacker EXP ${beforeAttacker.exp}→${won.exp}, idle member EXP ${beforeObserver.exp}→${rewarded.exp}`;
        });
    } finally {
        await observer.send('act party-leave');
        await attacker.send('act party-leave');
    }
}

async function tradeItems(seller, buyer) {
    if (!(await Promise.all([ready(seller), ready(buyer)])).every(Boolean)) return;
    const invite = async () => {
        await seller.send(`act trade-invite ${buyer.profile.character}`);
        await until(buyer, current => current.trade_invite, 2500, 'trade invitation');
    };
    const join = async () => {
        await invite();
        await buyer.send('act trade-accept');
        await Promise.all([seller, buyer].map(bot => until(bot, current => current.trade_joined, 2800, 'trade partner')));
    };
    const create = async () => {
        await seller.send('act trade-create');
        await until(seller, current => current.trade_room, 2500, 'trade room');
    };

    const declined = await check('trade', 'decline a trade invitation', async () => {
        await buyer.send('act trade-accept', 'no-trade-invite');
        await create();
        await invite();
        await buyer.send('act trade-decline');
        await until(seller, current => current.trade_result === 2, 2500, 'trade decline');
        assert(!(await buyer.inspect()).trade_room, 'decline opened a room for the recipient');
        return 'recipient stayed out and the initiator received a decline';
    });
    if (!declined) return;
    const cancelled = await check('trade', 'cancel a joined trade', async () => {
        await join();
        const before = await buyer.inspect();
        await buyer.send(`act trade-meso ${before.meso + 1}`);
        await delay(420);
        assert((await buyer.inspect()).trade_offer === 0, 'unaffordable offer was accepted');
        await buyer.send('act trade-meso 25');
        await until(buyer, current => current.trade_offer === 25, 2500, 'affordable meso offer');
        await seller.send('act trade-cancel');
        await Promise.all([seller, buyer].map(bot => until(bot, current => !current.trade_room, 2500, 'trade cancellation')));
        return 'unaffordable offer was rejected and cancellation closed both trade rooms';
    });
    if (!cancelled) return;
    await check('trade', 'exchange an item for mesos after both players confirm', async () => {
        await create();
        await join();
        const item = seller.profile.tradeItem;
        assert(count(await seller.inspect(), item) === 1 && count(await buyer.inspect(), item) === 0,
            'trade fixtures must hold one and zero of the offered item');
        await seller.send(`act trade-item ${item}`);
        await buyer.send('act trade-meso 100');
        await until(buyer, current => current.trade_offer === 100, 2500, 'valid trade offer');
        await seller.send('act trade-confirm');
        await delay(420);
        assert((await seller.inspect()).trade_room && (await buyer.inspect()).trade_room,
            'trade closed after one confirmation');
        await buyer.send('act trade-confirm');
        await Promise.all([seller, buyer].map(bot => until(bot, current => !current.trade_room, 3500, 'completed trade')));
        const settled = await Promise.all([seller.inspect(), buyer.inspect()]);
        assert(settled.every(current => current.trade_result === 7),
            `trade closed with server results ${settled.map(current => current.trade_result).join(', ')}`);
        return 'both clients received the success result after the second confirmation';
    });
}

async function tradeSettlement(seller, buyer) {
    if (!(await Promise.all([ready(seller), ready(buyer)])).every(Boolean)) return;
    await check('trade', 'trade balances and item ownership survive reconnect', async () => {
        const [first, second] = await Promise.all([seller.inspect(), buyer.inspect()]);
        const item = seller.profile.tradeItem;
        assert(count(first, item) === 0 && count(second, item) === 1, 'offered item did not transfer exactly once');
        assert(first.meso === seller.profile.tradeBalance && second.meso === buyer.profile.tradeBalance,
            `reconnected balances were ${first.meso} and ${second.meso}`);
        return `one item moved to the buyer, with balances ${first.meso} and ${second.meso}`;
    });
}

async function hunt(bot) {
    if (!await ready(bot)) return;
    await check(bot.role, 'usable potion and health recovery', async () => {
        const prior = await bot.inspect();
        await bot.send('act use 2000000');
        const after = await until(bot, state => count(state, 2000000) === count(prior, 2000000) - 1 && state.hp > prior.hp,
            2600, 'potion consumed and HP recovered');
        return `HP ${prior.hp}→${after.hp} and one potion consumed`;
    });
    await check(bot.role, 'ability point spending', async () => {
        const prior = await bot.inspect();
        await bot.send('act spend-str');
        const after = await until(bot, state => state.ap + 1 === prior.ap && state.str === prior.str + 1, 2600, 'AP and STR update');
        return `STR ${prior.str}→${after.str}, AP ${prior.ap}→${after.ap}`;
    });
    await check(bot.role, 'spend beginner skill point', async () => {
        const before = await bot.inspect();
        await bot.send('act spend-skill 1000');
        const after = await until(bot, state => state.snails === before.snails + 1, 2300, 'Three Snails level update');
        return `Three Snails level ${before.snails}→${after.snails}`;
    });

    let killed = false;
    for (let kill = 0; kill < 3; kill++) {
        const won = await check(bot.role, `kill mob ${kill + 1} and earn experience`, async () => {
            const before = await bot.inspect();
            const after = await killMob(bot);
            return `EXP ${before.exp}→${after.exp}, level ${before.level}→${after.level}`;
        });
        killed ||= won;
        if (!won) break;
    }
    if (killed) await check(bot.role, 'loot a real monster drop', async () => {
        const prior = await until(bot, state => state.drops.length, 2800, 'monster drops');
        for (const drop of prior.drops.slice().sort((a, b) => dist(prior, a) - dist(prior, b)).slice(0, 4)) {
            await approach(bot, drop, 8);
            await bot.send('hold Z 530');
            const after = await bot.inspect();
            if (metric(after) > metric(prior)) return `mesos ${prior.meso}→${after.meso} or inventory gained`;
        }
        throw new Error('pickup did not increase mesos or inventory');
    });
    else blocked(bot.role, 'loot a real monster drop', 'no kill confirmed');
    await climbTest(bot, false);
}

async function revive(bot) {
    if (!await ready(bot)) return;
    const dead = await check(bot.role, 'mob contact damage causes death', async () => {
        await until(bot, state => state.mobs.length || state.dead, 5500, 'live hunting-field mobs');
        for (let attempt = 0; attempt < 10; attempt++) {
            const state = await bot.inspect();
            if (state.dead) return `HP reached ${state.hp} on ${state.map_id}`;
            const target = state.mobs.slice().sort((a, b) => dist(state, a) - dist(state, b))[0];
            assert(target, 'no live mob to test contact damage');
            const key = target.x > state.x ? 'ArrowRight' : 'ArrowLeft';
            if (Math.abs(target.x - state.x) > 8) await bot.send(`hold ${key} ${Math.min(650, Math.max(80, Math.abs(target.x - state.x) * 7))}`);
            await delay(500);
        }
        const result = await bot.inspect();
        assert(result.dead, `contact did not kill the low-HP fixture, HP ${result.hp} at ${result.x},${result.y}`);
        return `HP reached ${result.hp} on ${result.map_id}`;
    });
    if (dead) await check(bot.role, 'revive via the normal field-change request', async () => {
        await bot.send('act revive');
        const alive = await until(bot, state => !state.dead && state.hp > 0, 3500, 'alive after revival');
        return `revived on map ${alive.map_id} with HP ${alive.hp}`;
    });
    else blocked(bot.role, 'revival', 'death was not confirmed');
}

async function reactors(bot) {
    if (!await ready(bot)) return;
    await check(bot.role, 'hit an authored reactor and observe the state change', async () => {
        const field = await until(bot, state => state.reactors.some(reactor => reactor.attackable), 3500, 'attackable reactor');
        const target = field.reactors.filter(reactor => reactor.attackable).sort((a, b) => dist(field, a) - dist(field, b))[0];
        const side = target.x >= field.x ? 1 : -1;
        await approach(bot, { x: target.x - 22 * side, y: target.y }, 10);
        await bot.send(`press ${side > 0 ? 'ArrowRight' : 'ArrowLeft'}`);
        await bot.send('hold Control 1450');
        const result = await until(bot, state => !state.reactors.some(reactor => reactor.oid === target.oid && reactor.state === target.state),
            2200, 'server reactor transition');
        const remaining = result.reactors.find(reactor => reactor.oid === target.oid);
        return remaining ? `reactor state ${target.state}→${remaining.state}` : 'reactor removed after attack';
    });
    await check(bot.role, 'Amherst legacy quest offer with the authored shirt', async () => {
        assert(count(await bot.inspect(), 1042003), 'the fixture lacks the required shirt');
        const offer = await tryQuest(bot, 2103);
        return `quest ${offer.id} ${offer.complete ? 'completed' : 'accepted'} with its required item`;
    });
}

async function forfeit(bot) {
    await bot.send('wait map-ready 15000');
    await check(bot.role, 'forfeit an accepted side quest', async () => {
        const before = await bot.inspect();
        const questId = [1037, 1035, 1032].find(id => active(before).includes(id));
        assert(questId, 'none of the exercised side quests is still active');
        await bot.send(`act quest-forfeit ${questId}`);
        await until(bot, state => !active(state).includes(questId) && !state.complete.includes(questId), 2500, 'quest record removed');
        return `active quest ${questId} was removed from the journal`;
    });
}

async function market(bot) {
    const merchant = bot.profile.merchant;
    let item;
    const opened = await check(bot.role, 'open a Maple Island NPC shop', async () => {
        const store = await talk(bot, merchant);
        assert(store.shop.length, `NPC ${merchant} did not open a shop`);
        item = store.shop.includes(2000000) ? 2000000 : store.shop.find(id => id >= 2000000 && id < 2010000);
        assert(item, 'no consumable in shop stock');
        return `NPC ${merchant} offered ${store.shop.length} items`;
    });
    if (opened) {
        await check(bot.role, 'reject a purchase for an unlisted item', async () => {
            await bot.send('act shop-buy 9999999', 'item-unavailable');
            return 'unlisted item rejected';
        });
        await check(bot.role, 'buy item and debit mesos', async () => {
            const prior = await bot.inspect();
            await bot.send(`act shop-buy ${item}`);
            await until(bot, state => state.notice, 1700, 'purchase confirmation');
            await bot.send('press Enter');
            const after = await until(bot, state => count(state, item) > count(prior, item) && state.meso < prior.meso,
                3000, 'purchased item and debit');
            return `item ${item}: ${count(prior, item)}→${count(after, item)}, mesos ${prior.meso}→${after.meso}`;
        });
        await check(bot.role, 'cancel a shop confirmation', async () => {
            const prior = await bot.inspect();
            await bot.send(`act shop-buy ${item}`);
            await until(bot, state => state.notice, 1700, 'purchase confirmation');
            await bot.send('press Escape');
            await delay(240);
            const after = await bot.inspect();
            assert(!after.notice && after.meso === prior.meso && count(after, item) === count(prior, item), 'cancel changed wallet or stock');
            return 'inventory and wallet were unchanged';
        });
        await check(bot.role, 'sell item and credit mesos', async () => {
            const prior = await bot.inspect();
            await bot.send(`act shop-sell ${item}`);
            await until(bot, state => state.notice, 1700, 'sale confirmation');
            await bot.send('press Enter');
            const after = await until(bot, state => count(state, item) < count(prior, item) && state.meso > prior.meso,
                3000, 'sold item and credit');
            return `item ${item}: ${count(prior, item)}→${count(after, item)}, mesos ${prior.meso}→${after.meso}`;
        });
        if (merchant === 11100) await check(bot.role, 'merchant refuses a purchase with insufficient mesos', async () => {
            const potion = 2000002;
            let state = await bot.inspect();
            assert(state.shop.includes(potion), 'white potion missing from the Amherst vendor');
            assert(state.meso < 1280, 'fixture wallet exceeds this scenario budget');
            while (state.meso >= 320) {
                const before = state;
                await bot.send(`act shop-buy ${potion}`);
                await bot.send('press Enter');
                state = await until(bot, now => count(now, potion) === count(before, potion) + 1 && now.meso === before.meso - 320,
                    2600, 'white potion purchase and debit');
            }
            await bot.send(`act shop-buy ${potion}`);
            await bot.send('press Enter');
            await delay(450);
            const after = await bot.inspect();
            assert(after.meso === state.meso && count(after, potion) === count(state, potion), 'unaffordable transaction changed inventory or wallet');
            return `price 320, wallet ${after.meso}, quantity unchanged`;
        });
        await check(bot.role, 'close shop and reject further purchases', async () => {
            if ((await bot.inspect()).notice) await bot.send('press Escape');
            await bot.send('press Escape');
            await until(bot, state => state.shop.length === 0, 1800, 'shop closes');
            await bot.send(`act shop-buy ${item}`, 'shop-closed');
            return 'closed shop rejected purchase';
        });
    } else {
        blocked(bot.role, 'buy and sell', 'merchant dialogue did not yield stock');
    }

    await check(bot.role, 'unequip and reequip the starter weapon', async () => {
        await bot.send('act unequip 1302000');
        const unequipped = await until(bot, state => count(state, 1302000, 1) === 1, 2600, 'weapon in unequipped tab');
        await bot.send('act equip 1302000');
        const equipped = await until(bot, state => count(state, 1302000, 6) === 1, 2600, 'weapon equipped');
        return `weapon tab ${unequipped.inventory.find(row => row.item === 1302000).tab}→${equipped.inventory.find(row => row.item === 1302000).tab}`;
    });
    await check(bot.role, 'drop and recover a potion', async () => {
        const prior = await bot.inspect();
        await bot.send('act drop 2000000');
        const after = await until(bot, state => count(state, 2000000) === count(prior, 2000000) - 1 && state.drops.length, 2700, 'potion on field');
        await approach(bot, after.drops[0], 8);
        await bot.send('hold Z 600');
        await until(bot, state => count(state, 2000000) === count(prior, 2000000), 2600, 'potion recovered');
        return 'inventory decremented on drop and returned on pickup';
    });
    const state = await bot.inspect();
    const seat = state.seats.slice().sort((a, b) => dist(state, a) - dist(state, b))[0];
    if (seat) {
        await check(bot.role, 'sit in a map seat and stand', async () => {
            await approach(bot, seat, 8);
            await bot.send('act sit');
            await until(bot, current => current.sitting, 1500, 'seated pose');
            await bot.send('press Alt');
            await until(bot, current => !current.sitting, 1500, 'standing pose');
            return 'seated and stood via normal controls';
        });
    }
}

async function party(leader, member) {
    const online = await Promise.all([ready(leader), ready(member)]);
    if (online.every(Boolean)) {
        await check('pair', 'public chat arrives on a second client', async () => {
            const before = await member.inspect();
            await leader.send('act say Maple-Island-QA');
            await until(member, state => state.chat_lines > before.chat_lines, 2500, 'public chat received');
            return 'the second client received a chat line';
        });
        const created = await check('pair', 'create party and receive invite', async () => {
            await member.send('act party-accept', 'no-party-invite');
            await leader.send('act party-create');
            const group = await until(leader, state => state.party_id > 0, 3000, 'party creation');
            await leader.send(`act party-invite ${member.profile.character}`);
            await until(member, state => state.invite === group.party_id, 3000, 'live invite');
            return 'server registered party and delivered invitation to second client';
        });
        if (created) {
            await check('pair', 'decline an invitation', async () => {
                await member.send('act party-deny');
                await until(member, state => state.invite <= 0 && state.party_id <= 0, 2200, 'declined invite');
                return 'recipient stayed outside party';
            });
            const joined = await check('pair', 'reinvite and join on both clients', async () => {
                await delay(650);
                const group = await leader.inspect();
                await leader.send(`act party-invite ${member.profile.character}`);
                await until(member, state => state.invite === group.party_id, 4500, 'second invitation');
                await member.send('act party-accept');
                await Promise.all([leader, member].map(bot => until(bot, state => state.party_id === group.party_id && state.party_size >= 2, 3500, 'party roster')));
                return 'both clients observed two members in the same party';
            });
            if (joined) {
                await check('pair', 'party chat arrives on a second client', async () => {
                    const before = await member.inspect();
                    await leader.send('act party-chat Maple-Island-Party-QA');
                    await until(member, state => state.chat_lines > before.chat_lines, 2500, 'party chat received');
                    return 'the second party client received a chat line';
                });
                await check('pair', 'transfer party leadership', async () => {
                    await leader.send(`act party-leader ${member.profile.cid}`);
                    await Promise.all([leader, member].map(bot => until(bot, state => state.leader === member.profile.cid, 3000, 'new party leader')));
                    return 'leadership updated on both clients';
                });
                await check('pair', 'leave party and update roster', async () => {
                    await leader.send('act party-leave');
                    await until(leader, state => state.party_id <= 0, 3000, 'left party');
                    await until(member, state => state.party_size === 1 || state.party_id <= 0, 3000, 'remaining roster');
                    if ((await member.inspect()).party_id > 0) await member.send('act party-leave');
                    return 'leaver cleared party and second client updated roster';
                });
            } else blocked('pair', 'leadership and leave', 'the second client did not join');
        } else blocked('pair', 'deny, join, transfer, leave', 'initial invitation failed');
    } else blocked('pair', 'party workflow', 'both characters must be online');
    if (online[0]) await market(leader);
}

const options = [
    ['explorer', ['explorer'], explore], ['hunter', ['hunter'], hunt], ['pair', ['merchant', 'partner'], party],
    ['trail', ['trail'], trail], ['reviver', ['reviver'], revive], ['reactor', ['reactor'], reactors],
    ['forfeit', ['explorer'], forfeit], ['market', ['merchant'], async bot => { if (await ready(bot)) await market(bot); }],
    ['departure', ['departure'], async bot => { if (await ready(bot)) await harbor(bot); }],
    ['deck', ['deck'], async bot => { if (await ready(bot)) await upperDeck(bot); }],
    ['skill-cast', ['hunter'], skillCast],
    ['party-xp', ['xpAttacker', 'xpObserver'], partyExperience],
    ['trade', ['tradeSeller', 'tradeBuyer'], tradeItems],
    ['trade-settlement', ['tradeSeller', 'tradeBuyer'], tradeSettlement],
    ...Object.entries(profiles).flatMap(([role, profile]) => {
        const scenario = { quests: questBranches, fields: sideFields, 'training-gate': trainingGate }[profile.scenario];
        return scenario ? [[role, [role], scenario]] : [];
    })
];
const only = process.env.MAPLE_ISLAND_QA_ONLY?.split(',');
const explicit = ['forfeit', 'market', 'skill-cast', 'trade-settlement'];
const selected = options.filter(([name, roles]) => (only ? only.includes(name) : !explicit.includes(name)) && roles.every(role => profiles[role]));
const roles = selected.flatMap(([, roles]) => roles);
assert(roles.length && new Set(roles).size === roles.length, 'Invalid or overlapping scenario selection');
const bots = Object.fromEntries(roles.map(role => [role, new Bot(role)]));
const stop = setTimeout(() => {
    for (const bot of Object.values(bots)) bot.child.kill();
}, 180000);
try {
    const scenarios = await Promise.allSettled(selected.map(([, roles, scenario]) => scenario(...roles.map(role => bots[role]))));
    for (const [index, scenario] of scenarios.entries()) {
        if (scenario.status === 'rejected') results.push({ role: selected[index][0], name: 'scenario completion', status: 'fail', evidence: sanitize(scenario.reason?.message) });
    }
} finally {
    clearTimeout(stop);
    await Promise.all(Object.values(bots).map(bot => bot.close()));
    const totals = Object.fromEntries(['pass', 'fail', 'blocked'].map(status => [status, results.filter(result => result.status === status).length]));
    await writeFile(reportPath, JSON.stringify({ runStarted, runEnded: new Date().toISOString(), clients: Object.keys(bots), fields: [...visited].sort((a, b) => a - b), totals, results }, null, 2) + '\n');
    console.log(`${totals.pass} passed, ${totals.fail} failed, ${totals.blocked} blocked`);
    process.exitCode = totals.fail || totals.blocked ? 1 : 0;
}
