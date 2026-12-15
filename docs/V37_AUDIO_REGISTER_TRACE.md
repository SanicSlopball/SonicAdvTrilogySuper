# Build 37 — Audio register write tracing

The supplied v36 trace successfully located the live player at `0x03005A20` and showed `itemEffect=0x06`, with nine ROM instruction sites reading the byte. That confirms the invincibility/contact-destroy and speed flags are simultaneously active, but read-site counts alone do not identify the tempo or music request.

Build 37 extends the existing opt-in `--trace-super-audio` diagnostic to record unique ROM-PC / sound-register pairs for writes to GBA sound-channel registers, timer registers, and DMA control registers while Super is active. FIFO sample writes are excluded to avoid high-volume noise. The trace records hit counts and the last written value.

This is diagnostic only: no effect bits, music state, timers, or sound-driver behavior are changed. The goal is to identify the actual audio path before making a narrow fix that preserves movement speed and contact immunity.

## Verification limits

Automated unit tests exercise the new trace de-duplication. A live run with the user's ROM is still required to map the writes to the audible tempo/music symptom.
