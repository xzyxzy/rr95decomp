# Serial modem commands and timer

[SERIALMODEM.CPP](../../../src/SERIALMODEM.CPP) reconstructs ten nonvirtual modem methods and two free functions from the anniversary executable. They exchange commands, parse responses, manage auto-answer and handle timeouts. Retail retains the same `0x178`-byte serial object layout and `OK\r` response text, but none of these twelve procedures. The methods add no fields or vtable.

## Why the timer has no retail address

In the anniversary image the timer is at `0x005d5188`, next to the serial pointer. In retail the serial pointer is at `0x00497650`, but the next word (`0x00497654`) is live MIDI state. The anniversary layout does not give the timer a retail address.

[MODEMTICK.C](../../../src/common/MODEMTICK.C) instead defines a four-byte C common symbol that LINK can discard when nothing uses it. That is a reconstruction choice, not a recovered storage class. The timer declaration also matters to VC4: the complete [serial interface](../../../src/SERIAL.H) preserves the existing connection wrappers' register choices without modifying their bodies.

## What the verifier checks

The [verifier](verify.py) compares **5,400 paired cases**: return values, queue and object bytes, timer state, and ordered I/O and time events. Both sides use test I/O and time; no serial device is opened. An inclusive response-end test and a timeout that waits one extra poll must each produce a mismatch.

The full and modem-free links differ only in `.reloc`'s virtual-size field: **19 [sizing contributions](../../../docs/PE_RELOC_RESERVATION.md)** in `SERIALMODEM.obj`. Neither the code, its private literals nor the timer survives. The paired cases establish behavior, not a VC4 byte match against the modern procedures.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/modem/verify.py --link-proof
```

Report: `build/modem-check/result.json`.
