#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
# Public-domain example code (CC0) - see ../LICENSE.
"""B-AACC Wire Test: DeviceCommunicationControl and ReinitializeDevice, with a password (--dcc-password).

    python3 tests/dcc_test.py [--exe build/BACnetExampleBAACC] [--port 47830]

135-2024 L.5.1 (DM-DCC-B, DM-RD-B). The test starts the example with --dcc-password
olive (the default is "", no password required). Cl. 16.1.1.3.1: "If the 'Password'
parameter is invalid or absent when a password is required ... an Error-PDU with
'Error Class' = SECURITY and 'Error Code' = PASSWORD_FAILURE shall be issued." Cl.
16.1.2: with DISABLE_INITIATION "the responding BACnet-user shall discontinue the
initiation of messages except for I-Am requests issued in accordance with the Who-Is
service procedure" - it stops initiating, and keeps answering. The plain DISABLE (stop
answering too) is deprecated, and a device at Protocol_Revision 30 refuses it.

What it checks is what a management station sees:

    1. When it fails: DISABLE_INITIATION with a wrong password, and with none ->
       SECURITY / PASSWORD_FAILURE each time; ReinitializeDevice with a wrong password ->
       the same; the deprecated DISABLE with the right password -> SERVICES /
       SERVICE_REQUEST_DENIED. The device still answers.
    2. DISABLE_INITIATION with the right password -> SimpleACK, and the console says
       so; a ReadProperty and a Who-Is are still answered ("disable initiation", not
       "disable").
    3. ENABLE with the right password -> SimpleACK; the device answers as before.
    4. Started without --dcc-password, the device requires none: a request with no
       password is accepted.

A ReinitializeDevice with the right password is not sent: the device would restart.

Exit code 0 = every check passed.
"""
import sys
from pathlib import Path

REPOSITORY = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPOSITORY))
sys.path.insert(0, str(Path(__file__).resolve().parent))

import wiretest  # noqa: E402  (the vendored harness at the repository root)
from wiretest import alarm, codec, record, summary  # noqa: E402
from discovery_test import parser, who_is  # noqa: E402  (this example's options and Who-Is)

PASSWORD = "olive"   # started with --dcc-password olive
DCC_DISABLE = 1      # the deprecated plain DISABLE (cl. 21 BACnetDeviceCommunicationControl)
ERROR_CODE_SERVICE_REQUEST_DENIED = 29
SECURITY_PASSWORD_FAILURE = (alarm.ERROR_CLASS_SECURITY, alarm.ERROR_CODE_PASSWORD_FAILURE)
SERVICES_SERVICE_REQUEST_DENIED = (alarm.ERROR_CLASS_SERVICES, ERROR_CODE_SERVICE_REQUEST_DENIED)
ANALOG_INPUT = (wiretest.OBJECT_TYPE_ANALOG_INPUT, 1)   # "Bronze"


def dcc(client, port, enable_disable, password=None):
    return client.request(lambda invoke_id: alarm.device_communication_control_request(
        invoke_id, enable_disable, password), port, timeout=2.0)


def answers(client, port):
    """True if the device still answers a ReadProperty (Analog Input 1 Present_Value)."""
    answer = client.read_property(port, *ANALOG_INPUT, codec.PROPERTY_PRESENT_VALUE, timeout=2.0)
    return answer.ok and isinstance(answer.value, float)


def with_password(args, client):
    example = wiretest.start(args.exe, ["--port", args.port, "--dcc-password", PASSWORD], "B-AACC")
    try:
        record("Started with --dcc-password: the console says a password is required (and not what it is)",
               "require a password (--dcc-password)" in example.output() and PASSWORD not in example.output())

        # 1. When it fails.
        answer = dcc(client, args.port, alarm.DCC_DISABLE_INITIATION, "wrong")
        record("When it fails: DISABLE_INITIATION, wrong password -> SECURITY / PASSWORD_FAILURE",
               answer.error == SECURITY_PASSWORD_FAILURE, answer.describe())
        answer = dcc(client, args.port, alarm.DCC_DISABLE_INITIATION)
        record("When it fails: DISABLE_INITIATION, no password -> SECURITY / PASSWORD_FAILURE",
               answer.error == SECURITY_PASSWORD_FAILURE, answer.describe())
        answer = client.request(lambda invoke_id: wiretest.reinitialize_device_request(
            invoke_id, wiretest.REINITIALIZE_WARMSTART, "wrong"), args.port, timeout=2.0)
        record("When it fails: ReinitializeDevice, wrong password -> SECURITY / PASSWORD_FAILURE",
               answer.error == SECURITY_PASSWORD_FAILURE, answer.describe())
        answer = dcc(client, args.port, DCC_DISABLE, PASSWORD)
        record("When it fails: DISABLE (deprecated), right password -> SERVICES / SERVICE_REQUEST_DENIED",
               answer.error == SERVICES_SERVICE_REQUEST_DENIED, answer.describe())
        record("... and after the refusals the device still answers a ReadProperty", answers(client, args.port))

        # 2. Disable initiation: still answering.
        answer = dcc(client, args.port, alarm.DCC_DISABLE_INITIATION, PASSWORD)
        record("DISABLE_INITIATION with the right password -> SimpleACK", answer.ok, answer.describe())
        record("... the console shows the request",
               "DeviceCommunicationControl: disable-initiation" in example.output())
        record("... a ReadProperty is still answered", answers(client, args.port))
        record("... a Who-Is is still answered with an I-Am (cl. 16.1.2 exempts it)",
               who_is(client, args.port) is not None)

        # 3. Enable.
        answer = dcc(client, args.port, alarm.DCC_ENABLE, PASSWORD)
        record("ENABLE with the right password -> SimpleACK", answer.ok, answer.describe())
        record("... the console shows the request", "DeviceCommunicationControl: enable" in example.output())
        record("... and the device answers a ReadProperty", answers(client, args.port))
    finally:
        example.stop()
        if not all(wiretest.results.RESULTS):
            example.keep_log()


def without_password(args, client):
    example = wiretest.start(args.exe, ["--port", args.port], "B-AACC")
    try:
        answer = dcc(client, args.port, alarm.DCC_ENABLE)
        record("Started without --dcc-password: ENABLE with no password -> SimpleACK (none required)",
               answer.ok, answer.describe())
    finally:
        example.stop()
        if not all(wiretest.results.RESULTS):
            example.keep_log()


def main():
    args = parser().parse_args()
    client = wiretest.Client(retries=1)
    try:
        with_password(args, client)
        without_password(args, client)
    finally:
        client.close()
    return summary()


if __name__ == "__main__":
    sys.exit(main())
