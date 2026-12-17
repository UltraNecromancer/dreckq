# Phase 3 — the XFS async + event model

Real XFS applications don't block on synchronous calls — they **register for events**,
**fire commands asynchronously**, and run a **message loop** that receives completions and
unsolicited events. The lab now models that faithfully. Demo: `make async_demo && ./async_demo`.

## What was added (matches the CEN/XFS 3.x API)

| API | Role |
|-----|------|
| `WFSAsyncExecute(hService, cmd, data, hWnd, timeout, &reqId)` | fire-and-return; completion arrives later as `WFS_EXECUTE_COMPLETE` |
| `WFSRegister(hService, eventClass, hWnd)` | subscribe a window to `SERVICE` / `USER` / `SYSTEM` / `EXECUTE` event classes (bitmask) |
| `WFSDeregister(...)` | unsubscribe |
| `WFSLock` / `WFSUnlock` | exclusive-access arbitration |
| `WFSCancelAsyncRequest(hService, reqId)` | cancel a pending request → `WFS_ERR_CANCELED` completion |
| `WfsCreateWindow` / `WfsGetMessage` / `WfsDestroyWindow` | the portable message loop (stands in for the Win32 loop) |

## The message loop model

Real XFS posts Windows messages to an `HWND`; the app drains them with `GetMessage`. To
stay portable, a **`WFSHWND` is a thread-safe queue** and `WfsGetMessage` drains it — same
semantics, any OS. Each message carries an `LPWFSRESULT` the app frees with `WFSFreeResult`:

```
message = WFS_EXECUTE_COMPLETE | WFS_SERVICE_EVENT | WFS_USER_EVENT | WFS_EXECUTE_EVENT
lpResult->u.dwEventID  = the event id (for events)
lpResult->RequestID    = the async request id (for completions)
```

On Windows the SP would `PostMessage`; here the Manager pushes to the queue. The essence —
completions and events delivered asynchronously to a loop — is identical.

## Events the CDM now raises (registered via `WFSRegister`)

| Class | Event | When |
|-------|-------|------|
| `EXECUTE` | `WFS_EXEE_CDM_DELAYEDDISPENSE` | during a dispense (it's taking a moment) |
| `USER` | `WFS_USRE_CDM_CASHUNITTHRESHOLD` | a cassette drops to/below `threshold` (conf) — payload carries the cash unit |
| `SERVICE` | `WFS_SRVE_CDM_ITEMSTAKEN` | the customer takes the notes (after present) |

Verified run (dispense $120 touches the $100 cassette → 199 notes ≤ 250 → threshold event):

```
[APP] async accepted, RequestID=1 (returns immediately)
  [MSG] EXECUTE_EVENT    event=CDM_DELAYEDDISPENSE
  [MSG] USER_EVENT       event=CDM_CASHUNITTHRESHOLD  (cassette 1 USD100 now 199 -> LOW)
  [MSG] EXECUTE_COMPLETE req=1 hResult=0
```

## Concurrency & correctness

- Async commands run on **tracked worker threads**; `WFSCleanUp` **joins** them before
  tearing down the SPs (no detached threads outliving their objects).
- The WFM allocator, the event registry, the lock set, and the request table are all
  **mutex-protected**; device commands are serialized by `g_execMutex`.
- Verified: **AddressSanitizer/LeakSanitizer clean** (no leaks/UAF across threads) and
  **ThreadSanitizer clean** (no data races), while the sync `atm_demo` and the Python
  ctypes path keep working unchanged.

## Honest simplifications

- `WFSLock` returns `WFS_ERR_LOCKED` immediately on contention rather than blocking for the
  timeout (the arbitration semantics are shown; the timed wait is omitted).
- Async latency is a fixed 150 ms sleep to make the asynchrony observable.
- `WFSAsyncOpen`/`WFSAsyncGetInfo`/`WFSAsyncRegister` aren't added (Execute covers the model);
  they'd follow the same pattern.
