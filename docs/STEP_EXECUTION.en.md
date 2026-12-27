# Desktop focus and step execution regression

Version 3.0.2 was tested against an existing NX2612 UI session. The native window thread was 3292.

## Behavior

NX remains open, responsive and restored while another application may cover it. Normal tool calls preserve desktop focus. An explicit nx_status(focus_once=true) requests activation once during a connection test and clears a leftover always-on-top flag.

Each write checks the NX process, window thread and Work/Display part identity. The server regenerates the view, reads the topology counts and persists a step receipt. The client presents that result and acknowledges it with nx_step before the next write. A model changed after read-back requires inspection of nx_step status and explicit acknowledgement of its fresh state_revision. Recovering an interrupted receipt also requires a fresh revision and a subsequent acknowledgement.

Journal review rejects repeated Builder commits and background thread/process imports. The execution wrapper rolls back a journal that creates multiple features. Fixed compound tools can contain several native features within one logical operation.

## Measured results

- Three separate writes produced body counts of 1, 2 and 3.
- Three writes submitted before acknowledgement were rejected without adding a body.
- A negative cylinder diameter retained NX error rc=670087 and rolled back to the previous topology counts.
- The foreground HWND stayed unchanged during each modeling write while the test window covered NX.
- NX's WS_EX_TOPMOST flag was clear.
- Read-back ran on the NX window thread with matching Work/Display parts and successful view refresh.
- The original work part was restored.

The first run failed its covered-window assertion because the test window had not taken foreground focus. That failed record is retained. After correcting test-window activation, the second run passed all checks.

The raw per-call record is [step_focus_20261227_173740.json](evidence/step_focus_20261227_173740.json). Reproduce it with the following command.

```powershell
python -B scripts/run_live_step_check.py --run
```

The runner creates an ordinary foreground test window, exercises the existing interactive NX process and restores the original work part afterward.

## Scope

This test covers three modeling steps and one negative case. A fixed ring operation internally creates two cylinders and a Boolean feature in one logical step. Native operations perform their internal geometry calculation within NX.

Independent sample parts, three identical-input repetitions, geometry hashes after rollback, additional license/material combinations, the full detail-feature family and this version's NX2512 UI regression remain pending. state_revision tracks structural and expression changes for receipt acknowledgement.

The older live_acceptance_20261227_162000.json report reused block evidence for multiple cases, lacked repetition/hash evidence and used server version 2.3.0. It is marked partial_historical and its earlier complete-acceptance claim is withdrawn.
