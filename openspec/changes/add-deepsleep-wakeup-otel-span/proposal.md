## Why

As an EntServices plugin developer, I want the User Wakeup from DeepSleep reported to the OpenTelemetry endpoint so that wake-up latency and flow can be traced end to end. The PowerManager callback already carries a W3C trace context, which must be propagated into the span.

## What Changes

- In `OnSystemPowerStateChanged` (PowerManager callback context), when the transition is a wake from DEEP_SLEEP **by user interaction**, capture `Core::JobContext::Instance().TraceContextW3C()` into `m_tracecontext` and flag the event (`params["userWakeup"] = true`). The trace context is not captured for any other transition or wake reason.
- In `Dispatch()` for `SYSTEMSERVICES_EVT_ONSYSTEMPOWERSTATECHANGED` (SystemServices worker-job context, after the context switch), only when `userWakeup` is set: restore `m_tracecontext` into `Core::JobContext::Instance().TraceContextW3C()`, then call `WPEFramework::Telemetry::OpenTelemetry::Instance().StartSpan()`.
- User interaction is determined with the existing `_powerManagerPlugin->GetLastWakeupReason()` inline (no new function): IR, BLUETOOTH, RF4CE, FRONTPANEL and VOICE count as user interaction.
- Log the TraceContextW3C and each OpenTelemetry call (StartSpan, init, uninit).
- Use `UtilsOpenTelemetry.h` from entservices-helpers for `Utils::OpenTelemetry::init()` / `uninit()` in the `SystemServicesImplementation` constructor/destructor, and link `${NAMESPACE}OpenTelemetry` in `plugin/CMakeLists.txt`.
- Constraints: no new functions/methods, and no changes to return values of existing methods.

## Capabilities

### New Capabilities
None.

### Modified Capabilities
- `systemservices`: adds OpenTelemetry reporting of DeepSleep wake-up with trace context propagation.

## Impact

- `plugin/SystemServicesImplementation.cpp` (include, ctor/dtor, `OnSystemPowerStateChanged`, `Dispatch`)
- `plugin/SystemServicesImplementation.h` (one data member `m_tracecontext`, no new functions)
- `plugin/CMakeLists.txt` (find_package/link OpenTelemetry)
- Dependency on entservices-helpers `UtilsOpenTelemetry.h` and the Thunder Telemetry OpenTelemetry package.
