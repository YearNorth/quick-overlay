# QuickOverlay · interface for the other plugins

QuickOverlay offers a few calls to the other plugins of the YearNorth suite, EasyMatrix first: an EasyMatrix preset can prepare a title when it is recalled and put it on air with its TAKE, together with the outputs (plan, section 5.6). Without EasyMatrix nothing calls them and QuickOverlay works on its own.

The calls go through OBS's own global proc handler and signal handler: no shared library and nothing to link. Any plugin, script or obs-websocket client running inside OBS can use them.

## Version

`quick_overlay_api` returns the interface version, now **1**. It is raised only when a call or a field changes meaning; new fields and calls keep it. A caller checks it first: 0 or a missing call means QuickOverlay is not loaded.

## Calls

All of them run on OBS's UI thread. A caller on another thread waits for the answer; do not call them from the render or audio thread.

| Call | Does |
| --- | --- |
| `void quick_overlay_api(out int version)` | The interface version. |
| `void quick_overlay_state(out string json)` | The rundown, what is ready and what is on air (below). |
| `void quick_overlay_prepare(in string id, out bool ok)` | Makes the item ready for TAKE, as a click in the panel: an orange dot. What is on air does not change. `ok` is false when the id is not in the rundown. |
| `void quick_overlay_take(in string id, out bool ok)` | Puts the item on air with QuickOverlay's transition and OBS's duration, even if the operator selected another one since; then the selection moves to the next item, as with the panel's TAKE. On air already: nothing happens, `ok` true. Empty `id`: the panel's TAKE, what is ready. |
| `void quick_overlay_clear()` | Takes the title on air out, as Clear. |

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
