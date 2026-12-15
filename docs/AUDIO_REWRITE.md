# Audio rewrite (modelled on mGBA)

Reference: mGBA `src/gba/audio.c` and `src/gb/audio.c` (GBA style), built locally as a harness that dumps its audio for the
same ROM + input script, compared with this runtime's `SA_WAV` output.

Bugs found and fixed in `runtime/apu.c`:
* **Stuck tone**: the wave channel (PSG 3) never stopped. Games stop it by clearing SOUND3CNT_L bit 7; the old code only read
  that bit at trigger time. After a jingle a constant buzz (RMS ~5300, DC -6000) played forever. Now NR30, NRx2 DAC-off,
  length counters and sweep overflow all stop their channel immediately, and SOUNDCNT_X reflects channel status.
* **Registers only latched on trigger**: frequency, duty, volume and noise parameters now update live (pitch bends and
  vibrato on PSG notes were ignored).
* **PSG was bipolar (+-1)**; hardware/mGBA is unipolar (volume x 0/1). Output now uses mGBA's integer mix:
  PSG sum<<3 x (1+vol) >> (4-PSGvol); DirectSound (s8<<2)>>(!full); SOUNDBIAS clamp; x48 scale.
  A ~5 Hz DC blocker removes the unipolar offset (disable with `SA_NODC=1` for comparisons).
* Envelope / sweep / length / frame-sequencer behaviour ported from mGBA (incl. AGB envelope reload, length-clock quirk,
  noise LFSR 15/7-bit, wave 32/64 sample + bank select + 25/50/75/100% volume).
* Internal mix rate is 65536 Hz (M4A programs SOUNDBIAS for that) averaged to the 32768 Hz stream.
* **Frontend**: the old "speed up the sample clock 0.45%" hack plus zero-fill underruns caused pitch error and clicks.
  The SDL callback now uses `apu_read_resampled`, a linear resampler with dynamic rate control on the ring fill level.

Measured vs mGBA (SA1/SA2/SA3/SP, cold boot, same input script): per-second RMS and DC match within a few percent, and
band energy (50 Hz - 16 kHz) over a 5 s gameplay-music window matches within 0.3 dB. A short jingle correlates 0.98
with mGBA after alignment. Not yet verified by ear in the SDL build.

Env vars (headless): `SA_WAV=file`, `SA_EXACT=1` (no sample-clock speed-up), `SA_RESAMP=1` (use the frontend resampler),
`SA_APUDBG=1` (dump channel state at exit).

## Widescreen object/background follow-ups
- Sprites now carry their true (unwrapped) OAM Y from the OAM builder through the IWRAM->IWRAM and ->OAM copies, so objects
  that alias across the 8-bit Y wrap (spikes in the sky) are no longer drawn in the extra top/bottom bands.
- Static non-streamed backgrounds are tiled, or reflected about their used width when row-wise seam detection says the art does not wrap.
- Known limit: object spawn/despawn windows are the games' own, so some pop-in remains near level edges.
