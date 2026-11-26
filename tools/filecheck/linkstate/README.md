# Link-state and transfer-progress accessors

The anniversary executable retains six accessors absent from retail. Four in [NETHANDSHAKE.C](../../../src/NETHANDSHAKE.C) read the last peer hello ID, set the hello frame ID, set a client's network flag or test whether client 0 is in state 2. Two in [NETACK.C](../../../src/NETACK.C) report received and unconfirmed data sizes. The data they access survives in retail; the six routines do not.

## Direct store or helper call?

`SetHelloFrameId` is the one source choice that changes the relocation count. After copying the ID, the anniversary body stores zero to `g_adwLinkState[0]`. That could represent a direct assignment **or** an inlined `ClearNetworkFlag(0)`. Retail's surviving code calls the helper to clear a flag; it does not preserve this setter to settle the question.

The reconstruction uses the direct store. VC4 gives it two absolute references, bringing the family to **10** rather than **9** with the call. Both spellings behave alike. The direct store is an accepted reconstruction, not proof of the original spelling.

## What the verifier checks

The [verifier](verify.py) compares **87,040 paired cases** using the same initial state for all eight globals. It checks the results of the non-void routines, all 2,800 bytes of state, and stack and register preservation. The cases cover clients 0–7 and accesses within the 128-entry ring table, not arbitrary indexes. Nine incorrect variants must disagree.

The isolated link adds five [sizing contributions](../../../docs/PE_RELOC_RESERVATION.md) in each object. No accessor, new storage or literal survives; the public symbols keep their addresses. This is a behavioral and link check, not a claim that all six bodies match the anniversary instructions.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/linkstate/verify.py --link-proof
```

Report: `build/linkstate-check/result.json`.
