// SPDX-License-Identifier: CC0-1.0
// Public-domain example code (CC0) - see LICENSE. The CAS BACnet Stack itself is
// a separate, commercially licensed product and is not covered by CC0.
// =============================================================================
// BACnet Profile Example - B-AACC (Advanced Access Control Controller) - C++
//
// BLOCKED EXAMPLE. This example implements as much of the BACnet "B-AACC"
// (Advanced Access Control Controller) device profile as the CAS BACnet Stack
// supports today. That does not include what a B-AACC is for: the stack cannot
// yet serve the properties that hold the authorization data (stack #2150), and
// has no customer-facing way to generate an ACCESS_EVENT notification (stack
// #2044). This file makes no grant/deny decision. See README.md and TODO.md.
//
// It serves the same objects as the B-ACC (Access Control Controller) example,
// adds an Access User object, and also acts as a CLIENT: it sends ReadProperty,
// WriteProperty and SubscribeCOV to another device (section 8).
//
// A B-AACC (ANSI/ASHRAE 135-2024, Annex L.6.1; BIBBs from the Annex L.6 table)
// must support:
//
//     DS-RP-A,B, DS-RPM-A,B - ReadProperty + ReadPropertyMultiple (this file
//                              initiates ReadProperty, key 'd'; the answer's
//                              value is not decoded here, TODO.md #6),
//     DS-WP-A,B, DS-WPM-B   - WriteProperty (+ initiate, key 'w'),
//     DS-COV-A,B            - SubscribeCOV (+ initiate, key 'r'),
//     DS-ACAD-A             - Access Control Access Door - A (K.1.37): read and write
//                              ALL forms of ALL standard properties of Access Door
//                              objects - NOT claimed: only Present_Value is touched,
//     DS-ACCDI-A            - Access Control Credential Data Input - A (K.1.39) - NOT
//                              claimed, see TODO.md #5,
//     DS-ACUC-B             - Access Control User Configuration (K.1.34): read and
//                              write the standard properties of Access Rights,
//                              Access User and Access Credential - NOT claimed,
//                              stack #2150,
//     DS-ACSC-B             - Access Control Site Configuration (K.1.36): read and
//                              write the standard properties of Access Point,
//                              Access Zone, Access Door and Credential Data Input -
//                              NOT claimed, stack #2150 (Access Point),
//     AE-AC-B                - generate ACCESS_EVENT notifications (K.2.32) - NOT
//                              claimed, stack #2044,
//     AE-ACK-B, AE-INFO-B    - accept AcknowledgeAlarm, answer GetEventInformation,
//     AE-EL-I-B              - Event Log - Internal (K.2.21): collect event
//                              notifications in an internal buffer - NOT claimed:
//                              the Event Log exists, but no notification is ever
//                              generated, so nothing is collected,
//     SCHED-I-B              - Schedule internal,
//     DM-BR-B                - Backup and Restore,
//     DM-DDB-A,B, DM-DOB-B   - Who-Is/I-Am (answer + initiate), Who-Has/I-Have,
//     DM-DCC-B               - DeviceCommunicationControl,
//     DM-TS-B / DM-UTC-B     - TimeSynchronization / UTCTimeSynchronization,
//     DM-RD-B                - ReinitializeDevice (also drives DM-BR-B's backup/
//                              restore state transitions - see ReinitializeDevice()).
//
// HOW THE ACCESS OBJECTS ARE BUILT: the customer API has no access-control
// engine to configure (no "add an Access Credential" call), so every access
// object here is built the same generic way as every other object in this
// series: BACnetStack_AddObject() plus this file's own Get/Set callbacks holding
// the object's state.
//
// NO ACCESS EVENT IS GENERATED. Access Point 1 ("Copper") carries the real
// Access_Event property (cl. 12.31), served by this file like any other
// enumerated property and writable so a client can set it. The access-event
// algorithm is not on the customer API, and the stack refuses the generic
// change-of-state algorithm on an Access Point, so no notification of any kind
// is produced. AE-AC-B is not claimed.
//
// The device keeps the three read-only sensor objects and the Network Port,
// and adds the access family:
//
//     Device 389010              "Chipkin Example B-AACC"     (instance configurable with --deviceID)
//     Analog Input  1             "Bronze"      (REAL, degrees Celsius; read-only)
//     Binary Input  1             "Emerald"     (active / inactive; read-only)
//     Multi-State Input 1         "Hot Pink"    (state 1..3; read-only)
//     Access Door 1               "Cobalt"      (BACnetDoorValue; WRITABLE, commandable)
//     Credential Data Input 1     "Flax"        (AuthenticationFactor; read-only, COV-subscribable)
//     Access Point 1              "Copper"      (Access_Event and Authorization_Mode writable; no event generated)
//     Access Zone 1                "Ebony"      (Occupancy_State)
//     Access Credential 1          "Coral"      (Credential_Status)
//     Access Rights 1              "Cyan"       (Enable; WRITABLE Global_Identifier)
//     Access User 1                "Denim"      (User_Type; WRITABLE Global_Identifier;
//                                                 Credentials an empty list, TODO.md #2)
//     Event Log 1                  "Beige"      (logs nothing: no notification is generated)
//     Schedule 1 / Calendar 1      "Saffron" / "Cream"   (drives Cobalt's lock schedule - SCHED-I-B)
//     File 1                       "Ivory"      (backup/restore payload carrier - DM-BR-B)
//     Notification Class 1         "Crimson"    (would route Copper's access events)
//     Network Port 1                "Vermilion" (the BACnet/IP port - required)
//
// Door command: Cobalt's Present_Value (a BACnetDoorValue) is commandable: a
// 16-slot Priority_Array, as for every commandable object. Copper's
// Authorization_Mode is WRITABLE (a management station can write `denyAll` /
// `authorize`), but it is only stored: nothing in this file makes an access
// decision for it to gate.
//
// DS-COV-B: Analog Input 1 (Bronze) and Credential Data Input 1 (Flax)'s
// Update_Time are COV-subscribable. A Credential Data Input subscribes on
// Update_Time, not Present_Value: a badge read that repeats the same value
// still changes Update_Time.
//
// SCHED-I-B: Saffron writes Cobalt's Present_Value (BACnetDoorValue, datatype
// code 9 = Enumerated) at a low priority whenever a Weekly_Schedule or
// Exception_Schedule entry is active; Schedule_Default applies the rest of
// the time - the natural "unlock the lobby door on weekday mornings" shape for
// an access controller.
//
// DM-BR-B: File 1 (Ivory, stream access) is the backup/restore payload
// carrier. BACnetStack_SetBackupAndRestoreEnabled plus all four
// Prepare/Complete Backup/Restore callbacks are registered; ReinitializeDevice
// accepts the five backup/restore states (startBackup/endBackup/startRestore/
// endRestore/abortRestore, values 2-6) - see ReinitializeDevice() below.
//
// Interactive keys (handled by the shared helper): h = help, q = quit, up/down
// = nudge Analog Input 1 by +/-1.1, d / w / r = send ReadProperty /
// WriteProperty / SubscribeCOV to the other device. A WriteProperty to Copper's
// Access_Event stands in for a credential read. Command line: --port <n>,
// --deviceID <n>, --deviceName <text>, --dcc-password <string>, --peerIp <a.b.c.d>,
// --peerPort <n>, --xml.
//
// All the UDP/stack plumbing lives in common/CASExampleHelper so this file can
// stay focused on the BACnet logic.
// =============================================================================

#include "CASExampleHelper.h"
#include "CASBACnetStackExampleConstants.h"
#include "CASBACnetStackAdapter.h" // the CAS BACnet Stack C API (BACnetStack_*); call
                                    // LoadBACnetFunctions() before any BACnetStack_* call -
                                    // see the top of main() below.

#include <stdio.h>
#include <string.h>
#include <string> // std::string - g_firmwareRevision, built at runtime; see its own comment below
#include <time.h>  // time(), localtime_s/localtime_r - the Device's Local_Date / Local_Time
#include <chrono> // std::chrono::steady_clock - Access Door pulse timers
#include <stdlib.h> // atoi() - used by ParsePeerArgs()

#if defined(_WIN32)
#include <windows.h> // Sleep()
#else
#include <unistd.h>  // usleep()
#endif

using namespace CASBACnetStackExampleConstants;

// -----------------------------------------------------------------------------
// 1. Configuration: the device's identity, its objects and their values
// -----------------------------------------------------------------------------
static const char* APP_NAME = "BACnet Advanced Access Control Controller (B-AACC) Example - C++";
static const char* APP_VERSION = "1.2.0\";

// The device instance. BACnet requires this to be configurable, so it defaults
// to 389010 and can be overridden on the command line with --deviceID.
static uint32_t g_deviceInstance = 389010;

// ---- Device identity: CHANGE ALL OF THIS BEFORE YOU SHIP --------------------
// Everything in this block is read by clients and shown to the operator in every
// discovery tool on the network. Left as-is, your product will appear on a real
// site announcing itself as a Chipkin demo. None of it is cosmetic:
// Object_Name must be unique across the BACnet internetwork, and Model_Name /
// Vendor_Identifier are what a building operator uses to identify your device.
//
// This block is the ship checklist. Every constant below has a note saying what
// to change it to; nothing here is safe to leave at its example value.
// The full checklist for a new device:
//   https://bacnetstack.com/documentation/getting-started/new-device-checklist/
// -----------------------------------------------------------------------------

// Your BACnet Vendor Identifier. 389 = Chipkin Automation Systems; change this
// to YOUR company's vendor ID before shipping a product. Vendor IDs are assigned
// by ASHRAE - request one (free) at https://bacnet.org/assigned-vendor-ids/.
// Update VENDOR_NAME below to match.
static const uint32_t VENDOR_IDENTIFIER = 389;

// The Device object's Object_Name - the DEFAULT one.
//
// THIS IS THE ONE THAT WILL BITE YOU. Object_Name must be unique across the
// whole BACnet internetwork (cl. 12.1.1.4), so it must be per-unit configurable,
// exactly like the instance. This example takes it at start-up with
// --deviceName <text> (common/ ParseDeviceNameArg, read into g_deviceName in
// main()); DEVICE_NAME is only what a unit announces when nobody configured it.
// Ship two units without --deviceName and BOTH announce the same Object_Name -
// a spec violation, and a hard BTL failure. In your product, configure the name
// per unit (a serial number, DIP switches, a config file, or this argument) and
// change the default below to something that says "not configured yet".
static const char* DEVICE_NAME = "Chipkin Example B-AACC";
static const char* g_deviceName = DEVICE_NAME; // --deviceName, or the default

// The Device object's Description. Change it to what YOUR device actually is;
// this string describes this tutorial and the BIBBs it demonstrates.
// Keep it to 255 octets (UTF-8 bytes) or fewer: the stack refuses a character
// string over 255 octets from a callback, and a ReadProperty of it gets an
// Error (value-out-of-range). The static_assert below checks it at compile time.
static const char DEVICE_DESCRIPTION[] =
    "Chipkin CAS BACnet Stack example - B-AACC (Advanced Access Control Controller). "
    "Blocked Example: no access control (stack #2150, #2044). "
    "DS-RP/RPM/WP/WPM-B, DS-COV-B, AE-ACK-B, AE-INFO-B, SCHED-I-B, "
    "DM-BR-B, DM-DCC-B, DM-RD-B, time sync.";
static_assert(sizeof(DEVICE_DESCRIPTION) - 1 <= 255,
              "DEVICE_DESCRIPTION is over 255 octets; the stack would refuse it");

// Device identity strings (read by clients, and used to populate I-Am).
//   VENDOR_NAME - your company name; it must match VENDOR_IDENTIFIER above.
//   MODEL_NAME  - your model designation. This is what a building operator reads
//                 to identify your device in a discovery tool.
static const char* VENDOR_NAME = "Chipkin Automation Systems";
static const char* MODEL_NAME = "CAS BACnet Stack Example - B-AACC";

// DeviceCommunicationControl password. A management station may include a password
// with a DeviceCommunicationControl (or ReinitializeDevice) request; the device
// accepts the command only if it matches. Empty = accept any request (no password
// required). The default is empty; `--dcc-password <string>` sets it at start-up
// (main() below). It crosses the wire in PLAINTEXT - a guard against accidents, not
// a security boundary. In your product, set it from your own configuration.
static const char* DEFAULT_DCC_PASSWORD = "";  // "" = no password required
static const char* g_dccPassword = DEFAULT_DCC_PASSWORD;

// Application_Software_Version (12) is just APP_VERSION - one source of
// truth, so it can never drift from what --version/the startup banner
// prints.
//
// Firmware_Revision (44) is meant to name the underlying platform/stack,
// not this example's own version - built at runtime from the CAS BACnet
// Stack's own BACnetStack_GetAPIMajorVersion()/etc. (the same 4 calls
// common/CASExampleHelper.cpp's PrintVersion() already uses for the
// startup banner's "CAS BACnet Stack version: X.Y.Z.W" line), so it can
// never go stale either - see g_firmwareRevision below, populated once
// right after LoadBACnetFunctions() succeeds (those functions are what
// the version getters themselves are, so they must be loaded first).
static std::string g_firmwareRevision;

// The sensor objects (all instance 1) and their colour names.
static const uint32_t ANALOG_INPUT_INSTANCE = 1;       // "Bronze"
static const uint32_t BINARY_INPUT_INSTANCE = 1;       // "Emerald"
static const uint32_t MULTI_STATE_INPUT_INSTANCE = 1;  // "Hot Pink"
static const uint32_t MULTI_STATE_INPUT_NUMBER_OF_STATES = 3;

// The Network Port object.
static const uint32_t NETWORK_PORT_INSTANCE = 1;       // "Vermilion"

static uint8_t g_ipAddress[4] = { 0, 0, 0, 0 };
static uint8_t g_ipSubnetMask[4] = { 0, 0, 0, 0 };
static uint8_t g_ipDefaultGateway[4] = { 0, 0, 0, 0 };
static uint16_t g_bacnetIpUdpPort = 47808;

// Analog Input 1's live present value (degrees Celsius).
static float g_analogInput1Value = 21.5f;

// -----------------------------------------------------------------------------
// Access-Control constants used only by this example (not in common/). The
// numbers are the BACnetObjectType, BACnetPropertyIdentifier and
// BACnetServicesSupported values of ANSI/ASHRAE 135-2024 clause 21.
// -----------------------------------------------------------------------------
static const uint16_t OBJECT_TYPE_ACCESS_DOOR = 30;
static const uint16_t OBJECT_TYPE_ACCESS_CREDENTIAL = 32;
static const uint16_t OBJECT_TYPE_ACCESS_POINT = 33;
static const uint16_t OBJECT_TYPE_ACCESS_RIGHTS = 34;
static const uint16_t OBJECT_TYPE_ACCESS_ZONE = 36;
static const uint16_t OBJECT_TYPE_CREDENTIAL_DATA_INPUT = 37;
static const uint16_t OBJECT_TYPE_EVENT_LOG = 25;
static const uint16_t OBJECT_TYPE_FILE = 10;
static const uint16_t OBJECT_TYPE_SCHEDULE = 17;
static const uint16_t OBJECT_TYPE_CALENDAR = 6;
static const uint16_t OBJECT_TYPE_ACCESS_USER = 35;

static const uint32_t PROPERTY_IDENTIFIER_RELIABILITY = 103;
static const uint32_t PROPERTY_IDENTIFIER_DOOR_EXTENDED_PULSE_TIME = 227;
static const uint32_t PROPERTY_IDENTIFIER_DOOR_OPEN_TOO_LONG_TIME = 229;
static const uint32_t PROPERTY_IDENTIFIER_DOOR_PULSE_TIME = 230;
static const uint32_t PROPERTY_IDENTIFIER_DOOR_STATUS = 231;
static const uint32_t PROPERTY_IDENTIFIER_LOCK_STATUS = 233;
static const uint32_t PROPERTY_IDENTIFIER_SECURED_STATUS = 235;
static const uint32_t PROPERTY_IDENTIFIER_ACCESS_EVENT = 247;
static const uint32_t PROPERTY_IDENTIFIER_ACCESS_EVENT_CREDENTIAL = 249;
static const uint32_t PROPERTY_IDENTIFIER_ACCESS_EVENT_TAG = 322;
static const uint32_t PROPERTY_IDENTIFIER_ACCESS_EVENT_TIME = 250;
static const uint32_t PROPERTY_IDENTIFIER_ACTIVATION_TIME = 254;
static const uint32_t PROPERTY_IDENTIFIER_ACTIVE_AUTHENTICATION_POLICY = 255;
static const uint32_t PROPERTY_IDENTIFIER_ASSIGNED_ACCESS_RIGHTS = 256;
static const uint32_t PROPERTY_IDENTIFIER_AUTHENTICATION_FACTORS = 257;
static const uint32_t PROPERTY_IDENTIFIER_AUTHENTICATION_STATUS = 260;
static const uint32_t PROPERTY_IDENTIFIER_AUTHORIZATION_MODE = 261;
static const uint32_t PROPERTY_IDENTIFIER_CREDENTIAL_DISABLE = 263;
static const uint32_t PROPERTY_IDENTIFIER_CREDENTIAL_STATUS = 264;
static const uint32_t PROPERTY_IDENTIFIER_ENABLE = 133;
static const uint32_t PROPERTY_IDENTIFIER_ENTRY_POINTS = 268;
static const uint32_t PROPERTY_IDENTIFIER_EXIT_POINTS = 269;
static const uint32_t PROPERTY_IDENTIFIER_EXPIRATION_TIME = 270;
static const uint32_t PROPERTY_IDENTIFIER_GLOBAL_IDENTIFIER = 323;
// Access User 1 ("Denim")'s User_Type (318, BACnetAccessUserType - REQUIRED, but
// the stack's default of 0, "asset", already answers it with no callback needed)
// and Credentials (265, BACnetLIST of BACnetDeviceObjectReference - REQUIRED;
// there is no customer-facing Get callback for a BACnetLIST of
// BACnetDeviceObjectReference, the same class of gap as stack #2150 for Access
// Credential/Rights' constructed-type properties. It reads as an empty list,
// which this file cannot fill - see TODO.md #2).
static const uint32_t PROPERTY_IDENTIFIER_USER_TYPE = 318;
static const uint32_t PROPERTY_IDENTIFIER_CREDENTIALS = 265;
static const uint32_t PROPERTY_IDENTIFIER_NEGATIVE_ACCESS_RULES = 288;
static const uint32_t PROPERTY_IDENTIFIER_NUMBER_OF_AUTHENTICATION_POLICIES = 289;
static const uint32_t PROPERTY_IDENTIFIER_OCCUPANCY_STATE = 296;
static const uint32_t PROPERTY_IDENTIFIER_POSITIVE_ACCESS_RULES = 302;
static const uint32_t PROPERTY_IDENTIFIER_REASON_FOR_DISABLE = 303;
static const uint32_t PROPERTY_IDENTIFIER_UPDATE_TIME = 189;
static const uint32_t PROPERTY_IDENTIFIER_SUPPORTED_FORMATS = 304;
static const uint32_t PROPERTY_IDENTIFIER_FILE_TYPE = 43;
static const uint32_t PROPERTY_IDENTIFIER_FILE_SIZE = 42;
static const uint32_t PROPERTY_IDENTIFIER_MODIFICATION_DATE = 71;
static const uint32_t PROPERTY_IDENTIFIER_ARCHIVE = 13;
static const uint32_t PROPERTY_IDENTIFIER_READ_ONLY = 99;

// -- BACnetDoorValue (Cobalt's Present_Value) --------------------------------
static const uint32_t DOOR_VALUE_LOCK = 0;
static const uint32_t DOOR_VALUE_UNLOCK = 1;
static const uint32_t DOOR_VALUE_PULSE_UNLOCK = 2;          // momentary unlock (Door_Pulse_Time)
static const uint32_t DOOR_VALUE_EXTENDED_PULSE_UNLOCK = 3; // longer momentary unlock (Door_Extended_Pulse_Time)

// Cobalt's door timings, in tenths of seconds (135-2024 cl. 12.26.16 / 12.26.17 /
// 12.26.18). A pulse is relinquished at its own priority when its time runs out.
static const uint32_t DOOR_PULSE_TIME_TENTHS = 30;          // 3.0 s
static const uint32_t DOOR_EXTENDED_PULSE_TIME_TENTHS = 100; // 10.0 s
static const uint32_t DOOR_OPEN_TOO_LONG_TIME_TENTHS = 30;   // 3.0 s (not monitored: no door contact)

// -- BACnetDoorStatus / BACnetLockStatus / BACnetDoorSecuredStatus (optional,
//    enabled below so this example demonstrates the full Access Door table). --
static const uint32_t DOOR_STATUS_CLOSED = 0;
static const uint32_t LOCK_STATUS_LOCKED = 0;
static const uint32_t LOCK_STATUS_UNLOCKED = 1;
static const uint32_t DOOR_SECURED_STATUS_SECURED = 0;
static const uint32_t DOOR_SECURED_STATUS_UNSECURED = 1;

// -- BACnetAccessEvent (Copper's Access_Event - the AE-AC-B demo trigger) ----
static const uint32_t ACCESS_EVENT_NONE = 0;
static const uint32_t ACCESS_EVENT_GRANTED = 1;
static const uint32_t ACCESS_EVENT_DENIED_UNKNOWN_CREDENTIAL = 129;

// -- BACnetAuthenticationStatus / BACnetAuthorizationMode (Copper) ----------
static const uint32_t AUTHENTICATION_STATUS_READY = 1;
static const uint32_t AUTHORIZATION_MODE_AUTHORIZE = 0;
static const uint32_t AUTHORIZATION_MODE_DENY_ALL = 2;

// -- BACnetAccessZoneOccupancyState (Ebony) ----------------------------------
static const uint32_t OCCUPANCY_STATE_NORMAL = 0;

// -- BACnetBinaryPV, reused for Access Credential's Credential_Status (Coral) -
static const uint32_t CREDENTIAL_STATUS_ACTIVE = 1;

static const uint32_t RELIABILITY_NO_FAULT_DETECTED = 0;
static const uint32_t SERVICE_SUBSCRIBE_COV = 5;
// The COV notifications a device it subscribed to (key 'r', DS-COV-A) sends back.
static const uint32_t SERVICE_CONFIRMED_COV_NOTIFICATION = 1;
static const uint32_t SERVICE_UNCONFIRMED_COV_NOTIFICATION = 28;
static const uint32_t SERVICE_ATOMIC_READ_FILE = 6;
static const uint32_t SERVICE_ATOMIC_WRITE_FILE = 7;

// -- File 1 "Ivory" (DM-BR-B's backup/restore payload carrier) --------------
static const uint32_t FILE_INSTANCE = 1;
static const uint32_t FILE_ACCESS_METHOD_STREAM = 1;
static const uint32_t FILE_MAX_SIZE = 4096;
static uint8_t g_fileData[FILE_MAX_SIZE];
static uint32_t g_fileDataLength = 0;
static bool g_fileArchive = false;

// -- BACnetReinitializedStateOfDevice backup/restore states (135-2024
//    cl. 12.11.39) - not in common/, which only knows COLDSTART/WARMSTART. --
static const uint32_t REINITIALIZE_STATE_STARTBACKUP = 2;
static const uint32_t REINITIALIZE_STATE_ENDBACKUP = 3;
static const uint32_t REINITIALIZE_STATE_STARTRESTORE = 4;
static const uint32_t REINITIALIZE_STATE_ENDRESTORE = 5;
static const uint32_t REINITIALIZE_STATE_ABORTRESTORE = 6;

// -- Schedule 1 "Saffron" / Calendar 1 "Cream" (SCHED-I-B) -------------------
static const uint32_t SCHEDULE_INSTANCE = 1;
static const uint32_t CALENDAR_INSTANCE = 1;
static const uint8_t SCHEDULE_WRITE_PRIORITY = 12;

// -- Event Log 1 "Beige" (logs nothing - no notification is generated) ------
static const uint32_t EVENT_LOG_INSTANCE = 1;
static const uint32_t EVENT_LOG_MAX_BUFFER_SIZE = 64;

static const uint32_t NOTIFICATION_CLASS_INSTANCE = 1;     // "Crimson"
static const uint8_t NC_PRIORITY_TO_OFFNORMAL = 100;
static const uint8_t NC_PRIORITY_TO_FAULT = 50;
static const uint8_t NC_PRIORITY_TO_NORMAL = 200;

// Recipient addressing: the local subnet broadcast, so any client on the subnet
// hears a notification; set RECIPIENT_USE_BROADCAST false and RECIPIENT_IP to
// send to one known client instead. This entry is the DEFAULT: Crimson's
// Recipient_List is also WRITABLE (see main()), so a management station can direct
// the alarms to its own recipients at run time. Cl. 12.21: a READ-ONLY list would have
// to be the single unconfirmed local-broadcast entry with Process Identifier 0. A
// written list lives for the life of the process, like every other value this example
// holds; a restart brings back this default.
static const uint32_t PROPERTY_IDENTIFIER_RECIPIENT_LIST = 102;
static const uint32_t RECIPIENT_PROCESS_IDENTIFIER = 1;
static const bool RECIPIENT_USE_BROADCAST = true;
static uint8_t RECIPIENT_IP[4] = { 0, 0, 0, 0 };

// COV settings (DS-COV-B).
// The longest lifetime a SubscribeCOV may ask for: 8 hours. The BTL Test Plan lists
// "Supports Lifetimes up to 8 hours in duration" as required for DS-COV-B (135.1
// 9.10.1.10); a longer lifetime is refused with SERVICES / VALUE_OUT_OF_RANGE.
static const uint32_t COV_MAX_ACTIVE_SUBSCRIPTIONS = 32;
static const uint32_t COV_MAX_SUPPORTED_LIFETIME_SECONDS = 8 * 60 * 60;

// Analog Input 1's COV_Increment (cl. 12.2.16): the smallest Present_Value change
// that sends a COV notification to a SubscribeCOV subscriber. Analog Input 1
// supports COV reporting, so cl. 12.2 footnote 2 REQUIRES this property; the stack
// leaves it absent unless the application enables it (see the setup in main()).
// 1.0 deg C: each up/down nudge (1.1) notifies. Not writable.
static const uint32_t PROPERTY_IDENTIFIER_COV_INCREMENT = 22;
static const float ANALOG_INPUT_COV_INCREMENT = 1.0f;

// A WriteProperty to a commandable Present_Value carries a priority 1..16.
static uint8_t EffectivePriority(uint8_t priority) {
    return (priority >= 1 && priority <= 16) ? priority : 16;
}

// -----------------------------------------------------------------------------
// Cobalt (Access Door 1) - the commandable object. A WriteProperty of
// Present_Value at a priority (1..16) sets that slot of the Priority_Array; a
// write of NULL relinquishes it. The stack reports the highest-priority slot
// that is set, or Relinquish_Default when none is, as the Present_Value.
// -----------------------------------------------------------------------------
static bool g_doorIsSet[16] = { false };
static double g_doorValue[16] = { 0 };
static double g_doorRelinquishDefault = DOOR_VALUE_LOCK;
// When each slot's PULSE_UNLOCK / EXTENDED_PULSE_UNLOCK runs out (0 = no pulse).
static uint64_t g_doorPulseExpiresAtMs[16] = { 0 };

static uint64_t NowMilliseconds() {
    return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void CommandDoorWrite(uint8_t priority, double value) {
    const uint8_t p = EffectivePriority(priority);
    const uint32_t doorValue = (uint32_t)value;
    const bool isPulse = (doorValue == DOOR_VALUE_PULSE_UNLOCK || doorValue == DOOR_VALUE_EXTENDED_PULSE_UNLOCK);
    if (isPulse) {
        // cl. 12.26.4: a pulse written while a higher priority commands the door
        // "will be relinquished immediately".
        for (uint8_t higher = 1; higher < p; ++higher) {
            if (g_doorIsSet[higher - 1]) {
                g_doorIsSet[p - 1] = false;
                g_doorPulseExpiresAtMs[p - 1] = 0;
                printf("Access Door 1 (Cobalt): pulse @ priority %u relinquished immediately - priority %u commands the door\n",
                       p, higher);
                return;
            }
        }
    }
    g_doorIsSet[p - 1] = true;
    g_doorValue[p - 1] = value;
    g_doorPulseExpiresAtMs[p - 1] = isPulse
        ? NowMilliseconds() + 100ull * (doorValue == DOOR_VALUE_PULSE_UNLOCK ? DOOR_PULSE_TIME_TENTHS
                                                                            : DOOR_EXTENDED_PULSE_TIME_TENTHS)
        : 0;
}
static void CommandDoorRelinquish(uint8_t priority) {
    const uint8_t p = EffectivePriority(priority);
    g_doorIsSet[p - 1] = false;
    g_doorPulseExpiresAtMs[p - 1] = 0;
}
// Called every tick: relinquish each pulse whose time has run out, at the
// priority that established it (cl. 12.26.16 / 12.26.17).
static void DoorPulseTick() {
    const uint64_t now = NowMilliseconds();
    for (uint8_t p = 1; p <= 16; ++p) {
        if (g_doorPulseExpiresAtMs[p - 1] != 0 && now >= g_doorPulseExpiresAtMs[p - 1]) {
            g_doorIsSet[p - 1] = false;
            g_doorPulseExpiresAtMs[p - 1] = 0;
            BACnetStack_UpdateValue(g_deviceInstance, OBJECT_TYPE_ACCESS_DOOR, 1, PROPERTY_IDENTIFIER_PRESENT_VALUE);
            printf("Access Door 1 (Cobalt): pulse @ priority %u expired - relinquished\n", p);
        }
    }
}
static bool ReadDoorPrioritySlot(uint32_t propertyIdentifier, bool useArrayIndex,
                                 uint32_t propertyArrayIndex, bool* slotIsSet, double* slotValue) {
    if (propertyIdentifier != PROPERTY_IDENTIFIER_PRIORITY_ARRAY || !useArrayIndex ||
        propertyArrayIndex < 1 || propertyArrayIndex > 16) {
        return false;
    }
    *slotIsSet = g_doorIsSet[propertyArrayIndex - 1];
    *slotValue = g_doorValue[propertyArrayIndex - 1];
    return true;
}

// Copper (Access Point 1)'s live state.
static uint32_t g_accessEventValue = ACCESS_EVENT_NONE;
static uint32_t g_authorizationMode = AUTHORIZATION_MODE_AUTHORIZE;

// Coral (Access Credential 1) / Cyan (Access Rights 1)'s writable Global_Identifier.
static uint32_t g_credentialGlobalIdentifier = 0;
static uint32_t g_rightsGlobalIdentifier = 0;
static uint32_t g_zoneGlobalIdentifier = 0;
static uint32_t g_userGlobalIdentifier = 0; // Access User 1 ("Denim")

// -----------------------------------------------------------------------------
// 2. Property Get callbacks: answer a client's ReadProperty
//    https://bacnetstack.com/documentation/using-the-stack/serving-property-values/
//
// The stack calls these when a client reads a property, one callback per data
// type. Return true (and fill *value) for an (object, property) pair you serve,
// and false for anything else.
//
// A false return is not always an error on the wire. The stack answers an error
// only for the few properties it will not invent (Present_Value,
// Number_Of_States, Relinquish_Default, Local_Date, Local_Time). For any other
// property it substitutes a default: Object_Name "Object <type>,<instance>",
// Units no-units, otherwise a zero value. Required Device properties such as
// Max_APDU_Length_Accepted are answered that way, so do not end a callback with
// an error. The last argument, errorCode, is read only when you return false:
// set it only where this device knows the read is wrong (here, only State_Text
// with an index past the end).
//
// Adding an object? Most callbacks match on type AND instance, so a new instance
// falls through them silently. TUTORIAL.md "Add a second instance of an object"
// lists every edit, and why the result must be read back and compared.
// -----------------------------------------------------------------------------

bool GetPropertyReal(const uint32_t deviceInstance, const uint16_t objectType,
                     const uint32_t objectInstance, const uint32_t propertyIdentifier,
                     float* value, const bool useArrayIndex,
                     const uint32_t propertyArrayIndex, uint32_t* errorCode) {
    (void)errorCode;
    (void)useArrayIndex;
    (void)propertyArrayIndex;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    if (objectType == OBJECT_TYPE_ANALOG_INPUT && objectInstance == ANALOG_INPUT_INSTANCE &&
        propertyIdentifier == PROPERTY_IDENTIFIER_PRESENT_VALUE) {
        *value = g_analogInput1Value;
        return true;
    }
    if (objectType == OBJECT_TYPE_ANALOG_INPUT && objectInstance == ANALOG_INPUT_INSTANCE &&
        propertyIdentifier == PROPERTY_IDENTIFIER_COV_INCREMENT) {
        *value = ANALOG_INPUT_COV_INCREMENT;
        return true;
    }
    return false;
}

bool GetPropertyEnumerated(const uint32_t deviceInstance, const uint16_t objectType,
                           const uint32_t objectInstance, const uint32_t propertyIdentifier,
                           uint32_t* value, const bool useArrayIndex,
                           const uint32_t propertyArrayIndex, uint32_t* errorCode) {
    (void)errorCode;
    (void)useArrayIndex;
    (void)propertyArrayIndex;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }

    // Reliability (required on every access object below, and on Schedule).
    if (propertyIdentifier == PROPERTY_IDENTIFIER_RELIABILITY &&
        (objectType == OBJECT_TYPE_ACCESS_DOOR || objectType == OBJECT_TYPE_ACCESS_POINT ||
         objectType == OBJECT_TYPE_ACCESS_ZONE || objectType == OBJECT_TYPE_ACCESS_CREDENTIAL ||
         objectType == OBJECT_TYPE_ACCESS_RIGHTS || objectType == OBJECT_TYPE_SCHEDULE)) {
        *value = RELIABILITY_NO_FAULT_DETECTED;
        return true;
    }

    if (objectType == OBJECT_TYPE_BINARY_INPUT && objectInstance == BINARY_INPUT_INSTANCE) {
        if (propertyIdentifier == PROPERTY_IDENTIFIER_PRESENT_VALUE) {
            *value = 1; // active
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_POLARITY) {
            *value = POLARITY_NORMAL;
            return true;
        }
    }
    if (propertyIdentifier == PROPERTY_IDENTIFIER_UNITS &&
        objectType == OBJECT_TYPE_ANALOG_INPUT && objectInstance == ANALOG_INPUT_INSTANCE) {
        *value = ENGINEERING_UNITS_DEGREES_CELSIUS;
        return true;
    }
    if (objectType == OBJECT_TYPE_NETWORK_PORT && objectInstance == NETWORK_PORT_INSTANCE &&
        propertyIdentifier == PROPERTY_IDENTIFIER_BACNET_IP_MODE) {
        *value = BACNET_IP_MODE_NORMAL;
        return true;
    }

    // -- Cobalt (Access Door 1) --------------------------------------------
    if (objectType == OBJECT_TYPE_ACCESS_DOOR && objectInstance == 1) {
        bool slotIsSet = false;
        double slotValue = 0.0;
        if (ReadDoorPrioritySlot(propertyIdentifier, useArrayIndex, propertyArrayIndex,
                                 &slotIsSet, &slotValue)) {
            if (!slotIsSet) {
                return false;
            }
            *value = (uint32_t)slotValue;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_RELINQUISH_DEFAULT) {
            *value = (uint32_t)g_doorRelinquishDefault;
            return true;
        }
        // Effective Present_Value when no priority slot is set (relinquished):
        // the stack normally resolves this itself from Priority_Array +
        // Relinquish_Default, but only once every slot has answered false via
        // the boolean getter above AND this Enumerated getter has been asked
        // directly. Mirror that here so Present_Value never reads
        // value-not-initialized.
        if (propertyIdentifier == PROPERTY_IDENTIFIER_DOOR_STATUS) {
            *value = DOOR_STATUS_CLOSED;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_LOCK_STATUS) {
            // Reflects whichever DoorValue is currently effective.
            bool anySet = false;
            double effective = g_doorRelinquishDefault;
            for (int i = 0; i < 16; ++i) {
                if (g_doorIsSet[i]) { effective = g_doorValue[i]; anySet = true; break; }
            }
            (void)anySet;
            *value = ((uint32_t)effective != DOOR_VALUE_LOCK) ? LOCK_STATUS_UNLOCKED : LOCK_STATUS_LOCKED;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_SECURED_STATUS) {
            bool anySet = false;
            double effective = g_doorRelinquishDefault;
            for (int i = 0; i < 16; ++i) {
                if (g_doorIsSet[i]) { effective = g_doorValue[i]; anySet = true; break; }
            }
            (void)anySet;
            *value = ((uint32_t)effective != DOOR_VALUE_LOCK) ? DOOR_SECURED_STATUS_UNSECURED : DOOR_SECURED_STATUS_SECURED;
            return true;
        }
    }

    // -- Copper (Access Point 1) - Access_Event / Authorization_Mode demo -----
    if (objectType == OBJECT_TYPE_ACCESS_POINT && objectInstance == 1) {
        if (propertyIdentifier == PROPERTY_IDENTIFIER_ACCESS_EVENT) {
            *value = g_accessEventValue;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_AUTHENTICATION_STATUS) {
            *value = AUTHENTICATION_STATUS_READY;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_AUTHORIZATION_MODE) {
            *value = g_authorizationMode;
            return true;
        }
    }

    // -- Ebony (Access Zone 1) ----------------------------------------------
    if (objectType == OBJECT_TYPE_ACCESS_ZONE && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_OCCUPANCY_STATE) {
        *value = OCCUPANCY_STATE_NORMAL;
        return true;
    }

    // -- Coral (Access Credential 1) -----------------------------------------
    if (objectType == OBJECT_TYPE_ACCESS_CREDENTIAL && objectInstance == 1) {
        if (propertyIdentifier == PROPERTY_IDENTIFIER_CREDENTIAL_STATUS) {
            *value = CREDENTIAL_STATUS_ACTIVE;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_REASON_FOR_DISABLE) {
            *value = 0; // BACnetAccessCredentialDisableReason::disabled(0) placeholder; not disabled.
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_CREDENTIAL_DISABLE) {
            *value = 0; // BACnetAccessCredentialDisable::none(0)
            return true;
        }
    }

    // -- Cyan (Access Rights 1) ----------------------------------------------
    // (Enable is Boolean - served by GetPropertyBool below, not here.)

    return false;
}

bool GetPropertyUnsignedInteger(const uint32_t deviceInstance, const uint16_t objectType,
                                const uint32_t objectInstance, const uint32_t propertyIdentifier,
                                uint32_t* value, const bool useArrayIndex,
                                const uint32_t propertyArrayIndex, uint32_t* errorCode) {
    (void)errorCode;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    if (objectType == OBJECT_TYPE_MULTI_STATE_INPUT && objectInstance == MULTI_STATE_INPUT_INSTANCE) {
        if (propertyIdentifier == PROPERTY_IDENTIFIER_PRESENT_VALUE) {
            *value = 1;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_NUMBER_OF_STATES) {
            *value = MULTI_STATE_INPUT_NUMBER_OF_STATES;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_STATE_TEXT && useArrayIndex && propertyArrayIndex == 0) {
            *value = MULTI_STATE_INPUT_NUMBER_OF_STATES;
            return true;
        }
    }
    if (objectType == OBJECT_TYPE_DEVICE && objectInstance == g_deviceInstance &&
        propertyIdentifier == PROPERTY_IDENTIFIER_VENDOR_IDENTIFIER) {
        *value = VENDOR_IDENTIFIER;
        return true;
    }
    // Flax (Credential Data Input 1) Supported_Formats is an ARRAY; its length
    // (array index 0) comes from here, its one element from
    // GetPropertyAuthenticationFactorFormat below. Without this the stack cannot
    // size the array and a read of the whole property answers unknown-property.
    if (objectType == OBJECT_TYPE_CREDENTIAL_DATA_INPUT && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_SUPPORTED_FORMATS && useArrayIndex && propertyArrayIndex == 0) {
        *value = 1;
        return true;
    }
    // (The stack answers the Network Port's APDU_Length itself.)
    if (objectType == OBJECT_TYPE_NETWORK_PORT && objectInstance == NETWORK_PORT_INSTANCE) {
        if (propertyIdentifier == PROPERTY_IDENTIFIER_REFERENCE_PORT) {
            *value = NETWORK_PORT_REFERENCE_PORT_NONE;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_BACNET_IP_UDP_PORT) {
            *value = g_bacnetIpUdpPort;
            return true;
        }
    }
    // Cobalt's required Door timing properties.
    if (objectType == OBJECT_TYPE_ACCESS_DOOR && objectInstance == 1) {
        if (propertyIdentifier == PROPERTY_IDENTIFIER_DOOR_PULSE_TIME) { *value = DOOR_PULSE_TIME_TENTHS; return true; }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_DOOR_EXTENDED_PULSE_TIME) { *value = DOOR_EXTENDED_PULSE_TIME_TENTHS; return true; }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_DOOR_OPEN_TOO_LONG_TIME) { *value = DOOR_OPEN_TOO_LONG_TIME_TENTHS; return true; }
    }
    // Copper's required Unsigned properties.
    if (objectType == OBJECT_TYPE_ACCESS_POINT && objectInstance == 1) {
        if (propertyIdentifier == PROPERTY_IDENTIFIER_ACCESS_EVENT_TAG) { *value = 0; return true; }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_ACTIVE_AUTHENTICATION_POLICY) { *value = 0; return true; }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_NUMBER_OF_AUTHENTICATION_POLICIES) { *value = 0; return true; }
    }
    // Coral's writable Global_Identifier, Cyan's writable Global_Identifier, and
    // Denim's (Access User 1) writable Global_Identifier.
    if ((objectType == OBJECT_TYPE_ACCESS_CREDENTIAL || objectType == OBJECT_TYPE_ACCESS_RIGHTS ||
         objectType == OBJECT_TYPE_ACCESS_ZONE || objectType == OBJECT_TYPE_ACCESS_USER) &&
        objectInstance == 1 && propertyIdentifier == PROPERTY_IDENTIFIER_GLOBAL_IDENTIFIER) {
        *value = (objectType == OBJECT_TYPE_ACCESS_CREDENTIAL) ? g_credentialGlobalIdentifier :
                 (objectType == OBJECT_TYPE_ACCESS_RIGHTS) ? g_rightsGlobalIdentifier :
                 (objectType == OBJECT_TYPE_ACCESS_ZONE) ? g_zoneGlobalIdentifier : g_userGlobalIdentifier;
        return true;
    }
    // Ivory (File 1) - File_Size is REQUIRED with no stack default (property-
    // profile-reference.md: "no default...value-not-initialized until a
    // callback or WriteProperty supplies one").
    if (objectType == OBJECT_TYPE_FILE && objectInstance == FILE_INSTANCE &&
        propertyIdentifier == PROPERTY_IDENTIFIER_FILE_SIZE) {
        *value = g_fileDataLength;
        return true;
    }
    return false;
}

// Boolean - Out_Of_Service on every object; Cyan's Enable.
static bool g_accessRightsEnabled = true;

bool GetPropertyBool(const uint32_t deviceInstance, const uint16_t objectType,
                     const uint32_t objectInstance, const uint32_t propertyIdentifier,
                     bool* value, const bool useArrayIndex,
                     const uint32_t propertyArrayIndex, uint32_t* errorCode) {
    (void)errorCode;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    if (objectType == OBJECT_TYPE_ACCESS_DOOR && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_PRIORITY_ARRAY &&
        useArrayIndex && propertyArrayIndex >= 1 && propertyArrayIndex <= 16) {
        *value = !g_doorIsSet[propertyArrayIndex - 1];
        return true;
    }
    if (propertyIdentifier == PROPERTY_IDENTIFIER_OUT_OF_SERVICE &&
        (objectType == OBJECT_TYPE_ANALOG_INPUT || objectType == OBJECT_TYPE_BINARY_INPUT ||
         objectType == OBJECT_TYPE_MULTI_STATE_INPUT || objectType == OBJECT_TYPE_NETWORK_PORT ||
         objectType == OBJECT_TYPE_ACCESS_DOOR || objectType == OBJECT_TYPE_ACCESS_POINT ||
         objectType == OBJECT_TYPE_ACCESS_ZONE || objectType == OBJECT_TYPE_SCHEDULE)) {
        *value = false;
        return true;
    }
    if (objectType == OBJECT_TYPE_ACCESS_RIGHTS && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_ENABLE) {
        *value = g_accessRightsEnabled;
        return true;
    }
    // Cream (Calendar 1) - Present_Value (required, no stack default): true
    // when today matches an entry in Date_List. Cream is added as a generic
    // object, not with the stack's Calendar engine (TODO.md #3), so its
    // Date_List is empty and this reports false rather than invent a match.
    if (objectType == OBJECT_TYPE_CALENDAR && objectInstance == CALENDAR_INSTANCE &&
        propertyIdentifier == PROPERTY_IDENTIFIER_PRESENT_VALUE) {
        *value = false;
        return true;
    }
    // Ivory (File 1) - Archive (writable, DM-BR-B configuration-file marker)
    // and Read_Only are both REQUIRED with no stack default.
    if (objectType == OBJECT_TYPE_FILE && objectInstance == FILE_INSTANCE) {
        if (propertyIdentifier == PROPERTY_IDENTIFIER_ARCHIVE) {
            *value = g_fileArchive;
            return true;
        }
        if (propertyIdentifier == PROPERTY_IDENTIFIER_READ_ONLY) {
            *value = false; // this example's File is writable (AddFileObject isWritable=true)
            return true;
        }
    }
    return false;
}

bool GetPropertyOctetString(const uint32_t deviceInstance, const uint16_t objectType,
                            const uint32_t objectInstance, const uint32_t propertyIdentifier,
                            uint8_t* value, uint32_t* valueElementCount,
                            const uint32_t maxElementCount, const bool useArrayIndex,
                            const uint32_t propertyArrayIndex, uint32_t* errorCode) {
    (void)useArrayIndex;
    (void)errorCode;
    (void)propertyArrayIndex;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    if (objectType == OBJECT_TYPE_CREDENTIAL_DATA_INPUT && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_PRESENT_VALUE) {
        static const uint8_t demoBadgeId[4] = { 0x01, 0x02, 0x03, 0x04 };
        if (maxElementCount < sizeof(demoBadgeId)) {
            return false;
        }
        memcpy(value, demoBadgeId, sizeof(demoBadgeId));
        *valueElementCount = sizeof(demoBadgeId);
        return true;
    }
    if (objectType != OBJECT_TYPE_NETWORK_PORT || objectInstance != NETWORK_PORT_INSTANCE ||
        maxElementCount < 4) {
        return false;
    }
    const uint8_t* source = NULL;
    switch (propertyIdentifier) {
        case PROPERTY_IDENTIFIER_IP_ADDRESS:         source = g_ipAddress; break;
        case PROPERTY_IDENTIFIER_IP_SUBNET_MASK:     source = g_ipSubnetMask; break;
        case PROPERTY_IDENTIFIER_IP_DEFAULT_GATEWAY: source = g_ipDefaultGateway; break;
        default: return false;
    }
    memcpy(value, source, 4);
    *valueElementCount = 4;
    return true;
}

static bool ReturnCharacterString(const char* text, char* value, uint32_t* valueElementCount,
                                  const uint32_t maxElementCount, uint8_t* encodingType) {
    uint32_t length = (uint32_t)strlen(text);
    // The stack holds at most maxElementCount - 1 octets: a string that fills the
    // whole buffer is refused, so cut it one octet shorter.
    if (maxElementCount > 0 && length >= maxElementCount) {
        length = maxElementCount - 1;
    }
    memcpy(value, text, length);
    *valueElementCount = length;
    *encodingType = CHARACTER_STRING_ENCODING_UTF8;
    return true;
}

bool GetPropertyCharString(const uint32_t deviceInstance, const uint16_t objectType,
                           const uint32_t objectInstance, const uint32_t propertyIdentifier,
                           char* value, uint32_t* valueElementCount,
                           const uint32_t maxElementCount, uint8_t* encodingType,
                           const bool useArrayIndex, const uint32_t propertyArrayIndex,
                           uint32_t* errorCode) {
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    if (objectType == OBJECT_TYPE_MULTI_STATE_INPUT && objectInstance == MULTI_STATE_INPUT_INSTANCE &&
        propertyIdentifier == PROPERTY_IDENTIFIER_STATE_TEXT && useArrayIndex) {
        static const char* const stateText[] = { "On", "Off", "Auto" };
        if (propertyArrayIndex >= 1 && propertyArrayIndex <= MULTI_STATE_INPUT_NUMBER_OF_STATES) {
            return ReturnCharacterString(stateText[propertyArrayIndex - 1], value, valueElementCount,
                                         maxElementCount, encodingType);
        }
        *errorCode = ERROR_CODE_INVALID_ARRAY_INDEX;
        return false;
    }
    if (propertyIdentifier == PROPERTY_IDENTIFIER_OBJECT_NAME) {
        if (objectType == OBJECT_TYPE_DEVICE && objectInstance == g_deviceInstance) {
            return ReturnCharacterString(g_deviceName, value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_ANALOG_INPUT && objectInstance == ANALOG_INPUT_INSTANCE) {
            return ReturnCharacterString("Bronze", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_BINARY_INPUT && objectInstance == BINARY_INPUT_INSTANCE) {
            return ReturnCharacterString("Emerald", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_MULTI_STATE_INPUT && objectInstance == MULTI_STATE_INPUT_INSTANCE) {
            return ReturnCharacterString("Hot Pink", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_NETWORK_PORT && objectInstance == NETWORK_PORT_INSTANCE) {
            return ReturnCharacterString("Vermilion", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_ACCESS_DOOR && objectInstance == 1) {
            return ReturnCharacterString("Cobalt", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_CREDENTIAL_DATA_INPUT && objectInstance == 1) {
            return ReturnCharacterString("Flax", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_ACCESS_POINT && objectInstance == 1) {
            return ReturnCharacterString("Copper", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_ACCESS_ZONE && objectInstance == 1) {
            return ReturnCharacterString("Ebony", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_ACCESS_CREDENTIAL && objectInstance == 1) {
            return ReturnCharacterString("Coral", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_ACCESS_RIGHTS && objectInstance == 1) {
            return ReturnCharacterString("Cyan", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_ACCESS_USER && objectInstance == 1) {
            return ReturnCharacterString("Denim", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_EVENT_LOG && objectInstance == EVENT_LOG_INSTANCE) {
            return ReturnCharacterString("Beige", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_SCHEDULE && objectInstance == SCHEDULE_INSTANCE) {
            return ReturnCharacterString("Saffron", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_CALENDAR && objectInstance == CALENDAR_INSTANCE) {
            return ReturnCharacterString("Cream", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_FILE && objectInstance == FILE_INSTANCE) {
            return ReturnCharacterString("Ivory", value, valueElementCount, maxElementCount, encodingType);
        }
        if (objectType == OBJECT_TYPE_NOTIFICATION_CLASS && objectInstance == NOTIFICATION_CLASS_INSTANCE) {
            return ReturnCharacterString("Crimson", value, valueElementCount, maxElementCount, encodingType);
        }
    }
    // Ivory (File 1) - File_Type is REQUIRED with no stack default.
    if (objectType == OBJECT_TYPE_FILE && objectInstance == FILE_INSTANCE &&
        propertyIdentifier == PROPERTY_IDENTIFIER_FILE_TYPE) {
        return ReturnCharacterString("application/octet-stream", value, valueElementCount,
                                     maxElementCount, encodingType);
    }
    if (objectType == OBJECT_TYPE_DEVICE && objectInstance == g_deviceInstance) {
        switch (propertyIdentifier) {
            case PROPERTY_IDENTIFIER_DESCRIPTION:
                return ReturnCharacterString(DEVICE_DESCRIPTION, value, valueElementCount, maxElementCount, encodingType);
            case PROPERTY_IDENTIFIER_VENDOR_NAME:
                return ReturnCharacterString(VENDOR_NAME, value, valueElementCount, maxElementCount, encodingType);
            case PROPERTY_IDENTIFIER_MODEL_NAME:
                return ReturnCharacterString(MODEL_NAME, value, valueElementCount, maxElementCount, encodingType);
            case PROPERTY_IDENTIFIER_FIRMWARE_REVISION:
                return ReturnCharacterString(g_firmwareRevision.c_str(), value, valueElementCount, maxElementCount, encodingType);
            case PROPERTY_IDENTIFIER_APPLICATION_SOFTWARE_VERSION:
                return ReturnCharacterString(APP_VERSION, value, valueElementCount, maxElementCount, encodingType);
            default:
                break;
        }
    }
    return false;
}

// --- Flax (Credential Data Input 1): its Supported_Formats and Update_Time ---
// A Credential Data Input's Present_Value is a BACnetAuthenticationFactor (the
// badge it last read); Supported_Formats lists the BACnetAuthenticationFactorFormat
// values it can read; Update_Time is when Present_Value last changed.
static uint32_t g_cdiUpdateTimeSeconds = 0; // time of day in seconds; seeded at start-up (see main())

// The one format Supported_Formats lists. BACnetAuthenticationFactorType (clause 21):
// undefined (0), error (1), custom (2), simple-number16 (3), simple-number32 (4), ...
// wiegand26 (8). The demo badge is four octets (01 02 03 04), a simple-number32.
static const uint32_t AUTHENTICATION_FACTOR_TYPE_SIMPLE_NUMBER32 = 4;

// Flax's Present_Value (AuthenticationFactor) itself is served by
// GetPropertyOctetString above (see the comment there for why), not here -
// only Supported_Formats needs its own typed callback.
bool GetPropertyAuthenticationFactorFormat(const uint32_t deviceInstance, const uint16_t objectType,
                                           const uint32_t objectInstance, const uint32_t propertyIdentifier,
                                           uint32_t* formatType, bool* useVendorId, uint32_t* vendorId,
                                           bool* useVendorFormat, uint32_t* vendorFormat,
                                           const bool useArrayIndex, const uint32_t propertyArrayIndex,
                                           uint32_t* errorCode) {
    (void)errorCode;
    if (deviceInstance != g_deviceInstance || objectType != OBJECT_TYPE_CREDENTIAL_DATA_INPUT ||
        objectInstance != 1 || propertyIdentifier != PROPERTY_IDENTIFIER_SUPPORTED_FORMATS) {
        return false;
    }
    if (!useArrayIndex || propertyArrayIndex != 1) {
        return false; // the length (index 0) is GetPropertyUnsignedInteger's; there is one element
    }
    *formatType = AUTHENTICATION_FACTOR_TYPE_SIMPLE_NUMBER32; // the demo badge bytes in GetPropertyOctetString above
    *useVendorId = false;
    *vendorId = 0;
    *useVendorFormat = false;
    *vendorFormat = 0;
    return true;
}

// The Device's Local_Date / Local_Time. The stack lists both in the Device's
// Property_List because this device executes TimeSynchronization and
// UTCTimeSynchronization (Table 12-13 footnotes 3 and 4), and its Schedule
// engine reads them, so they have to be answered here.
//
// They are this device's local clock: the host's wall clock plus
// common/'s clock offset, the correction the last TimeSynchronization or
// UTCTimeSynchronization applied (SetSystemTime below), so a time sync moves
// Local_Date / Local_Time and with them Schedule 1. A real device would set its
// RTC instead of keeping an offset.

static bool GetCurrentLocalTm(struct tm* out) {
    const time_t nowSeconds = CASExampleHelper::GetDeviceTime();
#if defined(_WIN32)
    return localtime_s(out, &nowSeconds) == 0;
#else
    return localtime_r(&nowSeconds, out) != NULL;
#endif
}

bool GetPropertyTime(const uint32_t deviceInstance, const uint16_t objectType,
                     const uint32_t objectInstance, const uint32_t propertyIdentifier,
                     uint8_t* hour, uint8_t* minute, uint8_t* second, uint8_t* hundredthSecond,
                     const bool useArrayIndex, const uint32_t propertyArrayIndex, uint32_t* errorCode) {
    (void)useArrayIndex;
    (void)propertyArrayIndex;
    (void)errorCode;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    if (objectType == OBJECT_TYPE_CREDENTIAL_DATA_INPUT && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_UPDATE_TIME) {
        const uint32_t s = g_cdiUpdateTimeSeconds;
        *hour = (uint8_t)((s / 3600) % 24);
        *minute = (uint8_t)((s / 60) % 60);
        *second = (uint8_t)(s % 60);
        *hundredthSecond = 0;
        return true;
    }
    // Ivory (File 1) - Modification_Date's Time half. Fixed at a nominal
    // start-up value; a real device would stamp this on every WriteFile.
    if (objectType == OBJECT_TYPE_FILE && objectInstance == FILE_INSTANCE &&
        propertyIdentifier == PROPERTY_IDENTIFIER_MODIFICATION_DATE) {
        *hour = 0; *minute = 0; *second = 0; *hundredthSecond = 0;
        return true;
    }
    if (objectType == OBJECT_TYPE_DEVICE && objectInstance == g_deviceInstance &&
        propertyIdentifier == PROPERTY_IDENTIFIER_LOCAL_TIME) {
        struct tm nowTm;
        if (!GetCurrentLocalTm(&nowTm)) {
            return false;
        }
        *hour = (uint8_t)nowTm.tm_hour;
        *minute = (uint8_t)nowTm.tm_min;
        *second = (uint8_t)nowTm.tm_sec;
        *hundredthSecond = 0;
        return true;
    }
    return false;
}

bool GetPropertyDate(const uint32_t deviceInstance, const uint16_t objectType,
                     const uint32_t objectInstance, const uint32_t propertyIdentifier,
                     uint8_t* yearMinus1900, uint8_t* month, uint8_t* day, uint8_t* weekday,
                     const bool useArrayIndex, const uint32_t propertyArrayIndex, uint32_t* errorCode) {
    (void)useArrayIndex;
    (void)propertyArrayIndex;
    (void)errorCode;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    if (objectType == OBJECT_TYPE_CREDENTIAL_DATA_INPUT && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_UPDATE_TIME) {
        // Update_Time's Date half: this demo tracks only elapsed seconds since
        // start-up (see g_cdiUpdateTimeSeconds), so the date is fixed at
        // start-up - a real device would read its RTC here, as SetSystemTime
        // below would set it.
        *yearMinus1900 = 126; // 2026
        *month = 1;
        *day = 1;
        *weekday = 4; // Thursday
        return true;
    }
    if (objectType == OBJECT_TYPE_FILE && objectInstance == FILE_INSTANCE &&
        propertyIdentifier == PROPERTY_IDENTIFIER_MODIFICATION_DATE) {
        *yearMinus1900 = 126; *month = 1; *day = 1; *weekday = 4;
        return true;
    }
    if (objectType == OBJECT_TYPE_DEVICE && objectInstance == g_deviceInstance &&
        propertyIdentifier == PROPERTY_IDENTIFIER_LOCAL_DATE) {
        struct tm nowTm;
        if (!GetCurrentLocalTm(&nowTm)) {
            return false;
        }
        *yearMinus1900 = (uint8_t)nowTm.tm_year;
        *month = (uint8_t)(nowTm.tm_mon + 1);
        *day = (uint8_t)nowTm.tm_mday;
        // struct tm's tm_wday is 0=Sunday..6=Saturday; BACnet's BACnetWeekday
        // is 1=Monday..7=Sunday (ANSI/ASHRAE 135 Clause 21).
        *weekday = (uint8_t)(((nowTm.tm_wday + 6) % 7) + 1);
        return true;
    }
    return false;
}

// -----------------------------------------------------------------------------
// 3. Property Set callbacks: accept a client's WriteProperty (DS-WP-B)
//
// The stack calls these for a WriteProperty to a property this example made
// writable (BACnetStack_SetPropertyWritable in main()). Return true to accept;
// return false with *errorCode set to refuse the value.
// -----------------------------------------------------------------------------

bool SetPropertyEnumerated(const uint32_t deviceInstance, const uint16_t objectType,
                           const uint32_t objectInstance, const uint32_t propertyIdentifier,
                           const uint32_t value, const bool useArrayIndex,
                           const uint32_t propertyArrayIndex, const uint8_t priority,
                           uint32_t* errorCode) {
    (void)useArrayIndex;
    (void)propertyArrayIndex;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    // Cobalt (Access Door 1): WriteProperty(Present_Value, DoorValue, priority) -
    // the door command.
    if (objectType == OBJECT_TYPE_ACCESS_DOOR && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_PRESENT_VALUE) {
        // BACnetDoorValue: lock (0), unlock (1), pulse-unlock (2), extended-pulse-unlock (3).
        if (value > DOOR_VALUE_EXTENDED_PULSE_UNLOCK) {
            *errorCode = ERROR_CODE_VALUE_OUT_OF_RANGE;
            return false;
        }
        static const char* const doorValueNames[] = { "lock(0)", "unlock(1)", "pulse-unlock(2)", "extended-pulse-unlock(3)" };
        printf("WriteProperty: Access Door 1 (Cobalt) <- %s @ priority %u\n", doorValueNames[value], EffectivePriority(priority));
        CommandDoorWrite(priority, (double)value);
        return true;
    }
    // Copper (Access Point 1): WriteProperty(Access_Event, ...) simulates a
    // credential read at the door. It changes the property only: no event
    // notification of any kind follows (stack #2044 - see the file header).
    if (objectType == OBJECT_TYPE_ACCESS_POINT && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_ACCESS_EVENT) {
        g_accessEventValue = value;
        BACnetStack_UpdateValue(g_deviceInstance, OBJECT_TYPE_ACCESS_POINT, 1,
                                PROPERTY_IDENTIFIER_ACCESS_EVENT);
        printf("WriteProperty: Access Point 1 (Copper) Access_Event <- %u %s\n", value,
               value == ACCESS_EVENT_GRANTED ? "(granted)" :
               value == ACCESS_EVENT_DENIED_UNKNOWN_CREDENTIAL ? "(denied - unknown credential)" : "");
        return true;
    }
    // Copper: WriteProperty(Authorization_Mode, ...) - e.g. force denyAll for
    // lockdown. Stored only: no access decision reads it.
    if (objectType == OBJECT_TYPE_ACCESS_POINT && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_AUTHORIZATION_MODE) {
        if (value != AUTHORIZATION_MODE_AUTHORIZE && value != AUTHORIZATION_MODE_DENY_ALL) {
            *errorCode = ERROR_CODE_VALUE_OUT_OF_RANGE;
            return false;
        }
        g_authorizationMode = value;
        printf("WriteProperty: Access Point 1 (Copper) Authorization_Mode <- %u\n", value);
        return true;
    }
    return false;
}

bool SetPropertyUnsignedInteger(const uint32_t deviceInstance, const uint16_t objectType,
                                const uint32_t objectInstance, const uint32_t propertyIdentifier,
                                const uint32_t value, const bool useArrayIndex,
                                const uint32_t propertyArrayIndex, const uint8_t priority,
                                uint32_t* errorCode) {
    (void)useArrayIndex;
    (void)propertyArrayIndex;
    (void)priority;
    (void)errorCode;
    if (deviceInstance != g_deviceInstance || propertyIdentifier != PROPERTY_IDENTIFIER_GLOBAL_IDENTIFIER) {
        return false;
    }
    if (objectType == OBJECT_TYPE_ACCESS_CREDENTIAL && objectInstance == 1) {
        g_credentialGlobalIdentifier = value;
        printf("WriteProperty: Access Credential 1 (Coral) Global_Identifier <- %u\n", value);
        return true;
    }
    if (objectType == OBJECT_TYPE_ACCESS_RIGHTS && objectInstance == 1) {
        g_rightsGlobalIdentifier = value;
        printf("WriteProperty: Access Rights 1 (Cyan) Global_Identifier <- %u\n", value);
        return true;
    }
    if (objectType == OBJECT_TYPE_ACCESS_ZONE && objectInstance == 1) {
        g_zoneGlobalIdentifier = value;
        printf("WriteProperty: Access Zone 1 (Ebony) Global_Identifier <- %u\n", value);
        return true;
    }
    if (objectType == OBJECT_TYPE_ACCESS_USER && objectInstance == 1) {
        g_userGlobalIdentifier = value;
        printf("WriteProperty: Access User 1 (Denim) Global_Identifier <- %u\n", value);
        return true;
    }
    return false;
}

// Ivory (File 1)'s Archive (135-2024 cl. 12.12.4, writable) - the operator
// marks a file as archived; this example just stores the flag.
bool SetPropertyBool(const uint32_t deviceInstance, const uint16_t objectType,
                     const uint32_t objectInstance, const uint32_t propertyIdentifier,
                     const bool value, const bool useArrayIndex,
                     const uint32_t propertyArrayIndex, const uint8_t priority,
                     uint32_t* errorCode) {
    (void)useArrayIndex;
    (void)propertyArrayIndex;
    (void)priority;
    (void)errorCode;
    if (deviceInstance != g_deviceInstance || objectType != OBJECT_TYPE_FILE ||
        objectInstance != FILE_INSTANCE || propertyIdentifier != PROPERTY_IDENTIFIER_ARCHIVE) {
        return false;
    }
    g_fileArchive = value;
    printf("WriteProperty: File 1 (Ivory) Archive <- %s\n", value ? "true" : "false");
    return true;
}

bool SetPropertyNull(const uint32_t deviceInstance, const uint16_t objectType,
                     const uint32_t objectInstance, const uint32_t propertyIdentifier,
                     const bool useArrayIndex, const uint32_t propertyArrayIndex,
                     const uint8_t priority, uint32_t* errorCode) {
    (void)useArrayIndex;
    (void)propertyArrayIndex;
    (void)errorCode;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    if (objectType == OBJECT_TYPE_ACCESS_DOOR && objectInstance == 1 &&
        propertyIdentifier == PROPERTY_IDENTIFIER_PRESENT_VALUE) {
        CommandDoorRelinquish(priority);
        printf("WriteProperty: relinquished Access Door 1 (Cobalt) @ priority %u\n", EffectivePriority(priority));
        return true;
    }
    return false;
}

// -----------------------------------------------------------------------------
// 4. DeviceCommunicationControl and ReinitializeDevice: password-checked device
//    management (DM-DCC-B, DM-RD-B)
//    https://bacnetstack.com/documentation/using-the-stack/device-communication-control/
//    https://bacnetstack.com/documentation/using-the-stack/reinitialize-device/
//
// A management station sends DeviceCommunicationControl to tell a device to stop
// or resume initiating messages - useful to quiet a noisy device during
// commissioning - and ReinitializeDevice to restart it. The CAS BACnet Stack runs
// the enable/disable state machine (and the optional re-enable timer) and the
// restart exchange; these callbacks check the optional password and tell the
// application what was asked.
//
// Return true to accept. On a false return, set *errorCode to the error you
// mean, on every path. If you leave it unset, DeviceCommunicationControl answers
// SECURITY / password-failure (the stack presets that code) and
// ReinitializeDevice answers SERVICES / service-request-denied.
// DeviceCommunicationControl sends optional-functionality-not-supported and
// service-request-denied as SERVICES errors, and any other code as SECURITY /
// password-failure.
// -----------------------------------------------------------------------------

bool DeviceCommunicationControl(const uint32_t deviceInstance, const uint8_t enableDisable,
                                const char* password, const uint8_t passwordLength,
                                const bool useTimeDuration, const uint16_t timeDuration,
                                uint32_t* errorCode) {
    if (deviceInstance != g_deviceInstance) {
        *errorCode = ERROR_CODE_OPTIONAL_FUNCTIONALITY_NOT_SUPPORTED;
        return false;
    }
    // The password crosses the wire in plaintext: a guard against accidents, not a security boundary.
    if (!CASExampleHelper::PasswordMatches(password, passwordLength, g_dccPassword)) {
        printf("DeviceCommunicationControl: REJECTED (password failure)\n");
        *errorCode = ERROR_CODE_PASSWORD_FAILURE;
        return false;
    }
    const char* action = (enableDisable == DCC_ENABLE) ? "enable (resume communication)" :
                         (enableDisable == DCC_DISABLE) ? "disable (1) - DEPRECATED, the stack will reject this" :
                         (enableDisable == DCC_DISABLE_INITIATION) ? "disable-initiation (keep responding)" : "unknown";
    if (useTimeDuration) {
        printf("DeviceCommunicationControl: %s for %u minute(s)\n", action, timeDuration);
    } else {
        printf("DeviceCommunicationControl: %s (indefinitely)\n", action);
    }
    return true;
}

// ReinitializeDevice (DM-RD-B) - ALSO the DM-BR-B backup/restore state machine
// entry point. reinitializedState: 0=COLDSTART, 1=WARMSTART, 2=STARTBACKUP,
// 3=ENDBACKUP, 4=STARTRESTORE, 5=ENDRESTORE, 6=ABORTRESTORE. The stack itself
// drives the backup/restore sequence (calling the four Prepare/Complete
// callbacks in section 7 and moving Backup_And_Restore_State) once this
// callback ACCEPTS the request; accepting only means "password OK, proceed" -
// it does not do the backup/restore work itself. A device without DM-BR-B
// refuses 2-6 with optional-functionality-not-supported.
//
// COLDSTART / WARMSTART: never restart inside this callback - the SimpleACK
// has not been sent yet. RequestRestart() arms the restart and the main loop
// performs it about a second later.
bool ReinitializeDevice(const uint32_t deviceInstance, const uint32_t reinitializedState,
                        const char* password, const uint32_t passwordLength,
                        uint32_t* errorCode) {
    if (deviceInstance != g_deviceInstance) {
        *errorCode = ERROR_CODE_OPTIONAL_FUNCTIONALITY_NOT_SUPPORTED;
        return false;
    }
    // The password crosses the wire in plaintext: a guard against accidents, not a security boundary.
    if (!CASExampleHelper::PasswordMatches(password, passwordLength, g_dccPassword)) {
        printf("ReinitializeDevice: REJECTED (password failure)\n");
        *errorCode = ERROR_CODE_PASSWORD_FAILURE;
        return false;
    }
    if (reinitializedState == REINITIALIZE_STATE_COLDSTART) {
        printf("ReinitializeDevice: COLDSTART accepted (restarting in %u ms)\n",
               (unsigned)CASExampleHelper::RESTART_DELAY_MS);
        CASExampleHelper::RequestRestart(CASExampleHelper::RestartKind::Cold, CASExampleHelper::RESTART_DELAY_MS);
        return true;
    }
    if (reinitializedState == REINITIALIZE_STATE_WARMSTART) {
        printf("ReinitializeDevice: WARMSTART accepted (re-initializing in %u ms)\n",
               (unsigned)CASExampleHelper::RESTART_DELAY_MS);
        CASExampleHelper::RequestRestart(CASExampleHelper::RestartKind::Warm, CASExampleHelper::RESTART_DELAY_MS);
        return true;
    }
    if (reinitializedState == REINITIALIZE_STATE_STARTBACKUP || reinitializedState == REINITIALIZE_STATE_ENDBACKUP ||
        reinitializedState == REINITIALIZE_STATE_STARTRESTORE || reinitializedState == REINITIALIZE_STATE_ENDRESTORE ||
        reinitializedState == REINITIALIZE_STATE_ABORTRESTORE) {
        printf("ReinitializeDevice: backup/restore state %u accepted (DM-BR-B)\n", reinitializedState);
        return true; // the stack's own backup/restore engine takes it from here
    }
    printf("ReinitializeDevice: state %u not supported\n", reinitializedState);
    *errorCode = ERROR_CODE_OPTIONAL_FUNCTIONALITY_NOT_SUPPORTED;
    return false;
}

// -----------------------------------------------------------------------------
// 5. The device clock: time synchronisation (DM-TS-B, DM-UTC-B)
//    https://bacnetstack.com/documentation/platforms/time/
// -----------------------------------------------------------------------------

// SetSystemTime (DM-TS-B and DM-UTC-B). The stack executes both
// TimeSynchronization and UTCTimeSynchronization and, after converting UTC to
// local time for the UTC variant, calls this one callback so the application can
// set its clock. This example sets its device clock (common/'s SetClockOffsetSeconds):
// Local_Date / Local_Time, and with them Schedule 1, follow the synchronised time
// from the next read or tick.
bool SetSystemTime(const uint32_t deviceInstance, const uint8_t year, const uint8_t month,
                   const uint8_t day, const uint8_t weekday, const uint8_t hour,
                   const uint8_t minute, const uint8_t second, const uint8_t hundrethSeconds) {
    (void)weekday;
    (void)hundrethSeconds;
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    // A time sync names one specific moment; a wildcard (255) field cannot set a clock.
    const uint8_t UNSPECIFIED = 255;
    if (year == UNSPECIFIED || month == UNSPECIFIED || day == UNSPECIFIED ||
        hour == UNSPECIFIED || minute == UNSPECIFIED || second == UNSPECIFIED) {
        printf("SetSystemTime: ignored - the date or time has an unspecified field\n");
        return false;
    }
    // BACnet dates count years from 1900 (year value 0 == 1900), as struct tm does.
    struct tm requestedTm;
    memset(&requestedTm, 0, sizeof(requestedTm));
    requestedTm.tm_year = year;
    requestedTm.tm_mon = month - 1;
    requestedTm.tm_mday = day;
    requestedTm.tm_hour = hour;
    requestedTm.tm_min = minute;
    requestedTm.tm_sec = second;
    requestedTm.tm_isdst = -1; // let the C library decide whether DST applies
    const time_t requestedTime = mktime(&requestedTm);
    if (requestedTime == (time_t)-1) {
        printf("SetSystemTime: ignored - %04u-%02u-%02u %02u:%02u:%02u is not a valid local time\n",
               1900u + year, month, day, hour, minute, second);
        return false;
    }
    CASExampleHelper::SetClockOffsetSeconds((int64_t)(requestedTime - time(NULL)));
    printf("SetSystemTime: %04u-%02u-%02u %02u:%02u:%02u (device clock is now %lld s from the host clock)\n",
           1900u + year, month, day, hour, minute, second, (long long)CASExampleHelper::GetClockOffsetSeconds());
    return true;
}

// -----------------------------------------------------------------------------
// 6. AcknowledgeAlarm: an operator acknowledges an alarm (AE-ACK-B)
//    https://bacnetstack.com/documentation/using-the-stack/cov-alarms-trends/
//
// The stack checks an AcknowledgeAlarm against the alarm it sent and calls this
// callback first; return false (with *errorCode) to refuse it. Copper is the only
// object with alarms enabled. No access event is generated yet (stack #2044), so
// there is nothing to acknowledge in practice; the callback is here for when
// there is.
// -----------------------------------------------------------------------------
bool AcknowledgeAlarm(const uint32_t deviceInstance, const uint32_t /*acknowledgingProcessIdentifier*/,
                      const uint16_t eventObjectType, const uint32_t eventObjectInstance,
                      const uint16_t /*eventStateAcknowledged*/, const uint8_t /*eventTimeStampYear*/,
                      const uint8_t /*eventTimeStampMonth*/, const uint8_t /*eventTimeStampDay*/,
                      const uint8_t /*eventTimeStampWeekday*/, const uint8_t /*eventTimeStampHour*/,
                      const uint8_t /*eventTimeStampMinute*/, const uint8_t /*eventTimeStampSecond*/,
                      const uint8_t /*eventTimeStampHundrethSecond*/, const char* /*acknowledgementSource*/,
                      const uint32_t /*acknowledgementSourceLength*/, const uint8_t /*acknowledgementSourceEncoding*/,
                      const bool /*timeOfAcknowledgementIsTime*/, const bool /*timeOfAcknowledgementIsSequenceNumber*/,
                      const bool /*timeOfAcknowledgementIsDateTime*/, const uint8_t /*timeOfAcknowledgementYear*/,
                      const uint8_t /*timeOfAcknowledgementMonth*/, const uint8_t /*timeOfAcknowledgementDay*/,
                      const uint8_t /*timeOfAcknowledgementWeekday*/, const uint8_t /*timeOfAcknowledgementHour*/,
                      const uint8_t /*timeOfAcknowledgementMinute*/, const uint8_t /*timeOfAcknowledgementSecond*/,
                      const uint8_t /*timeOfAcknowledgementHundrethSecond*/,
                      const uint16_t /*timeOfAcknowledgementSequenceNumber*/, uint32_t* errorCode) {
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    const bool isCopper = (eventObjectType == OBJECT_TYPE_ACCESS_POINT && eventObjectInstance == 1);
    if (!isCopper) {
        printf("AcknowledgeAlarm: rejected for object (type %u, instance %u) - no such alarm\n",
               eventObjectType, eventObjectInstance);
        *errorCode = ERROR_CODE_VALUE_OUT_OF_RANGE;
        return false;
    }
    printf("AcknowledgeAlarm: Access Point 1 (Copper) Access_Event acknowledged\n");
    return true;
}

// -----------------------------------------------------------------------------
// 7. Backup and restore: File 1 holds the payload (DM-BR-B)
//
// File I/O (AtomicReadFile / AtomicWriteFile) plus the four backup/restore
// lifecycle callbacks. File 1 (Ivory) is a small in-memory STREAM-access file.
// -----------------------------------------------------------------------------
bool ReadFile(const uint32_t deviceInstance, const uint32_t fileInstance, const uint32_t fileStart,
             const uint32_t requestedCount, uint8_t* fileData, uint32_t* fileDataLength,
             const uint32_t maxFileDataLength, bool* endOfFile, uint32_t* errorCode) {
    (void)errorCode;
    if (deviceInstance != g_deviceInstance || fileInstance != FILE_INSTANCE) {
        return false;
    }
    if (fileStart >= g_fileDataLength) {
        *fileDataLength = 0;
        *endOfFile = true;
        return true;
    }
    uint32_t available = g_fileDataLength - fileStart;
    uint32_t toCopy = available;
    if (toCopy > requestedCount) toCopy = requestedCount;
    if (toCopy > maxFileDataLength) toCopy = maxFileDataLength;
    memcpy(fileData, g_fileData + fileStart, toCopy);
    *fileDataLength = toCopy;
    *endOfFile = (fileStart + toCopy >= g_fileDataLength);
    return true;
}

bool WriteFile(const uint32_t deviceInstance, const uint32_t fileInstance, const int32_t fileStart,
              const uint8_t* fileData, const uint32_t fileDataLength, int32_t* ackFileStart,
              uint32_t* errorCode) {
    (void)errorCode;
    if (deviceInstance != g_deviceInstance || fileInstance != FILE_INSTANCE) {
        return false;
    }
    uint32_t start = (fileStart == -1) ? g_fileDataLength : (uint32_t)fileStart;
    if (start + fileDataLength > FILE_MAX_SIZE) {
        return false; // fileFull
    }
    memcpy(g_fileData + start, fileData, fileDataLength);
    if (start + fileDataLength > g_fileDataLength) {
        g_fileDataLength = start + fileDataLength;
    }
    *ackFileStart = (int32_t)start;
    printf("WriteFile: Ivory <- %u byte(s) at offset %d\n", fileDataLength, (int)start);
    return true;
}

bool PrepareBackup(const uint32_t deviceInstance) {
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    printf("PrepareBackup: staging Ivory's %u byte(s) for AtomicReadFile\n", g_fileDataLength);
    return true; // the demo payload (g_fileData) is already live; nothing more to stage
}
bool CompleteBackup(const uint32_t deviceInstance) {
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    printf("CompleteBackup: backup session ended\n");
    return true;
}
bool PrepareRestore(const uint32_t deviceInstance) {
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    printf("PrepareRestore: ready to accept AtomicWriteFile into Ivory\n");
    return true;
}
bool CompleteRestore(const uint32_t deviceInstance, const bool wasAborted) {
    if (deviceInstance != g_deviceInstance) {
        return false;
    }
    printf("CompleteRestore: restore session ended (wasAborted=%s), Ivory now %u byte(s)\n",
           wasAborted ? "true" : "false", g_fileDataLength);
    return true;
}

static void LocalBroadcastConnString(uint8_t out[6]) {
    out[0] = (uint8_t)(g_ipAddress[0] | ~g_ipSubnetMask[0]);
    out[1] = (uint8_t)(g_ipAddress[1] | ~g_ipSubnetMask[1]);
    out[2] = (uint8_t)(g_ipAddress[2] | ~g_ipSubnetMask[2]);
    out[3] = (uint8_t)(g_ipAddress[3] | ~g_ipSubnetMask[3]);
    out[4] = (uint8_t)(g_bacnetIpUdpPort >> 8);
    out[5] = (uint8_t)(g_bacnetIpUdpPort & 0xFF);
}

// -----------------------------------------------------------------------------
// 8. Acting as a client: ReadProperty, WriteProperty and SubscribeCOV to another
//    device (DS-RP-A, DS-WP-A, DS-COV-A)
//    https://bacnetstack.com/documentation/using-the-stack/acting-as-a-client/
//
// A B-AACC is a head-end controller: besides answering requests, it sends them
// to the door controllers and credential readers it uses. Keys 'd', 'w' and 'r'
// (and each once at start-up) send a request to the device at --peerIp /
// --peerPort:
//
//   d  ReadProperty   Access Door 1 Present_Value            (a door controller,
//                     such as the B-ACDC example, device 389011)
//   w  WriteProperty  Access Door 1 Present_Value, lock/unlock in turn, priority 8
//   r  SubscribeCOV   Credential Data Input 1                (a credential reader
//                     that serves COV, such as the B-ACCR example, device 389012)
//
// Each Send* call returns at once with the request's invoke id. The answer
// arrives during a later BACnetStack_Tick(), and the stack reports it to the
// client hooks below, which match it to the request by invoke id and address:
//
//   SimpleACK (the WriteProperty or SubscribeCOV was accepted)  -> HookSimpleAck
//   Error, Reject, Abort                                        -> HookError / HookReject / HookAbort
//   no answer after every retry                                 -> HookTimeout
//
// An answer that carries data - the ReadProperty-ACK with the door's value, and
// the COV notifications that follow a subscription - has no hook. It arrives as
// an ordinary frame through the receive callback (the RX line on the console),
// and the application decodes it there, for example with BACnetStack_DecodeAs().
// This example's receive callback is the shared helper's, which does not decode
// it (TODO.md #6).
// -----------------------------------------------------------------------------

// The other device. Overridable with --peerIp / --peerPort; the defaults assume
// it runs on this host with `--port 47809` (this device's own default is 47808).
static uint8_t g_peerIp[4] = { 127, 0, 0, 1 };
static uint16_t g_peerPort = 47809;
// The objects the three keys use on the other device.
static const uint32_t PEER_ACCESS_DOOR_INSTANCE = 1;           // 'd' and 'w'
static const uint32_t PEER_CREDENTIAL_DATA_INPUT_INSTANCE = 1;  // 'r'
static const uint32_t PEER_COV_LIFETIME_SECONDS = 300;
static const uint8_t PEER_WRITE_PRIORITY = 8;
static const uint8_t BACNET_DATATYPE_ENUMERATED = 9;
static uint32_t g_peerDoorDemoValue = DOOR_VALUE_UNLOCK; // the next 'w' writes this, then toggles

// --peerIp / --peerPort. The shared helper parses only the options every example
// has, so these are parsed here, and PrintExampleOptions() lists them in --help.
static void PrintExampleOptions() {
    printf("  --peerIp <a.b.c.d> IP address of the device the client keys send to.\n");
    printf("                    Default 127.0.0.1.\n");
    printf("  --peerPort <n>    UDP port of that device (1..65535). Default 47809.\n");
}

static void ParsePeerArgs(int argc, char** argv) {
    for (int i = 1; i < argc - 1; ++i) {
        if (strcmp(argv[i], "--peerPort") == 0) {
            int p = atoi(argv[i + 1]);
            if (p > 0 && p <= 65535) {
                g_peerPort = (uint16_t)p;
            } else {
                printf("Warning: ignoring invalid --peerPort \"%s\"; using %u.\n", argv[i + 1], g_peerPort);
            }
        } else if (strcmp(argv[i], "--peerIp") == 0) {
            unsigned int a = 0, b = 0, c = 0, d = 0;
            if (sscanf(argv[i + 1], "%u.%u.%u.%u", &a, &b, &c, &d) == 4 &&
                a <= 255 && b <= 255 && c <= 255 && d <= 255) {
                g_peerIp[0] = (uint8_t)a; g_peerIp[1] = (uint8_t)b;
                g_peerIp[2] = (uint8_t)c; g_peerIp[3] = (uint8_t)d;
            } else {
                printf("Warning: ignoring invalid --peerIp \"%s\".\n", argv[i + 1]);
            }
        }
    }
}

// The BACnet/IP address of the other device: 4 IP octets, then the UDP port,
// big-endian.
static void PeerConnString(uint8_t out[6]) {
    out[0] = g_peerIp[0]; out[1] = g_peerIp[1]; out[2] = g_peerIp[2]; out[3] = g_peerIp[3];
    out[4] = (uint8_t)(g_peerPort >> 8);
    out[5] = (uint8_t)(g_peerPort & 0xFF);
}

// One outstanding request to the other device: the invoke id its Send* call
// returned, until a hook reports the answer.
struct PeerRequest {
    const char* name;
    bool pending;
    uint8_t invokeId;
};
static PeerRequest g_peerRead = { "ReadProperty", false, 0 };
static PeerRequest g_peerWrite = { "WriteProperty", false, 0 };
static PeerRequest g_peerSubscribe = { "SubscribeCOV", false, 0 };

// The request an answer belongs to, or NULL if it is not one of ours (the
// stack also reports answers to the COV notifications it sends this device's
// own subscribers). The request is no longer pending once it is answered.
static PeerRequest* TakePeerRequest(const uint8_t invokeId, const uint8_t* connectionString,
                                    const uint8_t connectionStringLength, const bool includeRead) {
    uint8_t peer[6];
    PeerConnString(peer);
    if (connectionString == NULL || connectionStringLength != sizeof(peer) ||
        memcmp(connectionString, peer, sizeof(peer)) != 0) {
        return NULL;
    }
    PeerRequest* const requests[] = { &g_peerWrite, &g_peerSubscribe, &g_peerRead };
    const size_t count = includeRead ? 3 : 2; // a ReadProperty is never answered with a SimpleACK
    for (size_t i = 0; i < count; ++i) {
        if (requests[i]->pending && requests[i]->invokeId == invokeId) {
            requests[i]->pending = false;
            return requests[i];
        }
    }
    return NULL;
}

static void HookSimpleAck(const uint8_t originalInvokeId, const uint32_t serverAckChoice,
                          const uint8_t* connectionString, const uint8_t connectionStringLength,
                          const uint32_t networkPortInstance, const uint16_t sourceNetwork,
                          const uint8_t* sourceAddress, const uint8_t sourceAddressLength) {
    (void)serverAckChoice; (void)networkPortInstance; (void)sourceNetwork;
    (void)sourceAddress; (void)sourceAddressLength;
    const PeerRequest* request = TakePeerRequest(originalInvokeId, connectionString, connectionStringLength, false);
    if (request != NULL) {
        printf("Client: the other device accepted the %s (SimpleACK, invoke id %u).\n",
               request->name, originalInvokeId);
    }
}

static void HookError(const uint8_t originalInvokeId, const uint32_t errorChoice, const uint32_t errorClass,
                      const uint32_t errorCode, const uint8_t* connectionString,
                      const uint8_t connectionStringLength, const uint32_t networkPortInstance,
                      const uint16_t sourceNetwork, const uint8_t* sourceAddress,
                      const uint8_t sourceAddressLength, const bool useObjectProperty,
                      const uint16_t objectType, const uint32_t objectInstance,
                      const uint32_t propertyIdentifier) {
    (void)errorChoice; (void)networkPortInstance; (void)sourceNetwork; (void)sourceAddress;
    (void)sourceAddressLength; (void)useObjectProperty; (void)objectType; (void)objectInstance;
    (void)propertyIdentifier;
    const PeerRequest* request = TakePeerRequest(originalInvokeId, connectionString, connectionStringLength, true);
    if (request != NULL) {
        printf("Client: the other device refused the %s (Error class %u, code %u).\n",
               request->name, errorClass, errorCode);
    }
}

static void HookReject(const uint8_t originalInvokeId, const uint32_t rejectReason,
                       const uint8_t* connectionString, const uint8_t connectionStringLength,
                       const uint32_t networkPortInstance, const uint16_t sourceNetwork,
                       const uint8_t* sourceAddress, const uint8_t sourceAddressLength) {
    (void)networkPortInstance; (void)sourceNetwork; (void)sourceAddress; (void)sourceAddressLength;
    const PeerRequest* request = TakePeerRequest(originalInvokeId, connectionString, connectionStringLength, true);
    if (request != NULL) {
        printf("Client: the other device rejected the %s (Reject reason %u).\n", request->name, rejectReason);
    }
}

static void HookAbort(const uint8_t originalInvokeId, const bool sentByServer, const uint32_t abortReason,
                      const uint8_t* connectionString, const uint8_t connectionStringLength,
                      const uint32_t networkPortInstance, const uint16_t sourceNetwork,
                      const uint8_t* sourceAddress, const uint8_t sourceAddressLength) {
    (void)sentByServer; (void)networkPortInstance; (void)sourceNetwork; (void)sourceAddress;
    (void)sourceAddressLength;
    const PeerRequest* request = TakePeerRequest(originalInvokeId, connectionString, connectionStringLength, true);
    if (request != NULL) {
        printf("Client: the %s was aborted (Abort reason %u).\n", request->name, abortReason);
    }
}

static void HookTimeout(const uint8_t originalInvokeId, const uint8_t* connectionString,
                        const uint8_t connectionStringLength, const uint32_t networkPortInstance,
                        const uint16_t sourceNetwork, const uint8_t* sourceAddress,
                        const uint8_t sourceAddressLength) {
    (void)networkPortInstance; (void)sourceNetwork; (void)sourceAddress; (void)sourceAddressLength;
    const PeerRequest* request = TakePeerRequest(originalInvokeId, connectionString, connectionStringLength, true);
    if (request != NULL) {
        printf("Client: no answer to the %s after every retry - is the other device running at %u.%u.%u.%u:%u?\n",
               request->name, g_peerIp[0], g_peerIp[1], g_peerIp[2], g_peerIp[3], g_peerPort);
    }
}

// BACnetStack_SendReadProperty and BACnetStack_SendWriteProperty take the
// property to read or write as a packed 15-byte element. Multi-byte fields are
// little-endian (host order on a little-endian host):
//
//   byte  0       flags: bit 0 = use the array index, bit 1 = use the priority
//                 (WriteProperty only)
//   bytes 1-2     object type
//   bytes 3-6     object instance
//   bytes 7-10    property identifier
//   bytes 11-14   array index (ignored unless flag bit 0 is set)
//
// A WriteProperty element continues after these 15 bytes with the value:
//
//   byte  15      datatype (9 = Enumerated)
//   byte  16      priority (1..16; used when flag bit 1 is set)
//   bytes 17-18   length of the value text
//   bytes 19-     the value as text, e.g. "1"
static void PackReadPropertyElement(uint8_t out[15], uint16_t objectType,
                                    uint32_t objectInstance, uint32_t propertyIdentifier) {
    out[0] = 0;
    out[1] = (uint8_t)(objectType & 0xFF);
    out[2] = (uint8_t)((objectType >> 8) & 0xFF);
    out[3] = (uint8_t)(objectInstance & 0xFF);
    out[4] = (uint8_t)((objectInstance >> 8) & 0xFF);
    out[5] = (uint8_t)((objectInstance >> 16) & 0xFF);
    out[6] = (uint8_t)((objectInstance >> 24) & 0xFF);
    out[7] = (uint8_t)(propertyIdentifier & 0xFF);
    out[8] = (uint8_t)((propertyIdentifier >> 8) & 0xFF);
    out[9] = (uint8_t)((propertyIdentifier >> 16) & 0xFF);
    out[10] = (uint8_t)((propertyIdentifier >> 24) & 0xFF);
    out[11] = 0; out[12] = 0; out[13] = 0; out[14] = 0;
}

// DS-RP-A: read the other device's Access Door 1 Present_Value.
static void SendReadPropertyToPeer() {
    uint8_t conn[6];
    PeerConnString(conn);
    uint8_t element[15];
    PackReadPropertyElement(element, OBJECT_TYPE_ACCESS_DOOR, PEER_ACCESS_DOOR_INSTANCE,
                            PROPERTY_IDENTIFIER_PRESENT_VALUE);
    uint8_t invokeId = 0;
    if (BACnetStack_SendReadProperty(&invokeId, READ_PROPERTY_SERVICE_TYPE, conn, sizeof(conn),
                                     NETWORK_PORT_INSTANCE, 0, NULL, 0, 1, element, sizeof(element))) {
        g_peerRead.pending = true;
        g_peerRead.invokeId = invokeId;
        printf("Client: sent ReadProperty Access Door %u Present_Value to %u.%u.%u.%u:%u (invoke id %u).\n",
               PEER_ACCESS_DOOR_INSTANCE, g_peerIp[0], g_peerIp[1], g_peerIp[2], g_peerIp[3], g_peerPort,
               invokeId);
    } else {
        printf("Client: could not send the ReadProperty.\n");
    }
}

// DS-WP-A: write the other device's Access Door 1 Present_Value, lock and
// unlock in turn.
static void SendWritePropertyToPeer() {
    uint8_t conn[6];
    PeerConnString(conn);
    char valueString[8];
    snprintf(valueString, sizeof(valueString), "%u", g_peerDoorDemoValue);
    uint16_t valueLength = (uint16_t)strlen(valueString);
    uint8_t element[19 + 8];
    PackReadPropertyElement(element, OBJECT_TYPE_ACCESS_DOOR, PEER_ACCESS_DOOR_INSTANCE,
                            PROPERTY_IDENTIFIER_PRESENT_VALUE);
    element[0] = 0x02; // flags: bit 1 = use the priority
    element[15] = BACNET_DATATYPE_ENUMERATED;
    element[16] = PEER_WRITE_PRIORITY;
    element[17] = (uint8_t)(valueLength & 0xFF);
    element[18] = (uint8_t)((valueLength >> 8) & 0xFF);
    memcpy(element + 19, valueString, valueLength);
    uint8_t invokeId = 0;
    if (BACnetStack_SendWriteProperty(&invokeId, WRITE_PROPERTY_SERVICE_TYPE, conn, sizeof(conn),
                                      NETWORK_PORT_INSTANCE, 0, NULL, 0, 1, element,
                                      (uint16_t)(19 + valueLength))) {
        g_peerWrite.pending = true;
        g_peerWrite.invokeId = invokeId;
        printf("Client: sent WriteProperty Access Door %u Present_Value <- %s (%s) @ priority %u (invoke id %u).\n",
               PEER_ACCESS_DOOR_INSTANCE, valueString,
               g_peerDoorDemoValue == DOOR_VALUE_UNLOCK ? "unlock" : "lock", PEER_WRITE_PRIORITY, invokeId);
        g_peerDoorDemoValue = (g_peerDoorDemoValue == DOOR_VALUE_UNLOCK) ? DOOR_VALUE_LOCK : DOOR_VALUE_UNLOCK;
    } else {
        printf("Client: could not send the WriteProperty.\n");
    }
}

// DS-COV-A: subscribe to the other device's Credential Data Input 1, for
// confirmed notifications, for PEER_COV_LIFETIME_SECONDS.
static void SendSubscribeCOVToPeer() {
    uint8_t conn[6];
    PeerConnString(conn);
    uint8_t invokeId = 0;
    if (BACnetStack_SendSubscribeCOV(&invokeId, 1 /*subscriberProcessIdentifier*/,
                                     OBJECT_TYPE_CREDENTIAL_DATA_INPUT, PEER_CREDENTIAL_DATA_INPUT_INSTANCE,
                                     true /*issueConfirmedNotifications*/, PEER_COV_LIFETIME_SECONDS,
                                     conn, sizeof(conn), NETWORK_PORT_INSTANCE, 0, NULL, 0)) {
        g_peerSubscribe.pending = true;
        g_peerSubscribe.invokeId = invokeId;
        printf("Client: sent SubscribeCOV Credential Data Input %u, %u s lifetime (invoke id %u).\n",
               PEER_CREDENTIAL_DATA_INPUT_INSTANCE, PEER_COV_LIFETIME_SECONDS, invokeId);
    } else {
        printf("Client: could not send the SubscribeCOV.\n");
    }
}

// -----------------------------------------------------------------------------
// 9. main(): load the stack, create the device and its objects, then run it
// -----------------------------------------------------------------------------
int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);

    if (!LoadBACnetFunctions()) {
        fprintf(stderr, "Error: failed to load the CAS BACnet Stack: %s\n", CASBACnetStackAdapter_LastError());
        return 1;
    }

    // g_firmwareRevision (Device object property 44) - see its own doc
    // comment above for why this is the STACK's version, not this example's
    // own (that's Application_Software_Version/APP_VERSION instead). Must
    // happen after LoadBACnetFunctions() (these getters ARE some of the
    // functions it loads) and before the Device object is ever readable.
    {
        char buf[32];
        snprintf(buf, sizeof(buf), "%u.%u.%u.%u",
                 BACnetStack_GetAPIMajorVersion(), BACnetStack_GetAPIMinorVersion(),
                 BACnetStack_GetAPIPatchVersion(), BACnetStack_GetAPIBuildVersion());
        g_firmwareRevision = buf;
    }

    // The help lists exactly the options this example reads: --dcc-password (a
    // B-AACC executes DeviceCommunicationControl and ReinitializeDevice),
    // --deviceName and --xml (below), and its own --peerIp / --peerPort
    // (PrintExampleOptions(), section 8).
    CASExampleHelper::SetExampleOptionsHelp(PrintExampleOptions);
    if (CASExampleHelper::HandleHelpAndVersionArgs(argc, argv, APP_NAME, APP_VERSION,
                                                   true,    // --dcc-password
                                                   true)) { // --deviceName
        return 0;
    }
    const uint16_t port = CASExampleHelper::ParsePortArg(argc, argv, 47808);
    g_deviceInstance = CASExampleHelper::ParseDeviceIdArg(argc, argv, g_deviceInstance);
    g_deviceName = CASExampleHelper::ParseDeviceNameArg(argc, argv, DEVICE_NAME);
    g_dccPassword = CASExampleHelper::ParseDccPasswordArg(argc, argv, DEFAULT_DCC_PASSWORD);
    CASExampleHelper::ParseXmlLogArg(argc, argv); // --xml: dump every RX/TX frame as XML instead of one line (off by default)
    ParsePeerArgs(argc, argv); // --peerIp / --peerPort - the other device (see section 8)
    CASExampleHelper::PrintVersion(APP_NAME, APP_VERSION);
    if (g_dccPassword[0] != '\0') {
        // Say THAT a password is set, never what it is.
        printf("FYI: DeviceCommunicationControl and ReinitializeDevice require a password (--dcc-password).\n");
    }

    if (!CASExampleHelper::SetupUDP(port)) {
        return 1;
    }
    g_bacnetIpUdpPort = port;
    if (!CASExampleHelper::GetLocalIPv4(g_ipAddress, g_ipSubnetMask)) {
        printf("FYI: could not read a local IPv4 address; Network Port IP_Address will report 0.0.0.0.\n");
    }

    CASExampleHelper::SetNetworkPortInstance(NETWORK_PORT_INSTANCE);
    // The transport + time callbacks are shared boilerplate.
    CASExampleHelper::RegisterCommonCallbacks();
    // The property callbacks are specific to this example (sections 2 and 3).
    // https://bacnetstack.com/documentation/api-reference/property-callbacks/
    BACnetStack_RegisterCallbackGetPropertyReal(GetPropertyReal);
    BACnetStack_RegisterCallbackGetPropertyEnumerated(GetPropertyEnumerated);
    BACnetStack_RegisterCallbackGetPropertyUnsignedInteger(GetPropertyUnsignedInteger);
    BACnetStack_RegisterCallbackGetPropertyCharacterString(GetPropertyCharString);
    BACnetStack_RegisterCallbackGetPropertyBool(GetPropertyBool);
    BACnetStack_RegisterCallbackGetPropertyOctetString(GetPropertyOctetString);
    BACnetStack_RegisterCallbackGetPropertyAuthenticationFactorFormat(GetPropertyAuthenticationFactorFormat);
    BACnetStack_RegisterCallbackGetPropertyTime(GetPropertyTime);
    BACnetStack_RegisterCallbackGetPropertyDate(GetPropertyDate);
    BACnetStack_RegisterCallbackSetPropertyEnumerated(SetPropertyEnumerated);
    BACnetStack_RegisterCallbackSetPropertyUnsignedInteger(SetPropertyUnsignedInteger);
    BACnetStack_RegisterCallbackSetPropertyNull(SetPropertyNull);
    BACnetStack_RegisterCallbackSetPropertyBool(SetPropertyBool);
    BACnetStack_RegisterCallbackDeviceCommunicationControl(DeviceCommunicationControl); // DM-DCC-B
    BACnetStack_RegisterCallbackReinitializeDevice(ReinitializeDevice);                 // DM-RD-B + DM-BR-B
    BACnetStack_RegisterCallbackSetSystemTime(SetSystemTime);              // DM-TS-B / DM-UTC-B
    BACnetStack_RegisterCallbackAcknowledgeAlarm(AcknowledgeAlarm);                     // AE-ACK-B
    // DM-BR-B: File I/O + backup/restore lifecycle (all five required together).
    BACnetStack_RegisterCallbackReadFile(ReadFile);
    BACnetStack_RegisterCallbackWriteFile(WriteFile);
    BACnetStack_RegisterCallbackPrepareBackup(PrepareBackup);
    BACnetStack_RegisterCallbackCompleteBackup(CompleteBackup);
    BACnetStack_RegisterCallbackPrepareRestore(PrepareRestore);
    BACnetStack_RegisterCallbackCompleteRestore(CompleteRestore);
    // The answers to the requests this device sends as a client (section 8).
    BACnetStack_RegisterHookSimpleAck(HookSimpleAck);
    BACnetStack_RegisterHookError(HookError);
    BACnetStack_RegisterHookReject(HookReject);
    BACnetStack_RegisterHookAbort(HookAbort);
    BACnetStack_RegisterHookTimeout(HookTimeout);

    if (!BACnetStack_AddDevice(g_deviceInstance)) {
        printf("Error: Failed to add the Device %u.\n", g_deviceInstance);
        return 1;
    }

    // Services this profile requires (BACnetServicesSupported, clause 21).
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_READ_PROPERTY, true)) {
        printf("Error: Failed to enable the ReadProperty (DS-RP-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_READ_PROPERTY_MULTIPLE, true)) {
        printf("Error: Failed to enable the ReadPropertyMultiple (DS-RPM-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_WRITE_PROPERTY, true)) {
        printf("Error: Failed to enable the WriteProperty (DS-WP-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_WRITE_PROPERTY_MULTIPLE, true)) {
        printf("Error: Failed to enable the WritePropertyMultiple (DS-WPM-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_SUBSCRIBE_COV, true)) {
        printf("Error: Failed to enable the SubscribeCOV (DS-COV-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_CONFIRMED_COV_NOTIFICATION, true)) {
        printf("Error: Failed to enable the ConfirmedCOVNotification (DS-COV-A) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_UNCONFIRMED_COV_NOTIFICATION, true)) {
        printf("Error: Failed to enable the UnconfirmedCOVNotification (DS-COV-A) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_DEVICE_COMMUNICATION_CONTROL, true)) {
        printf("Error: Failed to enable the DeviceCommunicationControl (DM-DCC-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_REINITIALIZE_DEVICE, true)) {
        printf("Error: Failed to enable the ReinitializeDevice (DM-RD-B / DM-BR-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_TIME_SYNCHRONIZATION, true)) {
        printf("Error: Failed to enable the TimeSynchronization (DM-TS-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_UTC_TIME_SYNCHRONIZATION, true)) {
        printf("Error: Failed to enable the UTCTimeSynchronization (DM-UTC-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_ACKNOWLEDGE_ALARM, true)) {
        printf("Error: Failed to enable the AcknowledgeAlarm (AE-ACK-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_GET_EVENT_INFORMATION, true)) {
        printf("Error: Failed to enable the GetEventInformation (AE-INFO-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_CONFIRMED_EVENT_NOTIFICATION, true)) {
        printf("Error: Failed to enable the ConfirmedEventNotification (AE-AC-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_UNCONFIRMED_EVENT_NOTIFICATION, true)) {
        printf("Error: Failed to enable the UnconfirmedEventNotification (AE-AC-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_ATOMIC_READ_FILE, true)) {
        printf("Error: Failed to enable the AtomicReadFile (DM-BR-B) service.\n");
        return 1;
    }
    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_ATOMIC_WRITE_FILE, true)) {
        printf("Error: Failed to enable the AtomicWriteFile (DM-BR-B) service.\n");
        return 1;
    }

    if (!BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_WHO_IS, true) ||
        !BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_I_AM, true) ||
        !BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_WHO_HAS, true) ||
        !BACnetStack_SetServiceEnabled(g_deviceInstance, SERVICE_I_HAVE, true)) {
        printf("Error: Failed to enable the discovery services (Who-Is/I-Am, Who-Has/I-Have).\n");
        return 1;
    }

    // --- Base sensor objects --------------------------------------------------
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_ANALOG_INPUT, ANALOG_INPUT_INSTANCE)) {
        printf("Error: Failed to add Analog Input %u (Bronze).\n", ANALOG_INPUT_INSTANCE); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_BINARY_INPUT, BINARY_INPUT_INSTANCE)) {
        printf("Error: Failed to add Binary Input %u (Emerald).\n", BINARY_INPUT_INSTANCE); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_MULTI_STATE_INPUT, MULTI_STATE_INPUT_INSTANCE)) {
        printf("Error: Failed to add Multi-State Input %u (Hot Pink).\n", MULTI_STATE_INPUT_INSTANCE); return 1;
    }

    // --- The access family ------------------------------------------------
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_ACCESS_DOOR, 1)) {
        printf("Error: Failed to add Access Door 1 (Cobalt).\n"); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_CREDENTIAL_DATA_INPUT, 1)) {
        printf("Error: Failed to add Credential Data Input 1 (Flax).\n"); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_ACCESS_POINT, 1)) {
        printf("Error: Failed to add Access Point 1 (Copper).\n"); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_ACCESS_ZONE, 1)) {
        printf("Error: Failed to add Access Zone 1 (Ebony).\n"); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_ACCESS_CREDENTIAL, 1)) {
        printf("Error: Failed to add Access Credential 1 (Coral).\n"); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_ACCESS_RIGHTS, 1)) {
        printf("Error: Failed to add Access Rights 1 (Cyan).\n"); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_ACCESS_USER, 1)) {
        printf("Error: Failed to add Access User 1 (Denim).\n"); return 1;
    }
    if (!BACnetStack_AddEventLogObject(g_deviceInstance, EVENT_LOG_INSTANCE, EVENT_LOG_MAX_BUFFER_SIZE)) {
        printf("Error: Failed to add Event Log 1 (Beige).\n"); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_SCHEDULE, SCHEDULE_INSTANCE)) {
        printf("Error: Failed to add Schedule 1 (Saffron).\n"); return 1;
    }
    if (!BACnetStack_AddObject(g_deviceInstance, OBJECT_TYPE_CALENDAR, CALENDAR_INSTANCE)) {
        printf("Error: Failed to add Calendar 1 (Cream).\n"); return 1;
    }
    if (!BACnetStack_AddFileObject(g_deviceInstance, FILE_INSTANCE, true /*isWritable*/,
                                   true /*isConfigurationFile*/, (uint8_t)FILE_ACCESS_METHOD_STREAM)) {
        printf("Error: Failed to add File 1 (Ivory).\n"); return 1;
    }
    if (!BACnetStack_SetPropertyWritable(g_deviceInstance, OBJECT_TYPE_FILE, FILE_INSTANCE,
                                         PROPERTY_IDENTIFIER_ARCHIVE, true)) {
        printf("Error: Failed to make Archive writable on File 1 (Ivory).\n"); return 1;
    }

    // --- Add the Network Port object ----------------------------------------
    // https://bacnetstack.com/documentation/data-links/bacnet-ip/network-port/
    // Every BACnet device must have a Network Port object describing the port it
    // talks on. This one is the BACnet/IP application port.
    if (!BACnetStack_AddNetworkPortObject(g_deviceInstance, NETWORK_PORT_INSTANCE, NETWORK_PORT_NETWORK_TYPE_IPV4,
                                          NETWORK_PORT_PROTOCOL_LEVEL_BACNET_APPLICATION, 0,
                                          NETWORK_NUMBER_QUALITY_UNKNOWN, NETWORK_PORT_REFERENCE_PORT_NONE)) {
        printf("Error: Failed to add Network Port 1 (Vermilion).\n"); return 1;
    }

    // --- Optional properties this example chooses to expose -----------------
    if (!BACnetStack_SetPropertyEnabled(g_deviceInstance, OBJECT_TYPE_DEVICE, g_deviceInstance,
                                        PROPERTY_IDENTIFIER_DESCRIPTION, true)) {
        printf("Error: Failed to enable Description on the Device object.\n"); return 1;
    }
    if (!BACnetStack_SetPropertyEnabled(g_deviceInstance, OBJECT_TYPE_MULTI_STATE_INPUT, MULTI_STATE_INPUT_INSTANCE,
                                        PROPERTY_IDENTIFIER_STATE_TEXT, true)) {
        printf("Error: Failed to enable State_Text on Multi-State Input 1 (Hot Pink).\n"); return 1;
    }
    if (!BACnetStack_SetPropertyEnabled(g_deviceInstance, OBJECT_TYPE_ACCESS_DOOR, 1,
                                        PROPERTY_IDENTIFIER_DOOR_STATUS, true) ||
        !BACnetStack_SetPropertyEnabled(g_deviceInstance, OBJECT_TYPE_ACCESS_DOOR, 1,
                                        PROPERTY_IDENTIFIER_LOCK_STATUS, true) ||
        !BACnetStack_SetPropertyEnabled(g_deviceInstance, OBJECT_TYPE_ACCESS_DOOR, 1,
                                        PROPERTY_IDENTIFIER_SECURED_STATUS, true)) {
        printf("Error: Failed to enable the optional Door status properties on Cobalt.\n"); return 1;
    }

    // --- Make Cobalt commandable ----------------------------------------------
    if (!BACnetStack_SetPropertyEnabled(g_deviceInstance, OBJECT_TYPE_ACCESS_DOOR, 1,
                                        PROPERTY_IDENTIFIER_PRIORITY_ARRAY, true) ||
        !BACnetStack_SetPropertyEnabled(g_deviceInstance, OBJECT_TYPE_ACCESS_DOOR, 1,
                                        PROPERTY_IDENTIFIER_RELINQUISH_DEFAULT, true) ||
        !BACnetStack_SetPropertyWritable(g_deviceInstance, OBJECT_TYPE_ACCESS_DOOR, 1,
                                         PROPERTY_IDENTIFIER_PRESENT_VALUE, true)) {
        printf("Error: Failed to make Access Door 1 (Cobalt) commandable.\n"); return 1;
    }

    // --- Copper: Access_Event writable (demo credential-read trigger) +
    //     Authorization_Mode writable (stored; gates nothing) ----------------
    if (!BACnetStack_SetPropertyWritable(g_deviceInstance, OBJECT_TYPE_ACCESS_POINT, 1,
                                         PROPERTY_IDENTIFIER_ACCESS_EVENT, true) ||
        !BACnetStack_SetPropertyWritable(g_deviceInstance, OBJECT_TYPE_ACCESS_POINT, 1,
                                         PROPERTY_IDENTIFIER_AUTHORIZATION_MODE, true)) {
        printf("Error: Failed to make Access_Event/Authorization_Mode writable on Copper.\n"); return 1;
    }

    // --- Coral / Cyan / Ebony / Denim: Global_Identifier writable ------------
    if (!BACnetStack_SetPropertyWritable(g_deviceInstance, OBJECT_TYPE_ACCESS_CREDENTIAL, 1,
                                         PROPERTY_IDENTIFIER_GLOBAL_IDENTIFIER, true) ||
        !BACnetStack_SetPropertyWritable(g_deviceInstance, OBJECT_TYPE_ACCESS_RIGHTS, 1,
                                         PROPERTY_IDENTIFIER_GLOBAL_IDENTIFIER, true) ||
        !BACnetStack_SetPropertyWritable(g_deviceInstance, OBJECT_TYPE_ACCESS_ZONE, 1,
                                         PROPERTY_IDENTIFIER_GLOBAL_IDENTIFIER, true) ||
        !BACnetStack_SetPropertyWritable(g_deviceInstance, OBJECT_TYPE_ACCESS_USER, 1,
                                         PROPERTY_IDENTIFIER_GLOBAL_IDENTIFIER, true)) {
        printf("Error: Failed to make Global_Identifier writable on Coral/Cyan/Ebony/Denim.\n"); return 1;
    }

    // --- Alarms: Notification Class 1 (Crimson), and alarms enabled on Copper --
    // https://bacnetstack.com/documentation/using-the-stack/cov-alarms-trends/
    // This is the routing an access event would use. No event algorithm can be
    // armed on Copper yet (see below), so no notification is sent.
    if (!BACnetStack_AddNotificationClassObject(g_deviceInstance, NOTIFICATION_CLASS_INSTANCE,
                                                NC_PRIORITY_TO_OFFNORMAL, NC_PRIORITY_TO_FAULT, NC_PRIORITY_TO_NORMAL,
                                                true, false, true)) {
        printf("Error: Failed to add Notification Class 1 (Crimson).\n"); return 1;
    }
    uint8_t recipientMac[6];
    if (RECIPIENT_USE_BROADCAST) {
        LocalBroadcastConnString(recipientMac);
    } else {
        memcpy(recipientMac, RECIPIENT_IP, 4);
        recipientMac[4] = (uint8_t)(g_bacnetIpUdpPort >> 8);
        recipientMac[5] = (uint8_t)(g_bacnetIpUdpPort & 0xFF);
    }
    const uint8_t validDaysAll = 0x7F;
    if (!BACnetStack_AddRecipientToNotificationClass(g_deviceInstance, NOTIFICATION_CLASS_INSTANCE, validDaysAll,
                                                      0, 0, 0, 0, 23, 59, 59, 99, RECIPIENT_PROCESS_IDENTIFIER,
                                                      false, true, true, true, false, 0, true, 0,
                                                      recipientMac, sizeof(recipientMac))) {
        printf("Error: could not seed the Notification Class recipient (Crimson).\n"); return 1;
    }
    // ... and make Crimson's Recipient_List WRITABLE. The stack decodes and stores a
    // written BACnetDestination list itself (a stack-held property, so no Set callback
    // is needed). Cl. 12.21: a read-only list would have to be the single unconfirmed
    // local-broadcast entry with Process Identifier 0.
    if (!BACnetStack_SetPropertyWritable(g_deviceInstance, OBJECT_TYPE_NOTIFICATION_CLASS,
                                         NOTIFICATION_CLASS_INSTANCE, PROPERTY_IDENTIFIER_RECIPIENT_LIST, true)) {
        printf("Error: could not make Notification Class 1 (Crimson) Recipient_List writable.\n"); return 1;
    }
    if (!BACnetStack_SetAlarmsAndEventsForObjectEnabled(g_deviceInstance, OBJECT_TYPE_ACCESS_POINT, 1,
                                                        NOTIFICATION_CLASS_INSTANCE, NOTIFY_TYPE_ALARM,
                                                        true, true, true, true, true)) {
        printf("Error: could not enable alarms on Copper.\n"); return 1;
    }
    // No event algorithm is armed on Copper. The access-event algorithm is not on
    // the customer API (stack #2044), and BACnetStack_SetIntrinsicChangeOfStateAlgorithmUnsigned
    // refuses an Access Point ("intrinsic algorithm changeOfState is not supported
    // by objectType=[33]"). Copper's Access_Event is still readable and writable,
    // but nothing watches it and no event notification is produced. See TODO.md #1.

    // --- DS-COV-B: Bronze + Flax's Update_Time -------------------------------
    if (!BACnetStack_SetCOVSettings(g_deviceInstance, COV_MAX_ACTIVE_SUBSCRIPTIONS, COV_MAX_SUPPORTED_LIFETIME_SECONDS) ||
        !BACnetStack_SetMaxActiveCOVSubscriptions(g_deviceInstance, COV_MAX_ACTIVE_SUBSCRIPTIONS)) {
        printf("Error: could not configure COV settings.\n"); return 1;
    }
    if (!BACnetStack_SetPropertySubscribable(g_deviceInstance, OBJECT_TYPE_ANALOG_INPUT, ANALOG_INPUT_INSTANCE,
                                             PROPERTY_IDENTIFIER_PRESENT_VALUE, true) ||
        !BACnetStack_SetPropertySubscribable(g_deviceInstance, OBJECT_TYPE_CREDENTIAL_DATA_INPUT, 1,
                                             PROPERTY_IDENTIFIER_UPDATE_TIME, true)) {
        printf("Error: could not make Bronze/Flax Update_Time COV-subscribable.\n"); return 1;
    }
    // Analog Input 1 (Bronze) supports COV reporting, so its COV_Increment is required
    // (cl. 12.2 footnote 2); GetPropertyReal serves the value.
    if (!BACnetStack_SetPropertyEnabled(g_deviceInstance, OBJECT_TYPE_ANALOG_INPUT, ANALOG_INPUT_INSTANCE,
                                        PROPERTY_IDENTIFIER_COV_INCREMENT, true)) {
        printf("Error: Failed to enable COV_Increment on Analog Input 1 (Bronze).\n"); return 1;
    }

    // --- DM-BR-B: enable Backup and Restore ---------------------------------
    if (!BACnetStack_SetBackupAndRestoreEnabled(g_deviceInstance, 5 /*backupPreparationTime*/,
                                                5 /*restorePreparationTime*/, 5 /*restoreCompletionTime*/,
                                                120 /*backupFailureTimeout*/, true)) {
        printf("Error: could not enable Backup and Restore (DM-BR-B).\n"); return 1;
    }

    // --- SCHED-I-B: Schedule 1 (Saffron) writes Cobalt's Present_Value -------
    if (!BACnetStack_AddScheduleObject(g_deviceInstance, SCHEDULE_INSTANCE)) {
        printf("Error: Failed to create the stack-held schedule data for Saffron.\n"); return 1;
    }
    if (!BACnetStack_AddScheduleObjectPropertyReference(g_deviceInstance, SCHEDULE_INSTANCE, g_deviceInstance,
                                                         OBJECT_TYPE_ACCESS_DOOR, 1, PROPERTY_IDENTIFIER_PRESENT_VALUE,
                                                         false, 0)) {
        printf("Error: Failed to point Saffron at Access Door 1 (Cobalt).\n"); return 1;
    }
    if (!BACnetStack_SetSchedulePriorityForWriting(g_deviceInstance, SCHEDULE_INSTANCE, SCHEDULE_WRITE_PRIORITY)) {
        printf("Error: Failed to set Saffron's Priority_For_Writing.\n"); return 1;
    }
    if (!BACnetStack_SetScheduleDefault(g_deviceInstance, SCHEDULE_INSTANCE, 9 /*Enumerated*/, DOOR_VALUE_LOCK, 0.0f)) {
        printf("Error: Failed to set Saffron's Schedule_Default.\n"); return 1;
    }
    if (!BACnetStack_SetScheduleEffectivePeriod(g_deviceInstance, SCHEDULE_INSTANCE, 0, 1, 1, 0, 12, 31)) {
        printf("Error: Failed to set Saffron's Effective_Period.\n"); return 1;
    }
    // Every weekday at 08:00, Cobalt unlocks; Schedule_Default (locked) applies
    // the rest of the time. (Weekly_Schedule day order is 0=Monday..6=Sunday.)
    for (uint8_t dayOffset = 0; dayOffset <= 4; ++dayOffset) {
        if (!BACnetStack_AddScheduleWeeklyTimeValue(g_deviceInstance, SCHEDULE_INSTANCE, dayOffset, 8, 0, 0, 0,
                                                    9 /*Enumerated*/, DOOR_VALUE_UNLOCK, 0.0f)) {
            printf("Error: Failed to add Saffron's weekday 08:00 transition.\n"); return 1;
        }
    }
    // One exception: an inline calendar-date entry (December 25, 2026: locked all
    // day). Cream is a generic object with an empty Date_List, so the exception
    // does not reference it (TODO.md #3).
    uint32_t exceptionIndex = 0;
    if (!BACnetStack_AddScheduleExceptionEventWithCalendarEntry(g_deviceInstance, SCHEDULE_INSTANCE,
                                                                 0 /*periodType: calendar Date*/, 2026, 12, 25, 255,
                                                                 0, 255, 255, 255, 1 /*eventPriority*/, &exceptionIndex)) {
        printf("Error: Failed to add Saffron's 2026-12-25 exception event.\n"); return 1;
    }
    if (!BACnetStack_AddScheduleExceptionTimeValue(g_deviceInstance, SCHEDULE_INSTANCE, exceptionIndex, 0, 0, 0, 0,
                                                   9 /*Enumerated*/, DOOR_VALUE_LOCK, 0.0f)) {
        printf("Error: Failed to add Saffron's 2026-12-25 exception time-value.\n"); return 1;
    }

    // Seed Flax's Update_Time so its very first read is a time, not midnight.
    g_cdiUpdateTimeSeconds = 8 * 3600; // 08:00:00 demo start

    CASExampleHelper::SendIAm(g_deviceInstance);
    // A B-AACC must also be able to DISCOVER other devices (DM-DDB-A), so broadcast
    // a Who-Is on start-up. A failure is not fatal: the device still answers.
    uint8_t broadcastConn[6];
    LocalBroadcastConnString(broadcastConn);
    if (!BACnetStack_SendWhoIs(broadcastConn, sizeof(broadcastConn), NETWORK_PORT_INSTANCE,
                               true /*broadcast*/, 0, NULL, 0)) {
        printf("Warning: could not send the start-up Who-Is.\n");
    }

    printf("FYI: Device %u (\"%s\") ready. Vendor ID %u. Press 'h' for help.\n",
           g_deviceInstance, g_deviceName, VENDOR_IDENTIFIER);
    printf("FYI: Client requests go to %u.%u.%u.%u:%u (--peerIp/--peerPort). Keys: 'd' ReadProperty and "
           "'w' WriteProperty of its Access Door 1, 'r' SubscribeCOV to its Credential Data Input 1.\n",
           g_peerIp[0], g_peerIp[1], g_peerIp[2], g_peerIp[3], g_peerPort);

    // Send each client request once at start-up too, so a run with no keyboard
    // (a script, a service) still sends them. The other device should already be
    // running; if it is not, HookTimeout reports it.
    SendReadPropertyToPeer();
    SendWritePropertyToPeer();
    SendSubscribeCOVToPeer();

    // --- Run the stack ------------------------------------------------------
    // BACnetStack_Tick() processes incoming messages and timers. Call it
    // continuously, and poll the keyboard for interactive commands.
    // https://bacnetstack.com/documentation/using-the-stack/lifecycle/
    bool running = true;
    while (running) {
        BACnetStack_Tick();
        DoorPulseTick();

        CASExampleHelper::RestartKind restartKind;
        if (CASExampleHelper::RestartDue(&restartKind)) {
            if (restartKind == CASExampleHelper::RestartKind::Cold) {
                printf("Restart: COLDSTART - restoring power-on state.\n");
                g_analogInput1Value = 21.5f;
                for (int i = 0; i < 16; ++i) { g_doorIsSet[i] = false; g_doorPulseExpiresAtMs[i] = 0; }
                g_accessEventValue = ACCESS_EVENT_NONE;
                g_authorizationMode = AUTHORIZATION_MODE_AUTHORIZE;
            } else {
                printf("Restart: WARMSTART - re-initializing, keeping commanded values.\n");
            }
            CASExampleHelper::SendIAm(g_deviceInstance);
            printf("Restart: complete. Device %u is back.\n", g_deviceInstance);
        }

        switch (CASExampleHelper::PollKey()) {
            case CASExampleHelper::KeyCommand::Help:
                CASExampleHelper::PrintHelp(APP_NAME, APP_VERSION);
                break;
            case CASExampleHelper::KeyCommand::Quit:
                running = false;
                break;
            case CASExampleHelper::KeyCommand::ArrowUp:
                g_analogInput1Value += 1.1f;
                BACnetStack_UpdateValue(g_deviceInstance, OBJECT_TYPE_ANALOG_INPUT, ANALOG_INPUT_INSTANCE,
                                        PROPERTY_IDENTIFIER_PRESENT_VALUE);
                printf("Analog Input 1 (Bronze) = %.1f C\n", g_analogInput1Value);
                break;
            case CASExampleHelper::KeyCommand::ArrowDown:
                g_analogInput1Value -= 1.1f;
                BACnetStack_UpdateValue(g_deviceInstance, OBJECT_TYPE_ANALOG_INPUT, ANALOG_INPUT_INSTANCE,
                                        PROPERTY_IDENTIFIER_PRESENT_VALUE);
                printf("Analog Input 1 (Bronze) = %.1f C\n", g_analogInput1Value);
                break;
            case CASExampleHelper::KeyCommand::DemoAdvance:
                // 's' - not used by this example. A WriteProperty to Copper's
                // Access_Event stands in for a credential read instead.
                break;
            case CASExampleHelper::KeyCommand::DiscoverRemote: // 'd' - ReadProperty (DS-RP-A)
                SendReadPropertyToPeer();
                break;
            case CASExampleHelper::KeyCommand::WriteGroupDemo: // 'w' - WriteProperty (DS-WP-A)
                SendWritePropertyToPeer();
                break;
            case CASExampleHelper::KeyCommand::RouterAnnounce: // 'r' - SubscribeCOV (DS-COV-A)
                SendSubscribeCOVToPeer();
                break;
            case CASExampleHelper::KeyCommand::None:
            default:
                break;
        }

#if defined(_WIN32)
        Sleep(1);
#else
        usleep(1000);
#endif
    }

    CASExampleHelper::RestoreInput();
    CASExampleHelper::ShutdownUDP();
    return 0;
}
