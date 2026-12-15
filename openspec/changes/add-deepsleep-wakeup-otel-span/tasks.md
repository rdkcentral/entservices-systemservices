## 1. Build setup

- [x] 1.1 Add `find_package(${NAMESPACE}OpenTelemetry REQUIRED)` and link `${NAMESPACE}OpenTelemetry::${NAMESPACE}OpenTelemetry` in `plugin/CMakeLists.txt`

## 2. Implementation

- [x] 2.1 `SystemServicesImplementation.h`: add member `Core::JobContext::W3CTraceContext m_tracecontext;`
- [x] 2.2 `SystemServicesImplementation.cpp`: include `UtilsOpenTelemetry.h`; call `Utils::OpenTelemetry::init()` in constructor and `uninit()` in destructor, with logs
- [x] 2.3 In `OnSystemPowerStateChanged`, remove the unconditional trace context capture. On a DEEP_SLEEP exit, call `_powerManagerPlugin->GetLastWakeupReason()`; only for IR/BLUETOOTH/RF4CE/FRONTPANEL/VOICE, store `Core::JobContext::Instance().TraceContextW3C()` into `m_tracecontext`, log it, and set `params["userWakeup"] = true`
- [x] 2.4 In `Dispatch()` case `SYSTEMSERVICES_EVT_ONSYSTEMPOWERSTATECHANGED`, only if `params["userWakeup"]` is true: restore `m_tracecontext` into `Core::JobContext::Instance().TraceContextW3C()` (log), then call `StartSpan("SystemServices DeepSleep Wakeup")` with logs before/after
- [x] 2.5 Verify no new functions were added and no return values changed

## 3. Validation

- [ ] 3.1 Build the plugin and run L1 tests (`Tests/L1Tests`)
- [ ] 3.2 Update `openspec/specs/systemservices/spec.md` on archive
