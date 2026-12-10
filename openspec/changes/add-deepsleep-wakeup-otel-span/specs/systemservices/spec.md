## ADDED Requirements

### Requirement: OpenTelemetry lifecycle via helpers
The plugin SHALL initialize and uninitialize OpenTelemetry using `Utils::OpenTelemetry::init()` and `Utils::OpenTelemetry::uninit()` from `UtilsOpenTelemetry.h` (entservices-helpers), and SHALL log each call.

#### Scenario: Plugin construction and destruction
- **WHEN** `SystemServicesImplementation` is constructed or destroyed
- **THEN** `Utils::OpenTelemetry::init()` or `uninit()` is called respectively, with a log before the call

### Requirement: Trace context capture only on user-interaction wake
The plugin SHALL capture and log the TraceContextW3C of the PowerManager callback only for a wake from DEEP_SLEEP caused by user interaction (wakeup reason IR, BLUETOOTH, RF4CE, FRONTPANEL or VOICE), while still in the callback context.

#### Scenario: User-interaction wake
- **WHEN** `OnSystemPowerStateChanged` runs with current state DEEP_SLEEP, a different new state, and a user-interaction wakeup reason
- **THEN** `Core::JobContext::Instance().TraceContextW3C()` is stored in `m_tracecontext` and logged

#### Scenario: Non-user wake or other transition
- **WHEN** the wakeup reason is not user interaction (e.g. TIMER, LAN) or the transition is not a wake from DEEP_SLEEP
- **THEN** the trace context is not captured

### Requirement: DeepSleep wake-up span after context switch
The plugin SHALL call `StartSpan()` only for a user-interaction wake from DEEP_SLEEP, and only after execution has switched to the SystemServices dispatch (worker job) context and the stored trace context has been restored there.

#### Scenario: User wakes device
- **WHEN** `Dispatch` handles `SYSTEMSERVICES_EVT_ONSYSTEMPOWERSTATECHANGED` flagged `userWakeup`
- **THEN** `m_tracecontext` is restored into `Core::JobContext::Instance().TraceContextW3C()` (logged), then span "SystemServices DeepSleep Wakeup" is started (logged)

#### Scenario: Any other event
- **WHEN** the event is not flagged `userWakeup`
- **THEN** no span is started and no trace context is restored

### Requirement: Non-intrusive change
The change SHALL NOT add new functions or alter return values of existing methods.

#### Scenario: API stability
- **WHEN** the change is applied
- **THEN** all existing method signatures and return values are unchanged; only a data member is added
