# BACnet B-AACC (Advanced Access Control Controller) - C++ example

> **Blocked Example.** The CAS BACnet Stack cannot yet do what a B-AACC is for -
> authentication and authorization for physical access, configured through the
> device's Access User, Access Credential and Access Rights objects, using remote
> door controllers and credential readers, and reported as access events
> (ANSI/ASHRAE 135-2024 Annex L.6.1). Two parts of the stack are missing from its
> public API. Chipkin has not yet added these to the public API; contact Chipkin
> if you need B-AACC.
>
> - **Stack #2150** - the properties that carry the authorization data cannot be
>   served: an Access Credential's `Authentication_Factors` and
>   `Assigned_Access_Rights`, an Access Rights object's `Positive_Access_Rules`
>   and `Negative_Access_Rules`, and an Access Point's `Access_Doors` (each reads
>   as an empty list the example cannot fill). So another device cannot read or
>   configure who may pass where, and DS-ACUC-B and DS-ACSC-B cannot be claimed.
> - **Stack #2044** - nothing on the public API generates an ACCESS_EVENT
>   notification, so AE-AC-B (and with it AE-EL-I-B) cannot be claimed.
>
> What it does today: a discoverable BACnet/IP device with the access object
> family, a Schedule that unlocks its door, COV, DeviceCommunicationControl,
> time synchronization, ReinitializeDevice and backup/restore, plus an Access
> User object. As a client it **sends** ReadProperty, WriteProperty and
> SubscribeCOV to other devices and reports each answer it gets. It makes **no**
> grant/deny decision.

A tutorial example showing how to implement as much of the BACnet **B-AACC
(Advanced Access Control Controller)** device profile as the
[CAS BACnet Stack](https://store.chipkin.com/services/stacks/bacnet-stack)
supports today, in C++. It serves the access-control object family over
**BACnet/IP (UDP 47808)**, and it also **initiates** requests of its own
(ReadProperty, WriteProperty, SubscribeCOV) to a door controller and a
credential reader.

**[Download a prebuilt binary](https://github.com/chipkin/BACnetProfileExample-B-AACC-CPP/releases)**
(Windows and Linux x64) - or build it yourself, see [Build](#build) below.

- **[TUTORIAL.md](TUTORIAL.md)** - how to extend this example and how to
  review it for conformance. Read it when you start turning this into your
  own device.
- **[docs/PICS.md](docs/PICS.md)** - the Protocol Implementation Conformance
  Statement: every object, every property, and who answers it.

> **Versions:** this document describes **example v1.2.0**, built and verified
> against **CAS BACnet Stack 6.4.0** (`6.x` @ `1cafa459b`), at
> **Protocol_Revision 30**, with the vendored `common/` helper at **v3.7.0**.
> Running the example prints all three - if what it prints disagrees with this
> line, trust the program and check `CHANGELOG.md`.

## What is the B-AACC (Advanced Access Control Controller) profile?

**B-AACC**, defined in Annex L.6.1 of ANSI/ASHRAE 135-2024, "performs
physical access control authentication and authorization for physical access.
It supports the modification of its Access User, Access Credential, and Access
Rights objects by another device. ... It is capable to use remote Access
Control Door Controller devices and remote Access Control Credential Reader
devices." Compared with B-ACC (L.6.2) it adds Access User objects, the client
side (it reads, writes and subscribes to other devices - a head-end access
controller talking to its door controllers and credential readers), event
logging and backup/restore. This example does not perform the access control
itself (see the Blocked Example note above).

More: [the B-AACC profile](https://bacnetstack.com/documentation/profiles/b-aacc/) on
bacnetstack.com, and [all the profiles](https://bacnetstack.com/profiles/).

## The device this example creates

| Object | Name | Notes |
|---|---|---|
| Device 389010 | Chipkin Example B-AACC | `--deviceID` / `--deviceName` override |
| Analog Input 1 | Bronze | REAL, degrees Celsius; read-only; COV-subscribable (COV_Increment 1.0) |
| Binary Input 1 | Emerald | active/inactive; read-only |
| Multi-State Input 1 | Hot Pink | state 1..3; read-only |
| Access Door 1 | Cobalt | BACnetDoorValue; commandable (lock/unlock); SCHED-I-B target |
| Credential Data Input 1 | Flax | AuthenticationFactor; Update_Time COV-subscribable |
| Access Point 1 | Copper | Access_Event writable (stands in for a credential read); Authorization_Mode writable, stored, gates nothing |
| Access Zone 1 | Ebony | Occupancy_State |
| Access Credential 1 | Coral | Credential_Status |
| Access Rights 1 | Cyan | Enable; Global_Identifier writable |
| **Access User 1** | **Denim** | **New in this profile.** User_Type; Global_Identifier writable; Credentials an empty list (TODO.md #2) |
| Event Log 1 | Beige | logs nothing: no event notification is ever generated (TODO.md #1) |
| Schedule 1 | Saffron | writes Cobalt at priority 12 |
| Calendar 1 | Cream | Date_List empty: added with the generic `AddObject`, not the stack's Calendar engine (TODO.md #3) |
| File 1 | Ivory | stream access, backup/restore payload |
| Notification Class 1 | Crimson | would route Copper's access events; Recipient_List writable |
| Network Port 1 | Vermilion | BACnet/IP |

## The scenario: a head-end controller serves its access objects and uses a door controller and a credential reader

A management station reads and writes this controller's access objects (the
B side), and the controller itself talks to the field devices it uses (the A
side, keys `d`, `w` and `r`):

1. **A client discovers it (DM-DDB-B)** and reads every object; the access
   objects answer with the values `main.cpp` holds.
2. **A management station commands the door (DS-WP-B).** WriteProperty
   Access Door 1 "Cobalt" `Present_Value` to `unlock` at a priority:
   `Lock_Status` follows. Schedule 1 "Saffron" unlocks it on weekday mornings
   (SCHED-I-B).
3. **The controller reads a door controller (DS-RP-A)** - key `d`: a
   ReadProperty of the other device's Access Door 1 `Present_Value`.
4. **The controller commands that door (DS-WP-A)** - key `w`: a WriteProperty
   of its `Present_Value`, lock and unlock in turn. The SimpleACK is reported
   on the console.
5. **The controller subscribes to a credential reader (DS-COV-A)** - key `r`:
   SubscribeCOV to the other device's Credential Data Input 1. The SimpleACK is
   reported, and the reader's COV notifications start arriving.

**When it fails**, each answer is reported on the console: an Error (for
example, `r` sent to a door controller that has no Credential Data Input), a
Reject (a device that does not execute SubscribeCOV answers
`unrecognized-service`), an Abort, or no answer at all after every retry.

### What is simulated

None of the simulation is BACnet code:

- **The sensor values.** Analog Input 1 "Bronze" is moved by the up/down arrow
  keys; the other inputs are constants.
- **The credential read.** Credential Data Input 1 "Flax" always holds the same
  four-octet demo badge. A WriteProperty to Access Point 1 "Copper"'s
  `Access_Event` stands in for a door's credential read; it changes the
  property only.
- **The device clock.** `Local_Date` / `Local_Time` are the host's clock plus an
  offset that TimeSynchronization sets.

### Acting as a client (DS-RP-A, DS-WP-A, DS-COV-A)

New in this profile. This device also **initiates** requests to another device
at `--peerIp` / `--peerPort` (default `127.0.0.1:47809`):

| Key | Request | To | Answered by |
|---|---|---|---|
| `d` | ReadProperty (DS-RP-A) | Access Door 1 `Present_Value` | a door controller, such as [B-ACDC-CPP](https://github.com/chipkin/BACnetProfileExample-B-ACDC-CPP) (device 389011) |
| `w` | WriteProperty (DS-WP-A) | Access Door 1 `Present_Value` (lock / unlock in turn, priority 8) | a door controller |
| `r` | SubscribeCOV (DS-COV-A) | Credential Data Input 1, 300 s lifetime, confirmed notifications | a credential reader that serves COV, such as [B-ACCR-CPP](https://github.com/chipkin/BACnetProfileExample-B-ACCR-CPP) (device 389012) |

All three are also sent once at start-up, so a run with no keyboard still sends
them. The stack reports each answer to the client hooks in `main.cpp`
(`BACnetStack_RegisterHookSimpleAck`, `HookError`, `HookReject`, `HookAbort`,
`HookTimeout`), which print it:

```
Client: the other device accepted the WriteProperty (SimpleACK, invoke id 141).
Client: the other device rejected the SubscribeCOV (Reject reason 9).
```

An answer that carries data - the ReadProperty-ACK with the door's value, and
the COV notifications that follow a subscription - has no hook: it arrives as an
ordinary frame through the receive callback, where the application decodes it
(for example with `BACnetStack_DecodeAs()`). This example's receive callback is
the shared helper's, which logs the frame (`RX ... ComplexACK: ReadProperty`,
`RX ... ConfirmedCOVNotification`) but does not decode the value (TODO.md #6).

To try it, run a door controller or a credential reader on this host first:

```bash
# Terminal 1: the other device, on its own port
./build/BACnetExampleBACDC --port 47809     # in BACnetProfileExample-B-ACDC-CPP (for d and w)
./build/BACnetExampleBACCR --port 47809     # or in BACnetProfileExample-B-ACCR-CPP (for r)

# Terminal 2: this device
./build/BACnetExampleBAACC --port 47808 --peerPort 47809
```

More: [acting as a client](https://bacnetstack.com/documentation/using-the-stack/acting-as-a-client/)
on bacnetstack.com, and the BIBB pages for
[DS-RP-A](https://bacnetstack.com/documentation/bibbs/ds-rp-a/),
[DS-WP-A](https://bacnetstack.com/documentation/bibbs/ds-wp-a/) and
[DS-COV-A](https://bacnetstack.com/documentation/bibbs/ds-cov-a/).

### Scheduling (SCHED-I-B)

Schedule 1 "Saffron" writes Access Door 1 "Cobalt"'s `Present_Value` at
priority 12: `unlock` every weekday at 08:00, `lock` (`Schedule_Default`) the
rest of the time, and one exception that keeps the door locked on 2026-12-25.
The stack's schedule engine evaluates against the Device's `Local_Date` /
`Local_Time`, which `main.cpp` serves from its device clock, so a
TimeSynchronization moves the schedule too (DM-TS-B, DM-UTC-B).

More: [SCHED-I-B](https://bacnetstack.com/documentation/bibbs/sched-i-b/) and
[the device clock](https://bacnetstack.com/documentation/platforms/time/) on
bacnetstack.com.

### Communication control, restart, backup and restore (DM-DCC-B, DM-RD-B, DM-BR-B)

DeviceCommunicationControl and ReinitializeDevice share one password check
(`CASExampleHelper::PasswordMatches()`), set with `--dcc-password` (empty by
default: no password required). The stack runs the enable/disable state machine. A
ReinitializeDevice COLDSTART or WARMSTART is accepted, then carried out about a
second later by the main loop, so the SimpleACK reaches the client first.

Backup and restore (DM-BR-B) is the stack's own engine: ReinitializeDevice
`startBackup` / `endBackup` / `startRestore` / `endRestore` / `abortRestore`
are accepted, and File 1 "Ivory" carries the payload through AtomicReadFile and
AtomicWriteFile.

More: [DeviceCommunicationControl](https://bacnetstack.com/documentation/using-the-stack/device-communication-control/)
and [ReinitializeDevice](https://bacnetstack.com/documentation/using-the-stack/reinitialize-device/)
on bacnetstack.com.

## What this example supports

The example implements as much of the B-AACC profile as the CAS BACnet
Stack's public API supports today. `docs/PICS.md` lists every BIBB,
every service, every object and every property, with a ✅/☐ for each - the
table below is the summary.

### BIBBs (BACnet Interoperability Building Blocks)

| BIBB | Description | Supported |
|------|-------------|:---------:|
| [DS-RP-B](https://bacnetstack.com/documentation/bibbs/ds-rp-b/), [DS-RPM-B](https://bacnetstack.com/documentation/bibbs/ds-rpm-b/) | ReadProperty / ReadPropertyMultiple (execute) | ✅ |
| [DS-RP-A](https://bacnetstack.com/documentation/bibbs/ds-rp-a/) | ReadProperty (**initiate**, key `d`) | ☐ partial: the request is sent and an Error, Reject, Abort or timeout is reported; the value in the answer is not decoded (TODO.md #6) |
| [DS-RPM-A](https://bacnetstack.com/documentation/bibbs/ds-rpm-a/) | ReadPropertyMultiple (**initiate**) | ☐ not claimed: this example does not send one (TODO.md #6) |
| [DS-WP-B](https://bacnetstack.com/documentation/bibbs/ds-wp-b/), [DS-WPM-B](https://bacnetstack.com/documentation/bibbs/ds-wpm-b/) | WriteProperty / WritePropertyMultiple (execute) | ✅ |
| [DS-WP-A](https://bacnetstack.com/documentation/bibbs/ds-wp-a/) | WriteProperty (**initiate**, key `w`) | ✅ the answer (SimpleACK or Error) is reported |
| [DS-COV-B](https://bacnetstack.com/documentation/bibbs/ds-cov-b/) | SubscribeCOV (execute - Bronze's Present_Value, Flax's Update_Time) | ✅ |
| [DS-COV-A](https://bacnetstack.com/documentation/bibbs/ds-cov-a/) | SubscribeCOV (**initiate**, key `r`) | ☐ partial: the subscription's answer is reported and the notifications arrive, but their values are not decoded (TODO.md #6) |
| [DS-ACAD-A](https://bacnetstack.com/documentation/bibbs/ds-acad-a/) | Access Control Access Door - A (K.1.37: read and write all forms of all standard properties of Access Door objects) | ☐ not claimed: only the other door's `Present_Value` is touched |
| [DS-ACCDI-A](https://bacnetstack.com/documentation/bibbs/ds-accdi-a/) | Access Control Credential Data Input - A (K.1.39) | ☐ not claimed (TODO.md #5) |
| [DS-ACUC-B](https://bacnetstack.com/documentation/bibbs/ds-acuc-b/) | Access Control User Configuration - B (K.1.34: read/write the standard properties of Access Rights, Access User, Access Credential) | ❌ blocked on stack #2150 |
| [DS-ACSC-B](https://bacnetstack.com/documentation/bibbs/ds-acsc-b/) | Access Control Site Configuration - B (K.1.36: read/write the standard properties of Access Point, Access Zone, Access Door, Credential Data Input) | ❌ blocked on stack #2150 (Access Point) |
| [AE-AC-B](https://bacnetstack.com/documentation/bibbs/ae-ac-b/) | Alarm and Event Management - Access Control - B (K.2.32: generate ACCESS_EVENT notifications) | ❌ blocked on stack #2044 |
| [AE-ACK-B](https://bacnetstack.com/documentation/bibbs/ae-ack-b/), [AE-INFO-B](https://bacnetstack.com/documentation/bibbs/ae-info-b/) | Accept AcknowledgeAlarm, answer GetEventInformation | ✅ |
| [AE-EL-I-B](https://bacnetstack.com/documentation/bibbs/ae-el-i-b/) | Event Log - Internal - B (K.2.21: collect event notifications in an internal buffer) | ❌ nothing to collect: no notification is generated (stack #2044) |
| [SCHED-I-B](https://bacnetstack.com/documentation/bibbs/sched-i-b/) | Internal scheduling (Saffron unlocks Cobalt on a schedule) | ✅ |
| [DM-BR-B](https://bacnetstack.com/documentation/bibbs/dm-br-b/) | Backup and Restore (Ivory carries the payload) | ✅ |
| [DM-DDB-A](https://bacnetstack.com/documentation/bibbs/dm-ddb-a/), [DM-DDB-B](https://bacnetstack.com/documentation/bibbs/dm-ddb-b/), [DM-DOB-B](https://bacnetstack.com/documentation/bibbs/dm-dob-b/) | Who-Is/I-Am (answer + initiate), Who-Has/I-Have | ✅ |
| [DM-DCC-B](https://bacnetstack.com/documentation/bibbs/dm-dcc-b/) | DeviceCommunicationControl | ✅ |
| [DM-TS-B](https://bacnetstack.com/documentation/bibbs/dm-ts-b/), [DM-UTC-B](https://bacnetstack.com/documentation/bibbs/dm-utc-b/) | TimeSynchronization / UTCTimeSynchronization | ✅ |
| [DM-RD-B](https://bacnetstack.com/documentation/bibbs/dm-rd-b/) | ReinitializeDevice (also drives the backup/restore state machine) | ✅ |

**DS-ACCDI-A is not claimed.** It needs a COV subscription to a remote
Credential Data Input (key `r` sends one) and the use of the
AuthenticationFactor values in its notifications, which this example does not
decode. See `TODO.md` #5 and #6.

**AE-AC-B is not claimed.** Nothing on the public API can generate an
`accessEvent`-typed notification, and the stack refuses the generic
change-of-state algorithm on an Access Point, so no notification of any kind is
produced. Access Point 1 ("Copper")'s `Access_Event` property is real and
writable. See `TODO.md` #1.

**DS-ACUC-B and DS-ACSC-B are not claimed.** K.1.34 and K.1.36 define them as
answering reads and writes of the standard properties of the access objects,
which stack #2150 prevents. See `TODO.md` #2.

### Services and objects

`docs/PICS.md` section 4 lists every service this device both **executes**
(server / B-side) and **initiates** (client / A-side) - this profile does
both. Section 6 lists every object type and instance this device creates.

## Requires the CAS BACnet Stack (licensed product)

This example **builds against the CAS BACnet Stack, which is a commercial
Chipkin product** - it is not free or open source, and there is no
public/trial build. The stack is referenced here as the **private** git
submodule `submodules/cas-bacnet-stack`; you can only fetch and build it once
you have a CAS BACnet Stack license and access to that repository.

**To get the CAS BACnet Stack (and access to build this example), contact
Chipkin:** <https://store.chipkin.com/services/stacks/bacnet-stack> or
sales@chipkin.com.

You do not need a stack licence to *read* this example, or to run a
[prebuilt release binary](https://github.com/chipkin/BACnetProfileExample-B-AACC-CPP/releases).
The licence is what lets you *build* it - that is the part the stack
submodule gates.

## What's in this repository

This is a **self-contained** project. It ships:

- `main.cpp` - the example device.
- `common/` - the shared helper (UDP, callbacks, CLI, keyboard) vendored in.
- `CMakeLists.txt` - the build, the same on Windows, Linux, and macOS.
- `docs/PICS.md` - the conformance statement.
- `docs/objects.json` - source for `docs/PICS.md`'s generated objects table.
- `TODO.md` - what B-AACC requires that this example does not yet do, and why.
- `tests/` - the [Wire Tests](#wire-tests), and `wiretest/`, the shared Python
  harness they are written against (vendored, like `common/`).
- `submodules/cas-bacnet-stack/` - the **CAS BACnet Stack as a git submodule**
  (private; requires a license - see above). Its sources are compiled into
  the executable, so there is no library or DLL to build, ship, or install.

## Prerequisites

- A C++17 compiler (MSVC, GCC, or Clang).
- CMake >= 3.15.
- Git (to fetch the stack submodule).

### Windows

- **C++ compiler** - install
  [Visual Studio Community](https://visualstudio.microsoft.com/downloads/)
  (free) and select the **"Desktop development with C++"** workload.
- **CMake** - from <https://cmake.org/download/>, or `winget install Kitware.CMake`.

### Linux / macOS

- Debian/Ubuntu: `sudo apt install build-essential cmake git`
- macOS: `xcode-select --install` and `brew install cmake`

## Build

CMake only, and the same two commands on every platform:

```bash
git clone --recursive https://github.com/chipkin/BACnetProfileExample-B-AACC-CPP.git
cd BACnetProfileExample-B-AACC-CPP

cmake -B build -S .
cmake --build build --config Release
```

Already cloned without `--recursive`? Run `git submodule update --init --recursive`
first - the build needs the stack submodule.

> **The first build takes a few minutes** - it compiles the entire CAS BACnet
> Stack (~600 source files) into the executable. Rebuilds after that are
> incremental and take seconds.

If your CAS BACnet Stack lives somewhere other than the bundled submodule,
point CMake at it: `cmake -B build -S . -D CAS_STACK_DIR=/path/to/cas-bacnet-stack`.

More: [Building the examples](https://bacnetstack.com/documentation/getting-started/building-the-examples/)
and [stack presets](https://bacnetstack.com/documentation/configuration/presets/)
on bacnetstack.com. This example builds with the stack's default options. For a
smaller build, the `STACK_OPTION_PROFILE_B_AACC` preset turns on the B-side
services this example uses and the Schedule, Event Log and access object types;
add the Calendar, File and Notification Class objects
(`STACK_OPTION_OBJECT_TYPE_CALENDAR`, `_FILE`, `_NOTIFICATION_CLASS`), and
choose its other object types (Analog, Binary and Multi-State Input, Network
Port) yourself.

## Run

```bash
# Linux / macOS
./build/BACnetExampleBAACC

# Windows
.\build\Release\BACnetExampleBAACC.exe
```

Expected output (no other device running at the default `--peerPort`):

```
BACnet Advanced Access Control Controller (B-AACC) Example - C++ v1.2.0
CAS BACnet Stack version: 6.4.0.0
Common helper (common/) version: 3.7.0
FYI: Listening for BACnet/IP on UDP port 47808 (Network Port 1).
TX 21 bytes to 192.168.3.255:47808 (broadcast) (Network Port 1) - Unconfirmed: I-Am
TX 8 bytes to 192.168.3.255:47808 (broadcast) (Network Port 1) - Unconfirmed: Who-Is
FYI: Device 389010 ("Chipkin Example B-AACC") ready. Vendor ID 389. Press 'h' for help.
FYI: Client requests go to 127.0.0.1:47809 (--peerIp/--peerPort). Keys: 'd' ReadProperty and 'w' WriteProperty of its Access Door 1, 'r' SubscribeCOV to its Credential Data Input 1.
TX 17 bytes to 127.0.0.1:47809 (Network Port 1) - ConfirmedRequest: ReadProperty Access_Door 1.Present_Value
Client: sent ReadProperty Access Door 1 Present_Value to 127.0.0.1:47809 (invoke id 140).
TX 23 bytes to 127.0.0.1:47809 (Network Port 1) - ConfirmedRequest: WriteProperty Access_Door 1.Present_Value
Client: sent WriteProperty Access Door 1 Present_Value <- 1 (unlock) @ priority 8 (invoke id 141).
TX 22 bytes to 127.0.0.1:47809 (Network Port 1) - ConfirmedRequest: SubscribeCOV
Client: sent SubscribeCOV Credential Data Input 1, 300 s lifetime (invoke id 142).
```

The device listens on UDP **47808** (BACnet/IP). Allow that port through your
firewall. To use a different port, pass `--port` (see below).

> **Red `Error:` lines at start-up are expected and are not your bug** - the
> stack's own debug logging shared by every example in this series (the device
> hearing its own broadcast I-Am, a one-time BACnet/SC UUID notice).
> [TUTORIAL.md](TUTORIAL.md#troubleshooting) explains both. More: [Troubleshooting](https://bacnetstack.com/documentation/getting-started/troubleshooting/)
> and [debug logging](https://bacnetstack.com/documentation/using-the-stack/debug-logging/)
> on bacnetstack.com.

### Command-line options

| Option | Default | Meaning |
|--------|---------|---------|
| `--port <n>` | `47808` | UDP port to listen on (BACnet/IP). |
| `--deviceID <n>` | `389010` | The device's BACnet instance number (BACnet requires this to be configurable). |
| `--deviceName <text>` | `Chipkin Example B-AACC` | The Device object's `Object_Name`, 1..255 bytes, no control characters. It must be unique across the BACnet internetwork, so give every unit its own (BACnet requires it to be configurable, like the instance). An invalid value prints a warning and keeps the default. |
| `--dcc-password <string>` | none | Require this password on DeviceCommunicationControl and ReinitializeDevice. Prints a `FYI: ... require a password` line at start-up (never the password). It crosses the wire in plaintext: a guard against accidents, not security. |
| `--peerIp <a.b.c.d>` | `127.0.0.1` | The IP address of the device the client keys send to. |
| `--peerPort <n>` | `47809` | The UDP port of that device. |
| `--xml` | off | Print every received and sent BACnet message as an indented XML block instead of a one-line summary (very verbose; for protocol debugging). |
| `--help`, `-h` | - | Show usage and exit. |
| `--version` | - | Print the example, stack, and `common/` helper versions, then exit. |

### Interactive commands

While the example runs, these keys are available:

| Key | Action |
|-----|--------|
| `h` | Show the version information and this command list. |
| `q` | Quit. |
| up arrow | Increase Analog Input 1 (`Bronze`) by 1.1 (also feeds its COV subscribers). |
| down arrow | Decrease Analog Input 1 (`Bronze`) by 1.1. |
| `d` | ReadProperty (DS-RP-A) of the other device's Access Door 1 `Present_Value`. |
| `w` | WriteProperty (DS-WP-A) of the other device's Access Door 1 `Present_Value` (lock / unlock in turn). |
| `r` | SubscribeCOV (DS-COV-A) to the other device's Credential Data Input 1. |

## Verify

Use a BACnet client such as the
[**CAS BACnet Explorer**](https://store.chipkin.com/products/tools/cas-bacnet-explorer),
plus a door controller and a credential reader for the client keys (see
[Acting as a client](#acting-as-a-client-ds-rp-a-ds-wp-a-ds-cov-a)):

1. **Discover** - send a **Who-Is**. The device replies with **I-Am** from
   instance **389010** (vendor **389**). It also broadcasts an I-Am at
   start-up.
2. **Browse the object model** - the device shows seventeen objects (see
   [The device this example creates](#the-device-this-example-creates)).
   Reading the Device's `Object_List` returns all of them.
3. **Read the Device** - ReadProperty `389010` -> `Object_Name` returns
   `"Chipkin Example B-AACC"`; `Protocol_Revision` returns `30`.
4. **Door command** - WriteProperty Cobalt's `Present_Value` to `unlock`(1) at a
   priority; confirm `Lock_Status`/`Door_Status` follow; relinquish and
   confirm it falls back to `Relinquish_Default` (`lock`).
5. **Access User 1 (Denim)** - ReadProperty `Object_Name` returns `"Denim"`;
   WriteProperty `Global_Identifier` and read it back.
6. **Client keys** - with a B-ACDC-CPP door controller at `--peerPort`, press
   `w`: this console prints `Client: the other device accepted the
   WriteProperty`, and the door controller's console shows the write. With a
   B-ACCR-CPP credential reader there, press `r`: the console prints `accepted
   the SubscribeCOV`, and the reader's `ConfirmedCOVNotification` frames follow.
7. **Confirm the documented gaps stay gaps** - `docs/PICS.md` and `TODO.md`
   list every property/service this build cannot serve; confirm a read of
   one of them (e.g. Access Credential's `Authentication_Factors`) answers the
   way TODO.md says it does.

For a property-by-property review against the conformance statement, and the
full Troubleshooting table, see [TUTORIAL.md](TUTORIAL.md).

## Wire Tests

The **Wire Tests** are the checks above, automated: Python scripts that start the
example and act as a BACnet client, talking to it over BACnet/IP (UDP) from
outside, as a real controller would. Here the client discovers the device -
Who-Is, the Device's `Object_List`, then for every object its `Property_List`
and a ReadProperty of every property it lists. Every read must come back as a
value, except the Event Log's `Log_Buffer`, which the standard makes
ReadRange-only. The five properties of stack #2150 are checked as known gaps and
do not fail the run: they read as empty lists, so each prints `[GAP CLOSED]`.
Python 3 standard library only:

```bash
python3 tests/run_wire_tests.py --exe build/BACnetExampleBAACC          # Linux/macOS
python tests\run_wire_tests.py --exe build\Release\BACnetExampleBAACC.exe   # Windows
```

| Script | What it proves |
|---|---|
| `discovery_test.py` | Every listed property of every object reads as a value |
| `recipient_list_test.py` | Notification Class 1's `Recipient_List` is writable and reads back what was written |
| `time_sync_test.py` | TimeSynchronization and UTCTimeSynchronization move the Device's `Local_Date` / `Local_Time` |
| `dcc_test.py` | `--dcc-password` guards DeviceCommunicationControl and ReinitializeDevice: a wrong or missing password is refused, the right one accepted; DISABLE_INITIATION keeps the device answering |

It ends with `ALL WIRE TESTS PASSED` (exit 0). CI runs it on Linux after the
smoke test. [tests/README.md](tests/README.md) says what each check proves. It
tests the B side only: it does not test the access control itself (the example
cannot perform it) or the client requests.

## The BACnet profile example series

<!-- PROFILE-TABLE:BEGIN (the same table is in every example repository: change them all together) -->
There is one example repository per standardized device profile in ASHRAE 135-2024 Annex L. An example marked ⛔ is blocked: the stack cannot yet perform that profile's function through its public API, and the example's README says what it does today. Pick the profile your device claims, then the language you build in. "Ask" means the example hasn't been built yet for that language - [contact Chipkin](https://store.chipkin.com/contact-us) if you need one.

### Controllers (Annex L.4)

| Profile | C++ | Node.js | C# | Rust | Python | Go |
|---|---|---|---|---|---|---|
| [**B-SS**](https://bacnetstack.com/documentation/profiles/b-ss/) Smart Sensor | [B-SS-CPP](https://github.com/chipkin/BACnetProfileExample-B-SS-CPP) | [B-SS-Node](https://github.com/chipkin/BACnetProfileExample-B-SS-Node) | [B-SS-CS](https://github.com/chipkin/BACnetProfileExample-B-SS-CS) | [B-SS-Rust](https://github.com/chipkin/BACnetProfileExample-B-SS-Rust) | [B-SS-Python](https://github.com/chipkin/BACnetProfileExample-B-SS-Python) | [B-SS-Go](https://github.com/chipkin/BACnetProfileExample-B-SS-Go) |
| [**B-SA**](https://bacnetstack.com/documentation/profiles/b-sa/) Smart Actuator | [B-SA-CPP](https://github.com/chipkin/BACnetProfileExample-B-SA-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-ASC**](https://bacnetstack.com/documentation/profiles/b-asc/) Application Specific Controller | [B-ASC-CPP](https://github.com/chipkin/BACnetProfileExample-B-ASC-CPP) | [B-ASC-Node](https://github.com/chipkin/BACnetProfileExample-B-ASC-Node) | [B-ASC-CS](https://github.com/chipkin/BACnetProfileExample-B-ASC-CS) | Ask | [B-ASC-Python](https://github.com/chipkin/BACnetProfileExample-B-ASC-Python) | Ask |
| [**B-AAC**](https://bacnetstack.com/documentation/profiles/b-aac/) Advanced Application Controller | [B-AAC-CPP](https://github.com/chipkin/BACnetProfileExample-B-AAC-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-BC**](https://bacnetstack.com/documentation/profiles/b-bc/) Building Controller | [B-BC-CPP](https://github.com/chipkin/BACnetProfileExample-B-BC-CPP) | Ask | [B-BC-CS](https://github.com/chipkin/BACnetProfileExample-B-BC-CS) | Ask | [B-BC-Python](https://github.com/chipkin/BACnetProfileExample-B-BC-Python) | Ask |

### Life safety controllers (Annex L.5)

| Profile | C++ | Node.js | C# | Rust | Python | Go |
|---|---|---|---|---|---|---|
| [**B-LSC**](https://bacnetstack.com/documentation/profiles/b-lsc/) Life Safety Controller | [B-LSC-CPP](https://github.com/chipkin/BACnetProfileExample-B-LSC-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-ALSC**](https://bacnetstack.com/documentation/profiles/b-alsc/) Advanced Life Safety Controller | [B-ALSC-CPP](https://github.com/chipkin/BACnetProfileExample-B-ALSC-CPP) | Ask | Ask | Ask | Ask | Ask |

### Access control controllers (Annex L.6)

| Profile | C++ | Node.js | C# | Rust | Python | Go |
|---|---|---|---|---|---|---|
| [**B-ACC**](https://bacnetstack.com/documentation/profiles/b-acc/) Access Control Controller | [B-ACC-CPP](https://github.com/chipkin/BACnetProfileExample-B-ACC-CPP) ⛔ blocked on stack #2150, #2044 | Ask | Ask | Ask | Ask | Ask |
| [**B-AACC**](https://bacnetstack.com/documentation/profiles/b-aacc/) Advanced Access Control Controller | [B-AACC-CPP](https://github.com/chipkin/BACnetProfileExample-B-AACC-CPP) ⛔ blocked on stack #2150, #2044 | Ask | Ask | Ask | Ask | Ask |

### Lighting controllers (Annex L.11)

| Profile | C++ | Node.js | C# | Rust | Python | Go |
|---|---|---|---|---|---|---|
| [**B-LD**](https://bacnetstack.com/documentation/profiles/b-ld/) Lighting Device | [B-LD-CPP](https://github.com/chipkin/BACnetProfileExample-B-LD-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-LS**](https://bacnetstack.com/documentation/profiles/b-ls/) Lighting Supervisor | [B-LS-CPP](https://github.com/chipkin/BACnetProfileExample-B-LS-CPP) | Ask | Ask | Ask | Ask | Ask |

### Elevator controllers (Annex L.13)

| Profile | C++ | Node.js | C# | Rust | Python | Go |
|---|---|---|---|---|---|---|
| [**B-EM**](https://bacnetstack.com/documentation/profiles/b-em/) Elevator Monitor | [B-EM-CPP](https://github.com/chipkin/BACnetProfileExample-B-EM-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-EC**](https://bacnetstack.com/documentation/profiles/b-ec/) Elevator Controller | [B-EC-CPP](https://github.com/chipkin/BACnetProfileExample-B-EC-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-AEC**](https://bacnetstack.com/documentation/profiles/b-aec/) Advanced Elevator Controller | [B-AEC-CPP](https://github.com/chipkin/BACnetProfileExample-B-AEC-CPP) | Ask | Ask | Ask | Ask | Ask |

### Authentication and authorization (Annex L.14)

| Profile | C++ | Node.js | C# | Rust | Python | Go |
|---|---|---|---|---|---|---|
| [**B-AS**](https://bacnetstack.com/documentation/profiles/b-as/) Authorization Server | [B-AS-CPP](https://github.com/chipkin/BACnetProfileExample-B-AS-CPP) ⛔ blocked on stack #2043 | Ask | Ask | Ask | Ask | Ask |

### Miscellaneous (Annex L.7, combinable with any one family)

| Profile | C++ | Node.js | C# | Rust | Python | Go |
|---|---|---|---|---|---|---|
| [**B-BBMD**](https://bacnetstack.com/documentation/profiles/b-bbmd/) Broadcast Management Device | [B-BBMD-CPP](https://github.com/chipkin/BACnetProfileExample-B-BBMD-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-ACDC**](https://bacnetstack.com/documentation/profiles/b-acdc/) Access Control Door Controller | [B-ACDC-CPP](https://github.com/chipkin/BACnetProfileExample-B-ACDC-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-ACCR**](https://bacnetstack.com/documentation/profiles/b-accr/) Access Control Credential Reader | [B-ACCR-CPP](https://github.com/chipkin/BACnetProfileExample-B-ACCR-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-RTR**](https://bacnetstack.com/documentation/profiles/b-rtr/) Router | [B-RTR-CPP](https://github.com/chipkin/BACnetProfileExample-B-RTR-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-GW**](https://bacnetstack.com/documentation/profiles/b-gw/) Gateway | [B-GW-CPP](https://github.com/chipkin/BACnetProfileExample-B-GW-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-DAP**](https://bacnetstack.com/documentation/profiles/b-dap/) Device Address Proxy | [B-DAP-CPP](https://github.com/chipkin/BACnetProfileExample-B-DAP-CPP) ⛔ blocked on stack #2032 | Ask | Ask | Ask | Ask | Ask |
| [**B-SCHUB**](https://bacnetstack.com/documentation/profiles/b-schub/) BACnet/SC Hub | [B-SCHUB-CPP](https://github.com/chipkin/BACnetProfileExample-B-SCHUB-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-GENERAL**](https://bacnetstack.com/documentation/profiles/b-general/) General device (Annex L.8) | *(satisfied by every example above)* | — | — | — | — | — |

### Operator interfaces and workstations (Annex L.1–L.3, L.9–L.10, L.12)

Client-side profiles.

| Profile | C++ | Node.js | C# | Rust | Python | Go |
|---|---|---|---|---|---|---|
| [**B-OD**](https://bacnetstack.com/documentation/profiles/b-od/) Operator Display | [B-OD-CPP](https://github.com/chipkin/BACnetProfileExample-B-OD-CPP) | Ask | Ask | Ask | Ask | Ask |
| [**B-OWS**](https://bacnetstack.com/documentation/profiles/b-ows/) Operator Workstation | planned | — | — | — | — | — |
| [**B-AWS**](https://bacnetstack.com/documentation/profiles/b-aws/) Advanced Operator Workstation | planned | — | — | — | — | — |
| [**B-XAWS**](https://bacnetstack.com/documentation/profiles/b-xaws/) Extended Advanced Operator Workstation | planned | — | — | — | — | — |
| [**B-LSAP**](https://bacnetstack.com/documentation/profiles/b-lsap/) Life Safety Annunciator Panel | planned | — | — | — | — | — |
| [**B-LSWS**](https://bacnetstack.com/documentation/profiles/b-lsws/) Life Safety Workstation | planned | — | — | — | — | — |
| [**B-ALSWS**](https://bacnetstack.com/documentation/profiles/b-alsws/) Advanced Life Safety Workstation | planned | — | — | — | — | — |
| [**B-ACSD**](https://bacnetstack.com/documentation/profiles/b-acsd/) Access Control Security Display | planned | — | — | — | — | — |
| [**B-ACWS**](https://bacnetstack.com/documentation/profiles/b-acws/) Access Control Workstation | planned | — | — | — | — | — |
| [**B-AACWS**](https://bacnetstack.com/documentation/profiles/b-aacws/) Advanced Access Control Workstation | planned | — | — | — | — | — |
| [**B-LOD**](https://bacnetstack.com/documentation/profiles/b-lod/) Lighting Operator Display | planned | — | — | — | — | — |
| [**B-ALWS**](https://bacnetstack.com/documentation/profiles/b-alws/) Advanced Lighting Workstation | planned | — | — | — | — | — |
| [**B-LCS**](https://bacnetstack.com/documentation/profiles/b-lcs/) Lighting Control Station | planned | — | — | — | — | — |
| [**B-ALCS**](https://bacnetstack.com/documentation/profiles/b-alcs/) Advanced Lighting Control Station | planned | — | — | — | — | — |
| [**B-ED**](https://bacnetstack.com/documentation/profiles/b-ed/) Elevator Display | planned | — | — | — | — | — |
| [**B-EWS**](https://bacnetstack.com/documentation/profiles/b-ews/) Elevator Workstation | planned | — | — | — | — | — |
| [**B-AEWS**](https://bacnetstack.com/documentation/profiles/b-aews/) Advanced Elevator Workstation | planned | — | — | — | — | — |

⛔ = Blocked Example (blocked on the named stack gap). "Ask" = not yet built for that language; contact Chipkin if you need it. Profile definitions: ANSI/ASHRAE 135-2024 Annex L, and each profile's page on <https://bacnetstack.com/profiles/>. BIBB definitions: Annex K. Get the stack: <https://store.chipkin.com/services/stacks/bacnet-stack>.
<!-- PROFILE-TABLE:END -->

## References

- **ANSI/ASHRAE Standard 135** (BACnet) - the protocol standard. Object model
  (Clause 12), services (Clause 15), BACnet/IP (Annex J), access control
  controller profiles (Annex L.6). Purchase / preview via the
  [ASHRAE store](https://www.ashrae.org/technical-resources/standards-and-guidelines).
- **What is BACnet?** - the BACnet primer:
  <https://bacnetstack.com/documentation/getting-started/bacnet-primer/>.
- **CAS BACnet Stack documentation** - <https://bacnetstack.com/documentation/>.
- **CAS BACnet Stack** - product page:
  <https://store.chipkin.com/services/stacks/bacnet-stack>.
- **CAS BACnet Explorer** - client for testing this device:
  <https://store.chipkin.com/products/tools/cas-bacnet-explorer>.
- **Shared helper used by this example** - [`common/README.md`](common/README.md).
- **The devices the client keys were tried against**:
  [BACnetProfileExample-B-ACDC-CPP](https://github.com/chipkin/BACnetProfileExample-B-ACDC-CPP) (door controller) and
  [BACnetProfileExample-B-ACCR-CPP](https://github.com/chipkin/BACnetProfileExample-B-ACCR-CPP) (credential reader).

See also [TUTORIAL.md](TUTORIAL.md), [docs/PICS.md](docs/PICS.md),
[TODO.md](TODO.md) and [CHANGELOG.md](CHANGELOG.md).
