# Build 43 — Re-arm invincibility-song stop while Super is active

## Why this change was made

The user confirmed that Build 42 still allowed invincibility music to play after Super activation. That means the earlier dispatch-boundary interception was not sufficient in the user's runtime. This revision adds a second, persistent guard: while this mod's Super state is active, the pre-frame hook re-arms the existing ROM-signature-checked M4A `m4aSongNumStop(28)` trampoline every frame. It also continues clearing the music manager's pending request byte and retains the song-start interception and tempo normalization.

## Gameplay preservation

This does not clear `Player.itemEffect`, invincibility/contact-destroy flags, or invulnerability timers. It does not globally mute audio. It targets only song ID 28 and retains the CPU context-preserving trampoline.

## Verification

- Unit test verifies pre-frame re-arms the targeted stop while Super is active.
- Unit test verifies pending music-manager request byte is cleared while player invincibility and speed bits remain set.
- This is not yet a live in-game audio confirmation; that still requires running the packaged build with the user's ROM. The next decisive test is to activate Super while invincibility music is already playing, then collect an invincibility monitor during Super and confirm stage music remains normal while stars/contact destruction continue.
