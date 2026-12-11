# Audio Render Invariants & Musical Precedence

## Thread-Safety & Lifetime Invariants

- **Single active lane**: `prepare_score_audio` acquires `EngineAudio::State::render_active`; `~PreparedAudioRender` tears down the session before releasing it. Concurrent `prepare_audio`/`render_audio` returns `ErrorCode::RESOURCE_LIMIT`.
- **Owner-thread teardown order**: `PreparedAudio` borrows `EngineState` without owning it so `~EngineState` never runs off the owner thread. Every `PreparedAudio` must be destroyed before the last `Engine`/`Document`, or teardown aborts.
- **FluidSynth `NO_THREADS` contract**: SoundFont/sample loads, preset selection, and synth creation run strictly on the owner thread during setup. `FluidTrack` refuses `PROGRAM_CHANGE` while `PLAYING_OFFLINE`. Workers share the cached defsfont safely only because sample voice refcounts are atomic and tracks pin legato mode 0.
- **Bit-identical parallel FP state**: Synthesis and encoder workers inherit the render's pinned FTZ/DAZ + rounding mode via `ScopedDenormalGuard::RenderModePin` / `WorkerScope`, and mix tracks in fixed ascending track-index order into disjoint buffers.
- **Cancellation ownership**: Only the driving thread (owner during `prepare_audio`/`render_audio`; caller during `PreparedAudio::run`) invokes the non-owning `FnRef<bool()>` cancellation predicate; workers and the encoder thread observe only stop flags. Cancellation or callback exception removes any partial intermediate file before returning `ErrorCode::CANCELLED` or rethrowing.
- **Windows allocation probe caveat**: When using `playback_counting_probe`, ordinary `new` also invokes hooked `malloc` — do not add `new` and `malloc` (`malloc + calloc + aligned_new` counts new allocation attempts; report `realloc` separately).

## Deliberate Musical Precedence Rules

1. **Articulation precedence**: Arpeggios (`ARPEGGIO*`) take highest precedence over ornaments and tremolos; unlisted articulations follow ascending `ArticulationType` enum order.
2. **Grace note "share half"**: Pre-grace and post-grace groups on a chord shrink proportionally so their combined duration never exceeds half of the principal chord duration.
3. **Bend collision ordering**: Overlapping pitch bends/resets at identical timestamps emit in ascending `ArticulationType` enum order (later MIDI event wins).
4. **Program choice (technique over timbre)**: `SNAP_PIZZICATO` > `PIZZICATO` > `SLAP` > `POP` > `HARMONIC` > `PALM_MUTE` > `MUTE` > `JAZZ_TONE` > `DISTORTION` > `OVERDRIVE`, then ascending enum order.
5. **Competing apply-to-all sound flags**: On a segment targeting the same unflagged staff, insertion order wins (first flag encountered).
