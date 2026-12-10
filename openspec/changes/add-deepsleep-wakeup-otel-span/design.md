## Context

PowerManager calls `OnPowerModeChanged` → `OnSystemPowerStateChanged` on its callback thread, where `Core::JobContext` holds the caller's W3C trace context. `OnSystemPowerStateChanged` then calls `dispatchEvent`, which submits a worker-pool `Job`; `Dispatch()` runs later in the SystemServices context, where the callback's trace context is no longer present.

## Goals / Non-Goals

**Goals:** span and trace context capture only for DeepSleep wake by user interaction; span started after the context switch using the callback's trace context; log every OTel/trace context call; use helpers init/uninit.
**Non-Goals:** new functions, return value changes, spans for other transitions or wake reasons.

## Decisions

- User-interaction detection: in `OnSystemPowerStateChanged`, when `currentPowerState == "DEEP_SLEEP" && powerState != "DEEP_SLEEP"`, call the existing `_powerManagerPlugin->GetLastWakeupReason(reason)` inline. User interaction = `WAKEUP_REASON_IR`, `BLUETOOTH`, `RF4CE`, `FRONTPANEL`, `VOICE`. CEC/PRESENCE/timer/network reasons are excluded. If the call fails or the plugin is null, treat as not user interaction.
- Capture: only in that case, store `Core::JobContext::Instance().TraceContextW3C()` in new member `Core::JobContext::W3CTraceContext m_tracecontext`, log it, and add `params["userWakeup"] = true` to the dispatched JsonObject.
- Restore + span: in `Dispatch()` case `SYSTEMSERVICES_EVT_ONSYSTEMPOWERSTATECHANGED`, if `params["userWakeup"].Boolean()`, assign `Core::JobContext::Instance().TraceContextW3C() = m_tracecontext`, then call `StartSpan("SystemServices DeepSleep Wakeup")`.
- A data member and an extra JSON key are not new functions, so the constraint holds. Event payload to listeners is unchanged (the key is only read in `Dispatch`).
- Logs: `LOGINFO` before/after each OpenTelemetry call and around trace context capture/restore.

## Risks / Trade-offs

- `GetLastWakeupReason` may not yet reflect the wake at notification time; verify on device.
- `m_tracecontext` could be overwritten by rapid consecutive wakes before dispatch; guard with `_adminLock` if needed.
- The user-interaction reason set is a judgement call and can be adjusted.
