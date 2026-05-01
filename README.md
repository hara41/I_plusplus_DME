# I++ DME — C++ Implementation (v1.7)

A C++17 implementation of the **I++ DME** (Dimensional Measuring Equipment)
protocol, version 1.7.

The library provides:

- A complete **parser** and **formatter** for the line-oriented ASCII wire
  format defined in spec §6.1.4.2 — Tags, Methods, Properties, Arguments,
  Numbers, Strings, ETags, the four response markers (`&` `%` `#` `!`).
- The full **error code table** of spec §8.2 with default severities.
- A cross-platform (POSIX / Winsock) **TCP connection** layer.
- A **client** API with overlapped transactions and event/daemon
  callbacks (`std::future<TransactionResult>`).
- A **server** framework with method-handler registration.
- A reference **simulator** implementing the
  `CartCMM_ToolChanger_TouchTrigger_Fixed_Cartesian` subset:
  `StartSession`, `EndSession`, `Home`, `IsHomed`, `EnableUser`, `Get`,
  `GoTo`, `PtMeas`, `ClearAllErrors`, `StopAllDaemons`,
  `GetMachineClass`, `GetDMEVersion`, `SetCoordSystem`, `GetCoordSystem`,
  `SetCsyTransformation`.

## Layout

```
include/iplusplusdme/   public headers
src/                    library implementation
apps/simulator/         standalone DME simulator (server)
apps/client_cli/        REPL client (sends Methods you type)
tests/                  smoke tests for parser/formatter
```

## Build

Requires CMake ≥ 3.16 and a C++17 compiler.

### Linux / macOS

```sh
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### Windows (Visual Studio 2019+)

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The artifacts will be:

- `build/libiplusplusdme.a` (or `iplusplusdme.lib`) — the static library
- `build/apps/simulator/idme_simulator` — the simulator binary
- `build/apps/client_cli/idme_client_cli` — the CLI client
- `build/tests/test_parser` — parser/formatter smoke tests

## Quick start

### Run the simulator

```sh
./build/apps/simulator/idme_simulator               # listens on 1294
./build/apps/simulator/idme_simulator --port 12940
```

### Run the CLI client

```sh
./build/apps/client_cli/idme_client_cli             # connects to 127.0.0.1:1294
./build/apps/client_cli/idme_client_cli --host 192.168.1.10 --port 1294
```

Then type Method calls; for example, replicating the spec §6.2.3.1
example:

```
Home()
GoTo(X(100))
GoTo(X(100000))      ← will trigger error 2500
ClearAllErrors()
Get(X(),Y())
quit
```

## Library usage

### Send a single command

```cpp
#include "iplusplusdme/Client.hpp"
#include "iplusplusdme/Message.hpp"

iplusplusdme::Client cli;
cli.connect("127.0.0.1");
cli.send(iplusplusdme::Method{"StartSession", {}});

iplusplusdme::Method goTo;
goTo.name = "GoTo";
auto p = std::make_shared<iplusplusdme::Property>();
p->name = "X";
p->args.push_back(iplusplusdme::NumberArg{"100"});
goTo.args.push_back(p);

auto r = cli.send(goTo);
if (!r.success) {
    std::cerr << "error " << r.error.code << ": " << r.error.text << '\n';
}
```

### Start a daemon (event)

```cpp
iplusplusdme::Method m;
m.name = "OnMoveReportE";
// ... build (Time(0.5), Dis(0.2), X(), Y(), Z()) ...
auto evtTag = cli.startDaemon(m, [](const iplusplusdme::Response& r) {
    // called on the I/O thread for each Data line under evtTag
});
// later:
cli.send(iplusplusdme::Method{"StopDaemon", { iplusplusdme::ETagArg{evtTag} }});
cli.unregisterDaemon(evtTag);
```

### Embed your own server logic

```cpp
class MyCmm : public iplusplusdme::Server {
public:
    MyCmm() {
        registerHandler("Home",
            [this](iplusplusdme::TransactionContext& ctx,
                   const iplusplusdme::Method&) {
                // ... drive real motion ...
            });
        // register the rest of the spec methods you support
    }
};
```

## Conformance notes

- **Numbers** are kept as their original textual form on the wire
  (spec §6.1.4.2 mandates ≤ 16 digits). Double conversion is therefore
  optional and loss-free.
- **XML data delimiter** (`§` in the printed spec) is encoded here as the
  ASCII fallback `$` — override with `-DIPLUSPLUSDME_XML_DELIM=...` if
  your peer uses a different convention.
- Severity ≥ 2 transactions are tagged in error responses but the server
  side does *not* aggressively suppress further commands; callers must
  invoke `ClearAllErrors()` per spec §6.2.5.
- Out of scope (deferred TODOs): scanning (ch. 11), rotary table (ch. 12),
  form testers (ch. 13), property handling chapters 6.3.6/6.3.7,
  multi-arm support (ch. 10), vendor namespaces (`BS.`, `CZ.`, `WP.`,
  `MI.`, `RW.`, `MW.` per §9.1).

## License

MIT. The reference text from the I++ DME specification is © I++ DME
working group; this code does not redistribute the spec, only implements
its protocol.
