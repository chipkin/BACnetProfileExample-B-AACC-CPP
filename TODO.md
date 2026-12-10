# TODO - known gaps

At v1.1.1, CAS BACnet Stack `6.x` @ `1e7dffe2b` (6.0.23). Re-check every entry
whenever the stack version changes.

**This is a Blocked Example.** What a B-AACC is for (ANSI/ASHRAE 135-2024
L.6.1: "performs physical access control authentication and authorization for
physical access. It supports the modification of its Access User, Access
Credential, and Access Rights objects by another device ... It is capable to
use remote Access Control Door Controller devices and remote Access Control
Credential Reader devices", with access-event notifications) needs items 1 and
2. Both are parts of the stack that are not on its public API yet; contact
Chipkin if you need B-AACC. Items 5 and 6 are the client half; they would be
needed too.

## 1. AE-AC-B: no public way to generate an ACCESS_EVENT notification

Tracked by the stack team as stack #2044.

The stack's access-event algorithm is not on the public API, there is no
generic "send this event notification" call, and the stack refuses the generic
change-of-state algorithm on an Access Point ("intrinsic algorithm
changeOfState is not supported by objectType=[33]"). So nothing in this example
generates an event notification of any kind.

Knock-on: AE-EL-I-B (K.2.21, required for B-AACC) is not claimed either. Event
Log 1 ("Beige") exists, but with no notification generated it never collects
anything.

## 2. DS-ACUC-B / DS-ACSC-B: the authorization-data properties cannot be served

Tracked by the stack team as stack #2150.

Five required properties carry the authorization data:

| Object | Property |
|---|---|
| Access Credential 1 "Coral" | `Assigned_Access_Rights` (256) |
| Access Credential 1 "Coral" | `Authentication_Factors` (257) |
| Access Point 1 "Copper" | `Access_Doors` (246) |
| Access Rights 1 "Cyan" | `Negative_Access_Rules` (288) |
| Access Rights 1 "Cyan" | `Positive_Access_Rules` (302) |

The stack answers each with an empty list, so the discovery Wire Test prints
`[GAP CLOSED]` for all five. That closes the read error only: the public API
still has no typed Get callback for these constructed types, so the example
cannot put a credential, a rule or a door in them.

Access Point 1 `Access_Event_Credential` (249) reads as the "no credential"
reference (accessCredential, 4194303) cl. 12.31.30 asks for, and the Wire Test
requires it to read as a value.

They say which credential carries which factors and rights, and which rules
allow whom through which point. Without them another device cannot read or
configure the authorization data, which is what a B-AACC is for and the
substance of DS-ACUC-B (K.1.34) and DS-ACSC-B (K.1.36). The Wire Test still
lists them as known gaps; turning them into checked requirements waits on
stack #2150, when they can hold the example's own data.

Same class: Access User 1 ("Denim")'s required `Credentials` (265, BACnetLIST
of BACnetDeviceObjectReference) reads as an empty list and cannot be filled
through the public API.

## 3. Calendar 1 ("Cream") still uses the generic object

Not a stack gap: the stack's Calendar engine is on the public API
(`BACnetStack_AddCalendarObject`, `AddCalendarDateEntry`,
`AddScheduleExceptionEventWithCalendarReference`). This example still adds
Cream with `BACnetStack_AddObject` and serves `Present_Value` = false itself,
and Saffron uses an inline exception date. Moving Cream to the engine is
example work; the B-AAC example shows it.

## 4. Backup/restore payload round-trip not re-tested

At stack 6.0.21 an `AtomicReadFile` against File 1 ("Ivory") during an active
backup session aborted. The stack fix for `File_Size` (stack #2152, closed)
covered it, and `File_Size` now reads as a value, but the full backup and
restore cycle has not been re-run with this stack version.

## 5. DS-ACCDI-A: not claimed

K.1.39 requires subscribing for COV in a remote Credential Data Input and
receiving "all forms of BACnetAuthenticationFactor values conveyed in COV
notifications". Key `r` sends that subscription (to Credential Data Input 1 of
the device at `--peerPort`), and the notifications arrive, but this example does
not decode the AuthenticationFactor values in them (item 6).

## 6. Client: the values in the other device's answers are not decoded

`d`, `w` and `r` (and once at start-up) send ReadProperty, WriteProperty and
SubscribeCOV. The client hooks report every answer that carries no data: a
SimpleACK, an Error, a Reject, an Abort, or a timeout. Tried against the
B-ACDC-CPP door controller and the B-ACCR-CPP credential reader:

- `w` to B-ACDC-CPP: SimpleACK, and the door changes on the other device.
- `r` to B-ACCR-CPP: SimpleACK, then `ConfirmedCOVNotification` frames, which
  the stack acknowledges. While it does, the stack's debug log prints
  `Error: PANIC - unknown context when decoding` lines for the
  AuthenticationFactor value in them.
- `r` to B-ACDC-CPP: Reject `unrecognized-service` (it does not execute
  SubscribeCOV).

An answer that carries data - the ReadProperty-ACK of `d`, and the COV
notifications after `r` - has no hook: it arrives as a frame through the
receive callback, and the application decodes it there (for example with
`BACnetStack_DecodeAs()`). This example uses the shared helper's receive
callback, which logs the frame but does not hand it to `main.cpp`. Decoding it
means owning the socket and the receive callback in `main.cpp`, as the B-BC-CPP
example does for its ReadProperty answers. Until then DS-RP-A and DS-COV-A are
partial: "retrieve the values of BACnet objects from other devices" in L.6.1
means using the values. DS-RPM-A (ReadPropertyMultiple) is not sent at all.

## 7. Authorization_Mode accepts only authorize and deny-all

Access Point 1 ("Copper") `Authorization_Mode` is writable, stored, and gates
nothing. It accepts `authorize` (0) and `denyAll` (2) and refuses the other four
defined values with `VALUE_OUT_OF_RANGE`. That is legal, but a client that writes
another defined value is refused. Accepting all six is a small example change; it
does not unblock anything.
