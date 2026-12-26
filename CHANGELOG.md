# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Changed

- Updated to CAS BACnet Stack 6.x `1cafa459` (6.4.0, 2026-12-25); no example code
  changed. The PICS Firmware Revision is now 6.4.0.0.
- **VeriBACnet project** refreshed on stack 6.4.0: 272 tests selected, was 263. The run on 2026-12-25 (VeriBACnet 0.22.0, unattended): 97 PASS, 175 SKIP, 0 FAIL.
  `tests/veribacnet/RESULTS.md` still describes an earlier run.

## [1.2.0] - 2026-12-09

### Added

- **`--dcc-password <string>`** sets the DeviceCommunicationControl and
  ReinitializeDevice password at start-up (default empty: no password
  required); the start-up says when one is set, never what it is. It replaces
  the `DCC_PASSWORD` constant in `main.cpp`.
- **`tests/dcc_test.py`**, a Wire Test for `--dcc-password`: a wrong or missing
  password is refused on DeviceCommunicationControl and ReinitializeDevice
  (SECURITY / PASSWORD_FAILURE), plain DISABLE is refused, and with
  DISABLE_INITIATION the device still answers reads and Who-Is.

### Changed

- Updated to CAS BACnet Stack 6.x `343774c8` (6.3.0, 2026-12-09). The PICS
  Firmware Revision is now 6.3.0.0, and the VeriBACnet project (device snapshot,
  EPICS and IUT description) is re-captured from the 6.3.0 build.
- **The password check is common/'s `PasswordMatches`**; the example's own
  `PasswordAccepted()` is removed.
- **`--help` lists every option the example reads**: `--dcc-password`, and
  `--peerIp` / `--peerPort` (`PrintExampleOptions()`).
- **`tests/discovery_test.py`** describes its three named Network Port reads
  instead of citing issue numbers, in its comments and check messages.
- The README and AGENTS.md name the vendored `common/` helper 3.7.0.
- **The client keys report the answers** (#7). `main.cpp` registers the stack's
  client hooks (SimpleACK, Error, Reject, Abort, timeout) and prints the answer
  to each ReadProperty, WriteProperty and SubscribeCOV it sends, matched by
  invoke id. The README and TODO.md no longer say the API has no way to observe
  a WriteProperty SimpleACK; they say which answers carry data and are not
  decoded (a ReadProperty-ACK, a COV notification).
- **Key `r` subscribes to a credential reader** (#7): SubscribeCOV now goes to
  the other device's Credential Data Input 1, which a credential reader such
  as B-ACCR-CPP serves with COV. The door controller B-ACDC-CPP does not
  execute SubscribeCOV, so `r` never succeeded against it.
- **README in the series order:** "What is the B-AACC profile?", the device,
  the scenario (with acting as a client, scheduling, and communication
  control, restart, backup and restore under it), what the example supports,
  and the rest. The Blocked Example note says Chipkin has not yet added the
  missing parts to the public API, instead of quoting an internal decision.
- **Links to the stack documentation on bacnetstack.com:** the profile and BIBB
  pages, building the examples and presets, troubleshooting and debug logging,
  the new-device checklist, serving property values, the property callbacks,
  the Network Port, the `BACnetStack_Tick()` lifecycle, alarms, the device
  clock, DeviceCommunicationControl, ReinitializeDevice and client requests.
  The README's "What is BACnet?" now points to the BACnet primer.
- **The profile example table** links each profile to its bacnetstack.com page,
  and names the stack issues blocked examples wait on without linking them.
- **`main.cpp` sections are numbered 1 to 9** and say what each does (the old
  1, 2, 2a, 2b, 2.5, 3). The 15-byte ReadProperty/WriteProperty element layout
  is drawn next to `PackReadPropertyElement()`. The property callback section
  explains the `errorCode` argument and the stack's fallback in a few lines.
- **Plain words, no internal material:** history notes ("earlier versions
  said"), the stack owner's ruling, internal stack file and test-tool names,
  references to files the reader does not have, private stack issue links and
  undefined terms ("Peer", "A-side", "Profile Function", "Stack Pin") are gone
  from the code and docs. Where the code was copied from is in AGENTS.md.
- `docs/plan.md` (a stub) is removed.
- `wiretest/` (the series' shared test harness) updated from 0.6.0 to 0.7.0. It
  only adds helpers; the Wire Tests are unchanged.
- Each service is enabled with its own `BACnetStack_SetServiceEnabled` call and
  error message, as in the series template (B-SS-CPP), instead of a table and a
  loop.
- CI: the checkout no longer leaves the access token in `.git/config`
  (`persist-credentials: false`). The Wire Tests step is named "Wire Tests": it
  runs every script in `tests/`, not only discovery.
- docs/PICS.md gives Firmware Revision 6.1.2.0, the stack this example is built
  on.

### Fixed

- The Device's Description is now under the stack's 255-octet limit. At 287
  octets, stack 6.1.2 answered a ReadProperty of it with an Error
  (value-out-of-range), and the discovery Wire Test failed (#8). It is now 237
  octets, and a `static_assert` stops a longer one from compiling.
- **COV notifications from a subscribed device are acknowledged.** The device
  did not execute ConfirmedCOVNotification, so it answered the notifications
  its own SubscribeCOV brought with Reject `unrecognized-service`. It now
  enables Confirmed- and UnconfirmedCOVNotification.
- **The client section's comment named the B-ACDC door controller "Chipkin
  Example B-AACC"**; it is "Chipkin Example B-ACDC", and the comment is
  rewritten (#7).
- **The Network Port's `APDU_Length` branch is removed**: the stack answers it
  for a BACnet/IP port. The TUTORIAL no longer says a forgotten `Object_Name`
  reads as "undefined"; it reads as "Object <type>,<instance>".
- **A time sync now moves the clock the stack reads.** `SetSystemTime` sets
  common/'s device clock (`CASExampleHelper::SetClockOffsetSeconds`), which
  common/ hands the stack as its system time, and Local_Date / Local_Time are
  served from it (`GetDeviceTime()`). The example kept an offset of its own that
  only Local_Date / Local_Time used, so after a sync the stack's own time stamps
  and COV subscription lifetimes stayed on the host clock. (Schedules and
  Calendars already followed the sync: they read Local_Date / Local_Time.)
- **The VeriBACnet project matches this build again**, so its 7.1.1 and 7.1.3
  pass (they failed). The device snapshot is re-captured; the EPICS and IUT
  description give Firmware_Revision 6.1.2.0 (they had 6.0.23.0), and the EPICS
  lists the Network Port's BBMD_Accept_FD_Registrations,
  BBMD_Broadcast_Distribution_Table and BBMD_Foreign_Device_Table, which stack
  6.1.2 lists on every BACnet/IP port it can make a BBMD (Table 12-71.3,
  footnote 4).
- The VeriBACnet EPICS gives the Device's Description (it was empty) and a
  Protocol_Services_Supported with ConfirmedCOVNotification and
  UnconfirmedCOVNotification, which the example executes for its peer door
  controller.

## [1.1.1] - 2026-11-02

Built on CAS BACnet Stack 6.x (`1e7dffe2b`).

This is still a **Blocked Example**, blocked on
[chipkin/cas-bacnet-stack#2150](https://github.com/chipkin/cas-bacnet-stack/issues/2150)
and [#2044](https://github.com/chipkin/cas-bacnet-stack/issues/2044). It makes
no grant or deny decision and generates no access-event notification.

### Changed

- **CAS BACnet Stack updated** to 6.x (`1e7dffe2b`). At this version the stack
  no longer gives the example an address for a broadcast it sends on its own,
  such as the I-Am that answers a Who-Is; the vendored helper chooses it (next
  item). An Access Credential's `Assigned_Access_Rights` and
  `Authentication_Factors`, an Access Rights object's `Positive_Access_Rules`
  and `Negative_Access_Rules`, and an Access Point's `Access_Doors` now read as
  an empty list instead of Error unknown-property; the example still cannot
  fill them (#2150).
- **Vendored `common/` updated to 3.6.1.** A broadcast the stack sends without
  a destination address (a network layer message, or an unconfirmed I-Am or
  I-Have) is broadcast on the subnet and also sent unicast to the last client
  heard from on another UDP port of the same host, so a tool running beside
  the example still hears the answer. Event notifications and BBMD-forwarded
  messages are not copied. See `common/CHANGELOG.md`.
- **VeriBACnet project** (`tests/veribacnet/`): the EPICS no longer gives a
  fixed state for Access Door 1, whose state follows the Schedule.
- **README**: the five authorization-data properties are described as they
  read at this stack version; the profile example table is the same in every
  example, with the five blocked examples marked with their open stack issue.
- **TODO.md** brought up to date for this version.

## [1.1.0] - 2026-10-27

This is a **Blocked Example**. The CAS BACnet Stack cannot yet perform the full
B-AACC Profile Function (ANSI/ASHRAE 135-2024 L.6.1) through its customer
interface. See the note at the top of the README.

- **Does today:** serves everything B-ACC-CPP serves plus an Access User object,
  and sends ReadProperty, WriteProperty and SubscribeCOV to a peer device's door.
- **Does not do today:** the authorization data (Access Credential, Access Rights
  and Access Point rule and door lists) cannot be served, no access-event
  notification can be generated, and replies to the requests it sends cannot be
  consumed. It makes no grant or deny decision. The PICS therefore does not claim
  DS-ACUC-B, DS-ACSC-B, AE-AC-B or AE-EL-I-B.

Built on CAS BACnet Stack 6.x (`69b6249f`).

### Added

- **Automated self-tests** under `tests/`: a discovery test that reads every
  property of every object, plus time-synchronization and recipient-list tests.
- **`--deviceName <text>`** sets the Device's `Object_Name` at start-up. The
  default is unchanged and the name cannot be written over BACnet. `--help` now
  lists only the options this example reads.
- **TUTORIAL.md** (extending the example, troubleshooting) and **docs/PICS.md**
  (Annex A style, including the client-side initiate and execute split).

### Changed

- **Device renamed** from "Rainbow" to "Chipkin Example B-AACC" so examples on one
  network can be told apart. Object names such as "Bronze" are unchanged.
- **Build now compiles the stack source directly into the executable**:
  `cmake -B build -S .` then `cmake --build build --config Release` on every
  platform; the separate static-library step is gone.
- **Protocol_Revision is 30** and segmentation is `segmented-both`.
- **BIBB claims corrected** against Annex K, as listed above. DS-ACAD-A and
  DS-COV-A are not claimed and DS-RP-A is partial. The peer device is named
  "Chipkin Example B-ACDC".
- **Database_Revision reads 16** in the PICS (the stack counts the objects added
  at start-up, cl. 12.11).
- **Notification Class 1 `Recipient_List` is writable.** The default entry is the
  single local-broadcast recipient with Process Identifier 0 (cl. 12.21) and
  returns at restart.
- **Access Point 1 `Access_Event_Credential`** now reads as the "no credential"
  reference (cl. 12.31.30) instead of an error.

### Fixed

- **Access Door 1 now accepts pulse-unlock and extended-pulse-unlock** commands
  (cl. 12.26.16, 12.26.17) and relinquishes them after the pulse time. The door
  timings are now 3.0 s, 10.0 s and 3.0 s.
- **TimeSynchronization and UTCTimeSynchronization set the device clock.**
  Previously they were acknowledged but ignored.
- **SubscribeCOV accepts lifetimes up to 8 hours** (was refused above 1 hour).
- **Analog Input 1 has `COV_Increment`** (1.0), as cl. 12.2 requires for COV.
- **Device `Local_Date` and `Local_Time` are served**, so Schedule 1 now evaluates
  and drives the door.
- **Credential Data Input 1 `Supported_Formats`** is served and lists
  simple-number32 (it previously listed an invalid format).
- **Application_Software_Version and Firmware_Revision** report the real build
  version and stack version instead of a fixed "1.0.0".
- **Requests no longer go unanswered on Windows** in rare timing cases (shared
  `common/` 3.5.0, which also adds the `--deviceName` helper).
- **PICS** lists the COV notification services the device sends.

## [1.0.0] - 2026-09-15

### Added

- Initial **B-AACC (Advanced Access Control Controller)** profile example in C++,
  extending B-ACC-CPP. Built on CAS BACnet Stack 6.x (`abd4cee1`, 6.0.21).
- Supports DS-RP-B, DS-RPM-B, DS-WP-B, DS-WPM-B, DS-COV-B, SCHED-I-B, DM-BR-B,
  DM-DDB-A/B, DM-DOB-B, DM-DCC-B, DM-TS-B, DM-UTC-B, DM-RD-B, AE-ACK-B and
  AE-INFO-B.
- Objects: the B-ACC set (sensors, Access Door, Credential Data Input, Access
  Point, Access Zone, Access Credential, Access Rights, Event Log, Schedule,
  Calendar, File, Notification Class, Network Port) plus Access User 1 "Denim".
- Client keys 'd', 'w' and 'r' send ReadProperty, WriteProperty and SubscribeCOV
  to a peer device (a local B-ACDC-CPP instance), and fire once at start-up.

### Known gaps

- Access-event notifications (AE-AC-B) cannot be generated, and several
  access-family list properties, including Access User `Credentials`, cannot be
  served. Credential Data Input (DS-ACCDI-A) is not implemented.
- Replies to the client requests cannot be observed in-process.
