# QuickOverlay · interface for the other plugins

QuickOverlay offers a few calls to the other plugins of the YearNorth suite, EasyMatrix first: an EasyMatrix preset can prepare a title when it is recalled and put it on air with its TAKE, together with the outputs (plan, section 5.6). Without EasyMatrix nothing calls them and QuickOverlay works on its own.

The calls go through OBS's own global proc handler and signal handler: no shared library and nothing to link. Any plugin or script running inside OBS can use them; from outside OBS, a remote control uses obs-websocket (below).

## Version

`quick_overlay_api` returns the interface version, now **1**. It is raised only when a call or a field changes meaning; new fields and calls keep it. A caller checks it first: 0 or a missing call means QuickOverlay is not loaded.

## Calls

All of them run on OBS's UI thread. A caller on another thread waits for the answer; do not call them from the render or audio thread.

| Call | Does |
| --- | --- |
| `void quick_overlay_api(out int version)` | The interface version. |
| `void quick_overlay_state(out string json)` | The rundown, what is ready and what is on air (below). |
| `void quick_overlay_prepare(in string id, out bool ok)` | Makes the item ready for TAKE, as a click in the panel: an orange dot. What is on air does not change. `ok` is false when the id is not in the rundown. |
| `void quick_overlay_take(in string id, out bool ok)` | Puts the item on air with QuickOverlay's transition and OBS's duration, even if the operator selected another one since; then the selection moves to the next item, as with the panel's TAKE. On air already: nothing happens, `ok` true. Empty `id`: the panel's TAKE, what is ready, or the title on air updated when it changed since it went on air; `ok` false when there is nothing to do. |
| `void quick_overlay_clear()` | Takes the title on air out, as Clear. |

The calls can come from any thread. One from a thread other than OBS's UI thread waits for it at most 2 seconds: if it is busy, or OBS is closing, the call does nothing and answers `ok` false (`json` empty), instead of freezing OBS.

Items are named by their **stable id**: it stays the same when the operator renames, corrects or reorders the row, and when a list is read again. A preset keeps the id, not a copy of the title.

## State

```json
{"api":1,"ready":"<id>","onAir":"<id>","items":[{"id":"<id>","title":"Luca Verdi","template":"Lower third"}]}
```

- `items`: the rundown in its order; `title` is what the panel shows, `template` the style's name.
- `ready`, `onAir`: item ids, empty when nothing is ready or on air.

## Signal

`void quick_overlay_changed(int api)` on OBS's global signal handler, once per change of the state: selection, TAKE, Clear, an edited rundown. It carries no state: read it with `quick_overlay_state`.

## Example (C, from another plugin)

```c
proc_handler_t *ph = obs_get_proc_handler();
calldata_t cd = {0};
if (proc_handler_call(ph, "quick_overlay_api", &cd) && calldata_int(&cd, "version") >= 1) {
	calldata_set_string(&cd, "id", itemId);
	proc_handler_call(ph, "quick_overlay_prepare", &cd); /* at the preset's recall */
	/* … at the TAKE: */
	proc_handler_call(ph, "quick_overlay_take", &cd);
}
calldata_free(&cd);
```

## Remote control: obs-websocket

From version 1.1.0 QuickOverlay answers remote controls (Bitfocus Companion, a script, a control panel) through **obs-websocket**, the one that comes with OBS (5.7.6 in OBS 33.0.1): requests of the vendor **`QuickOverlay`** and the event **`StateChanged`**. No new port and no other connection: obs-websocket's own, with its password. Without obs-websocket, or with its server off, QuickOverlay works as before.

Every request does what the matching click in the panel does, through the same code. Editing the rundown, the templates and the themes is not offered.

> **Security.** Whoever has the obs-websocket password can put titles on air and take them off. Keep the password, and use obs-websocket on a trusted network only.

### Calling a request

A client connected and identified to obs-websocket sends `CallVendorRequest` (request opcode 6):

```json
{"op":6,"d":{"requestType":"CallVendorRequest","requestId":"1",
 "requestData":{"vendorName":"QuickOverlay","requestType":"Take","requestData":{"id":"<item id>"}}}}
```

and gets back (opcode 7) QuickOverlay's answer in `responseData.responseData`:

```json
{"op":7,"d":{"requestType":"CallVendorRequest","requestId":"1","requestStatus":{"result":true,"code":100},
 "responseData":{"vendorName":"QuickOverlay","requestType":"Take","responseData":{"ok":true}}}}
```

A request QuickOverlay does not have, or QuickOverlay not loaded, is answered by obs-websocket itself with `requestStatus.result` false (code 600, resource not found).

### Requests

| Request | Data | Answer, besides `ok` |
| --- | --- | --- |
| `GetVersion` | — | `api` (1), `version` (QuickOverlay's, e.g. `1.1.0`) |
| `GetState` | — | the state, the same as `quick_overlay_state` (above) |
| `Prepare` | `id` | — The item becomes the ready one, as a click on it in the panel. |
| `Take` | `id`, optional | — With `id`: that item goes on air, as `quick_overlay_take`; already on air: nothing to do, `ok` true. Without: the panel's TAKE, the item ready, or the title on air updated when it changed since it went on air. |
| `Clear` | — | — The title on air goes out. Nothing on air: nothing to do, `ok` true. |
| `Continue` | — | — The panel's Continue: the title on air goes to its next step; after the last one it goes out. |
| `Next` | — | — The panel's Next: the selection, and so the ready item, moves to the next item of the rundown. At the last item: nothing to do, `ok` true. |

`id` is the rundown item's stable id, from the state: it stays the same when the row is renamed, corrected or moved, and when a list is read again. There is no `Previous` in this first version: a client prepares the item it wants by id.

### Answers and errors

Every answer has `ok`. When it is false it also has `error`, one of these fixed codes:

| `error` | When |
| --- | --- |
| `unknown-id` | No item of the rundown has that id. |
| `invalid-data` | Data missing or wrong: `Prepare` without `id`, an empty `id`. |
| `not-available` | Nothing to do that the panel would do: `Take` with nothing ready and nothing to update, `Continue` with nothing on air; or OBS is closing. |
| `busy` | OBS's interface did not answer within 2 seconds (for example while it loads a scene collection). Nothing was done; the request can be sent again. |

### Event

`StateChanged`, with the whole state (as `GetState`, without `ok`), arrives as obs-websocket's `VendorEvent` with `vendorName` `QuickOverlay`. The client must subscribe to the **Vendors** events (`eventSubscriptions` includes `1 << 9`):

```json
{"op":5,"d":{"eventType":"VendorEvent","eventIntent":512,
 "eventData":{"vendorName":"QuickOverlay","eventType":"StateChanged","eventData":{"api":1,"ready":"…","onAir":"…","items":[…]}}}}
```

It is sent at every change (selection, TAKE, Continue, Clear, auto out, an edited rundown), at most once every 100 ms: the changes of a burst arrive as one event with the last state. A change that leaves the state as it was sends nothing.

### Threads

obs-websocket runs each request on a thread of its own pool. QuickOverlay carries it to OBS's interface thread, where the panel lives, and waits for it, for 2 seconds at most (`busy` after that). At OBS's exit the requests are removed before the panel goes, and a request already on its way answers `not-available`: obs-websocket waits for its requests while OBS closes, so none may wait for the interface then.

### Release check

`node scripts/remote-test.mjs` (Node 22 or later) calls every request and checks the answers, the errors and the event against a real OBS. It asks for the obs-websocket password and works on the rundown of the scene collection open in OBS: it needs at least two items and puts titles on air, so run it on a test collection, never during a show. The title on air and the ready one are put back as they were at the end.
