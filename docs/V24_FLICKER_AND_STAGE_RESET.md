# v24 — Flicker suppression and stage reset

- Keeps the Super contact-destroy and speed effect bits refreshed.
- Clears the stock player invulnerability/invincibility timers while Super is active; those timers drive the normal flashing presentation. The intended visual result is the gold palette only.
- Retains the 15-frame end countdown for the source-defined goal-reached movement flag and `CHARSTATE_ACT_CLEAR_B`.
- If the ordinary SA1 player object can no longer be located while Super is active, clears the mod state and palette override immediately. This is a defensive transition fallback for entry to the Special Stage, whose player uses a separate task/layout.

Verification: standalone tests cover the timer/effect combination and existing goal/boss countdown helpers. The Special Stage and actual sprite visibility still require live gameplay verification; the no-player fallback can also deactivate during other scenes that temporarily remove the regular player object.
