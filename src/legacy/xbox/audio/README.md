# legacy_xbox_audio: the audio processor and AC97

A model of the console's sound hardware, over NUE's mixer. DirectSound is part of the game: what arrives here are registers, voice records and the programs of two
DSPs. Option `NUE_WITH_LEGACY_XBOX_AUDIO`, target `nue::legacy_xbox_audio`; it needs neither the bridge nor the kernel.

## Coverage

Missing: everything but the interface.
