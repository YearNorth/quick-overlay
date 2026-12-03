#!/usr/bin/env node
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
//
// Release check of QuickOverlay's remote commands: every request of the vendor "QuickOverlay" and
// the StateChanged event, against a real OBS through obs-websocket (docs/INTEGRATION.md).
// Node 22 or later (its built-in WebSocket), no packages.
//
//   node scripts/remote-test.mjs [--host 127.0.0.1] [--port 4455]
//
// The obs-websocket password is asked for (hidden), or read from OBS_WS_PASSWORD; nothing is
// stored. The test puts titles of the rundown on air and takes them off: run it on a test scene
// collection with at least two items in the rundown, never during a show. The title on air and
// the ready one are put back as they were at the end. Exit code 0 when every check passes.

import { createHash } from 'node:crypto';
import { stdin, stdout, env, argv, exit } from 'node:process';

const args = Object.fromEntries(argv.slice(2).reduce((pairs, a, i, all) => (a.startsWith('--') ? [...pairs, [a.slice(2), all[i + 1]]] : pairs), []));
const host = args.host || '127.0.0.1';
const port = args.port || '4455';

let failures = 0;
const check = (ok, what) => {
	console.log(`${ok ? 'PASS' : 'FAIL'} ${what}`);
	if (!ok) failures++;
};
const sleep = ms => new Promise(r => setTimeout(r, ms));
const sha256 = text => createHash('sha256').update(text).digest('base64');

function askPassword() {
	if (env.OBS_WS_PASSWORD !== undefined) return Promise.resolve(env.OBS_WS_PASSWORD);
	return new Promise(resolve => {
		stdout.write('obs-websocket password (empty if none): ');
		let typed = '';
		stdin.setRawMode?.(true);
		stdin.resume();
		stdin.setEncoding('utf8');
		const onData = chunk => {
			for (const ch of chunk) {
				if (ch === '\r' || ch === '\n') {
					stdin.setRawMode?.(false);
					stdin.pause();
					stdin.off('data', onData);
					stdout.write('\n');
					return resolve(typed);
				}
				if (ch === '\u0003') exit(130);
				if (ch === '\u007f') typed = typed.slice(0, -1);
				else typed += ch;
			}
		};
		stdin.on('data', onData);
	});
}

// ---- obs-websocket 5 protocol: Hello 0, Identify 1, Identified 2, Event 5, Request 6, RequestResponse 7.
const socket = new WebSocket(`ws://${host}:${port}`);
const pending = new Map();
const events = []; // {at, type, data} of QuickOverlay's StateChanged
let nextId = 1;
let identified;
const ready = new Promise(r => (identified = r));

socket.addEventListener('message', async message => {
	const { op, d } = JSON.parse(message.data);
	if (op === 0) {
		const identify = { rpcVersion: 1, eventSubscriptions: 1 << 9 }; // Vendors only
		if (d.authentication) {
			const password = await askPassword();
			identify.authentication = sha256(sha256(password + d.authentication.salt) + d.authentication.challenge);
		}
		socket.send(JSON.stringify({ op: 1, d: identify }));
	} else if (op === 2) {
		identified();
	} else if (op === 5 && d.eventType === 'VendorEvent' && d.eventData.vendorName === 'QuickOverlay') {
		events.push({ at: Date.now(), type: d.eventData.eventType, data: d.eventData.eventData });
	} else if (op === 7 && pending.has(d.requestId)) {
		pending.get(d.requestId)(d);
		pending.delete(d.requestId);
	}
});
socket.addEventListener('close', e => {
	if (!done) {
		console.log(`Connection closed (${e.code} ${e.reason || ''}): wrong password, or obs-websocket off?`);
		exit(2);
	}
});
socket.addEventListener('error', () => {
	console.log(`Cannot connect to ws://${host}:${port}: is OBS open with obs-websocket on?`);
	exit(2);
});

// A vendor request; resolves to QuickOverlay's answer ({ok, error?, ...}), or to obs-websocket's
// own status when the request did not reach QuickOverlay.
function call(requestType, requestData) {
	const requestId = String(nextId++);
	socket.send(JSON.stringify({ op: 6, d: { requestType: 'CallVendorRequest', requestId, requestData: { vendorName: 'QuickOverlay', requestType, ...(requestData ? { requestData } : {}) } } }));
	return new Promise(resolve =>
		pending.set(requestId, d => resolve(d.requestStatus.result ? d.responseData.responseData : { status: d.requestStatus })));
}

async function eventAfter(since, test, timeoutMs = 1500) {
	const end = Date.now() + timeoutMs;
	while (Date.now() < end) {
		const e = events.find(e => e.at >= since && test(e.data));
		if (e) return e;
		await sleep(20);
	}
	return null;
}

const titleOf = (state, id) => state.items.find(i => i.id === id)?.title ?? id;

let done = false;
await ready;
console.log(`Connected to obs-websocket at ${host}:${port}`);

// ---- Version and state
const version = await call('GetVersion');
if (version.status) {
	console.log(`QuickOverlay does not answer (${version.status.code} ${version.status.comment}): is the plugin loaded?`);
	exit(2);
}
check(version.ok === true && version.api === 1 && typeof version.version === 'string', `GetVersion: api ${version.api}, version ${version.version}`);
const before = await call('GetState');
check(before.ok === true && before.api === 1 && Array.isArray(before.items) && 'ready' in before && 'onAir' in before,
	'GetState: ok, api, items, ready, onAir');
if (!Array.isArray(before.items) || before.items.length < 2) {
	console.log('The rundown needs at least two items: add them in the panel, on a test scene collection.');
	socket.close();
	exit(2);
}
const first = before.items[0].id;
const second = before.items[1].id;
const last = before.items[before.items.length - 1].id;
console.log(`Test items: "${titleOf(before, first)}", "${titleOf(before, second)}", last "${titleOf(before, last)}"`);

// ---- Clear first: nothing on air, so Prepare makes the first item the ready one.
let since = Date.now();
check((await call('Clear')).ok === true, 'Clear: ok');
if (before.onAir) check(!!(await eventAfter(since, s => s.onAir === '')), 'StateChanged: nothing on air');
const cleared = await call('GetState');
check(cleared.onAir === '', 'Clear: nothing on air');
check((await call('Clear')).ok === true, 'Clear with nothing on air: ok, nothing to do');

// ---- Prepare and the panel's TAKE
await sleep(150);
since = Date.now();
check((await call('Prepare', { id: first })).ok === true, 'Prepare: ok');
let state = await call('GetState');
check(state.ready === first, 'Prepare: the first item is ready');
if (cleared.ready !== first) check(!!(await eventAfter(since, s => s.ready === first)), 'StateChanged: the first item is ready');
since = Date.now();
check((await call('Take')).ok === true, 'Take without id: ok');
check(!!(await eventAfter(since, s => s.onAir === first)), 'StateChanged: the first item on air');
state = await call('GetState');
check(state.onAir === first && state.ready === second, 'Take: the first item on air, the second one ready (as the panel)');
check((await call('Take', { id: first })).ok === true, 'Take with the id of the title on air: ok, nothing to do');
check((await call('GetState')).onAir === first, 'Take again: the first item still on air');

// ---- Continue: the title on air to its next step (after the last one it goes out)
check((await call('Continue')).ok === true, 'Continue with a title on air: ok');

// ---- Take by id, and the panel's TAKE with nothing to do
since = Date.now();
check((await call('Take', { id: last })).ok === true, 'Take with id of the last item: ok');
check(!!(await eventAfter(since, s => s.onAir === last)), 'StateChanged: the last item on air');
state = await call('GetState');
check(state.onAir === last && state.ready === '', 'Take of the last item: on air, nothing ready (end of the rundown)');
await error('Take', undefined, 'not-available', 'Take without id, nothing ready, nothing changed');

// ---- Next: the ready item moves along the rundown
await call('Clear');
check((await call('Prepare', { id: first })).ok === true, 'Prepare the first item again: ok');
check((await call('Next')).ok === true, 'Next: ok');
check((await call('GetState')).ready === second, 'Next: the second item is ready');
await call('Prepare', { id: last });
check((await call('Next')).ok === true, 'Next at the last item: ok, nothing to do');
check((await call('GetState')).ready === last, 'Next at the last item: the last item still ready');

// ---- Events: a burst of changes gives at most one event every ~100 ms, the last one exact
await sleep(200);
since = Date.now();
for (const id of [first, second, first, second, first, second, first]) await call('Prepare', { id });
await sleep(400);
const burst = events.filter(e => e.at >= since && e.type === 'StateChanged');
const gaps = burst.slice(1).map((e, i) => e.at - burst[i].at);
check(burst.length >= 1 && burst.length <= 7, `StateChanged: ${burst.length} event(s) for 7 changes`);
check(gaps.every(g => g >= 80), `StateChanged: at least ~100 ms apart (${gaps.join(', ') || 'one event'})`);
check(burst.length > 0 && burst[burst.length - 1].data.ready === first, 'StateChanged: the last one carries the last state');
check(burst.every(e => e.data.api === 1 && Array.isArray(e.data.items)), 'StateChanged: the same fields as GetState');

// ---- Errors
async function error(type, data, code, what) {
	const r = await call(type, data);
	check(r.ok === false && r.error === code, `${what}: ${r.error}`);
}
await call('Clear');
await error('Continue', undefined, 'not-available', 'Continue with nothing on air');
await error('Prepare', { id: 'no-such-item' }, 'unknown-id', 'Prepare of an unknown id');
await error('Take', { id: 'no-such-item' }, 'unknown-id', 'Take of an unknown id');
await error('Prepare', {}, 'invalid-data', 'Prepare without id');
await error('Take', { id: '' }, 'invalid-data', 'Take with an empty id');
const unknown = await call('NoSuchRequest');
check(!!unknown.status && unknown.status.result === false, `An unknown request: obs-websocket answers ${unknown.status?.code}`);

// ---- Back to how it was
await call('Clear');
if (before.onAir) await call('Take', { id: before.onAir });
// Nothing ready with a title on air: the selection was on the title on air.
const selection = before.ready || before.onAir;
if (selection) await call('Prepare', { id: selection });
const after = await call('GetState');
check(after.onAir === before.onAir && after.ready === before.ready, 'Put back: title on air and ready title as they were');

done = true;
socket.close();
console.log(`${failures ? 'FAILED' : 'OK'}: ${failures} failure(s)`);
exit(failures ? 1 : 0);
