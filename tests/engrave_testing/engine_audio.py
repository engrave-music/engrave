from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import traceback
from collections import Counter
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Any

import numpy as np
import soundfile as sf

from engrave_testing.make_sine_soundfont import generate_sine_soundfont
from engrave_testing.paths import REPO_ROOT


def find_probe_binary(bin_dir: Path | None) -> Path:
    candidates = []
    if bin_dir:
        candidates.extend(
            [
                bin_dir / "engine_audio_probe.exe",
                bin_dir / "engine_audio_probe",
            ]
        )
    candidates.extend(
        [
            REPO_ROOT / "build" / "gate-release" / "engine_audio_probe.exe",
            REPO_ROOT / "build" / "gate-release" / "engine_audio_probe",
            REPO_ROOT / "build" / "release" / "engine_audio_probe.exe",
            REPO_ROOT / "build" / "release" / "engine_audio_probe",
            REPO_ROOT / "build" / "windows" / "engine_audio_probe.exe",
            REPO_ROOT / "build" / "linux" / "engine_audio_probe",
        ]
    )
    for c in candidates:
        if c.is_file():
            return c.resolve()
    raise FileNotFoundError(f"engine_audio_probe binary not found in {bin_dir} or standard build dirs")


def probe_env() -> dict[str, str]:
    return os.environ.copy()


def run_probe(
    probe_bin: Path,
    assets: Path,
    soundfont: Path,
    score: Path,
    out_path: Path,
    extra_args: list[str] | None = None,
) -> dict[str, Any]:
    cmd = [
        str(probe_bin),
        str(assets.resolve()),
        str(soundfont.resolve()),
        str(score.resolve()),
        str(out_path.resolve()),
    ]
    if extra_args:
        cmd.extend(extra_args)

    proc = subprocess.run(
        cmd,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        env=probe_env(),
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"engine_audio_probe exited {proc.returncode}:\nStdout:\n{proc.stdout}\nStderr:\n{proc.stderr}"
        )
    try:
        return json.loads(proc.stdout)
    except json.JSONDecodeError as err:
        raise RuntimeError(
            f"Failed to parse engine_audio_probe JSON:\nStdout:\n{proc.stdout}\nStderr:\n{proc.stderr}"
        ) from err


def golden_platform() -> str:
    return "windows" if sys.platform.startswith("win") else "linux"


def decode_audio(path: Path) -> tuple[np.ndarray, int]:
    audio, rate = sf.read(str(path), always_2d=True)
    assert audio.size > 0, f"{path} decoded to no audio"
    assert np.isfinite(audio).all(), f"{path} decoded audio contains NaN or Inf"
    assert audio.shape[1] == 2, f"{path} decoded channels != 2: {audio.shape[1]}"
    return audio, int(rate)


SINE_ONSET_MAX_FRAMES = 86

SINE_ONSET_REFERENCE_RATE = 44100

SINE_PITCH_MAX_CENTS = 0.80

SINE_LEVEL_VELOCITY = 80

SINE_LEVEL_RMS = 0.1751

SINE_LEVEL_RMS_RELATIVE_TOLERANCE = 0.02

DECODED_RATE = {"wav": 44100, "flac": 44100, "ogg": 48000, "mp3": 44100}

DECODED_DURATION_TOLERANCE = {
    "wav": 0.001,
    "flac": 0.001,
    "ogg": 0.05,
    "mp3": 0.15,
}


class AudioCheckPending(Exception):
    """A required check cannot yet be completed."""


def run_audio_checks(
    checks: list[tuple[str, Callable[[], None]]],
    evidence: dict[str, Any],
) -> int:
    results: dict[str, dict[str, str]] = {}
    for name, check in checks:
        try:
            check()
        except AudioCheckPending as err:
            results[name] = {"status": "pending", "reason": str(err)}
            print(f"  {name}: PENDING: {err}")
        except Exception as err:
            results[name] = {
                "status": "failed",
                "reason": f"{type(err).__name__}: {err}",
            }
            print(f"  {name}: FAILED: {type(err).__name__}: {err}")
            traceback.print_exc(file=sys.stdout)
        else:
            results[name] = {"status": "passed"}

    statuses = {item["status"] for item in results.values()}
    status = "failed" if "failed" in statuses else "pending" if "pending" in statuses else "passed"
    evidence["checks"] = results
    evidence["status"] = status
    print("\nengine_audio check summary:")
    for name, result in results.items():
        detail = f": {result['reason']}" if "reason" in result else ""
        print(f"  {name}: {result['status'].upper()}{detail}")
    print(f"  overall: {status.upper()}")
    return {"passed": 0, "failed": 1, "pending": 2}[status]


def check_sine_onset(onset_idx: int, expected_t: float, sr: int, midi_pitch: int) -> float:
    offset_frames = abs(onset_idx - expected_t * sr)
    diff_ms = offset_frames * 1000.0 / sr
    assert offset_frames * SINE_ONSET_REFERENCE_RATE <= SINE_ONSET_MAX_FRAMES * sr, (
        f"Pitch {midi_pitch} onset error {diff_ms:.9f} ms exceeds "
        f"{SINE_ONSET_MAX_FRAMES}/{SINE_ONSET_REFERENCE_RATE} s "
        f"(detected {onset_idx / sr:.6f}s, expected {expected_t:.6f}s)"
    )
    return diff_ms


def check_sine_pitch(cents_diff: float, midi_pitch: int, detected_freq: float, expected_freq: float) -> None:
    assert cents_diff <= SINE_PITCH_MAX_CENTS, (
        f"Pitch {midi_pitch} frequency error {cents_diff:.9f} cents exceeds "
        f"{SINE_PITCH_MAX_CENTS:.2f} cent tolerance "
        f"(detected {detected_freq:.3f} Hz, expected {expected_freq:.3f} Hz)"
    )


def test_sine_threshold_mutations() -> None:
    # The reference onset and the exact pitch limit must pass; the old 5 ms / 1 cent
    # limits would also have accepted the two mutations, which must now fail.
    check_sine_onset(86, 0.0, 44100, 64)
    check_sine_pitch(0.80, 60, 261.5, 261.6)
    mutations = (
        ("88-sample onset", lambda: check_sine_onset(88, 0.0, 44100, 64)),
        ("0.90-cent pitch", lambda: check_sine_pitch(0.90, 60, 261.5, 261.6)),
    )
    for name, mutation in mutations:
        try:
            mutation()
        except AssertionError:
            pass
        else:
            raise AssertionError(f"Sine threshold mutation was not rejected: {name}")
    print("  Sine threshold mutations PASSED: 88-sample onset and 0.90-cent pitch rejected")


def test_pitch_onset_and_level(
    probe_bin: Path,
    assets: Path,
    out_dir: Path,
    evidence: dict[str, Any],
) -> None:
    print("[1/3] Testing pitch, onset and sine SoundFont output level...")
    sine_sf2 = REPO_ROOT / "tests/data/engine_audio" / "sine.sf2"
    if not sine_sf2.is_file():
        generate_sine_soundfont(sine_sf2)

    score_path = REPO_ROOT / "tests/data/engine_audio" / "pitch_test.musicxml"
    if not score_path.is_file():
        raise FileNotFoundError(f"Missing pitch test score: {score_path}")

    out_wav = out_dir / "pitch_test.wav"
    if out_wav.exists():
        out_wav.unlink()

    result = run_probe(probe_bin, assets, sine_sf2, score_path, out_wav)
    assert result.get("ok") is True, f"Probe render failed: {result}"
    assert out_wav.is_file() and out_wav.stat().st_size > 0, "Rendered wav is missing or empty"

    audio, sr = decode_audio(out_wav)
    mono = audio.mean(axis=1)

    expected_notes = [
        (0.0, 60),  # C4
        (1.0, 64),  # E4
        (2.0, 67),  # G4
        (3.0, 69),  # A4 = 440 Hz
    ]

    onset_results = []
    pitch_results = []

    for expected_t, midi_pitch in expected_notes:
        search_start = max(0, int((expected_t - 0.05) * sr))
        search_end = min(len(mono), int((expected_t + 0.10) * sr))
        onset_idx = None
        for i in range(search_start, search_end):
            if abs(mono[i]) > 0.05:
                onset_idx = i
                break
        assert onset_idx is not None, f"Onset not detected for pitch {midi_pitch} around t={expected_t}s"
        detected_t = onset_idx / sr
        diff_ms = check_sine_onset(onset_idx, expected_t, sr, midi_pitch)
        onset_results.append(
            {
                "pitch": midi_pitch,
                "expected_sec": expected_t,
                "detected_sec": detected_t,
                "onset_frame": onset_idx,
                "sample_rate": sr,
                "diff_ms": diff_ms,
            }
        )

        # Frequency analysis in steady state [expected_t + 0.1, expected_t + 0.4]
        t0 = int((expected_t + 0.10) * sr)
        t1 = int((expected_t + 0.40) * sr)
        segment = mono[t0:t1]
        win = np.hanning(len(segment))
        spec = np.abs(np.fft.rfft(segment * win))
        freqs = np.fft.rfftfreq(len(segment), 1.0 / sr)
        k = int(np.argmax(spec))
        if 0 < k < len(spec) - 1:
            alpha = spec[k - 1]
            beta = spec[k]
            gamma = spec[k + 1]
            p = 0.5 * (alpha - gamma) / (alpha - 2.0 * beta + gamma)
            detected_freq = freqs[k] + p * (freqs[1] - freqs[0])
        else:
            detected_freq = freqs[k]

        expected_freq = 440.0 * (2.0 ** ((midi_pitch - 69) / 12.0))
        cents_diff = float(abs(1200.0 * np.log2(detected_freq / expected_freq)))
        check_sine_pitch(cents_diff, midi_pitch, detected_freq, expected_freq)
        pitch_results.append(
            {
                "pitch": midi_pitch,
                "expected_hz": expected_freq,
                "detected_hz": float(detected_freq),
                "cents_diff": cents_diff,
            }
        )

    # Output level: one explicit mf note at C4. The captured events must show
    # the documented dynamic mapping, then the steady-state RMS must match.
    level_score = REPO_ROOT / "tests/data/engine_audio" / "level_test.musicxml"
    assert level_score.is_file(), f"Missing level test score: {level_score}"
    level_wav = out_dir / "level_test.wav"
    if level_wav.exists():
        level_wav.unlink()
    level_result = run_probe(probe_bin, assets, sine_sf2, level_score, level_wav, ["--midi-events"])
    assert level_result.get("ok") is True, f"Level probe render failed: {level_result}"

    level_events = level_result.get("midiEvents", [])
    note_ons = [event for event in level_events if event.get("opcode") == "Opcode::NoteOn"]
    assert len(note_ons) == 1, f"Expected exactly one NoteOn in level_test, got {note_ons}"
    assert note_ons[0].get("note") == 60, note_ons[0]
    assert note_ons[0].get("velocity") == SINE_LEVEL_VELOCITY, (
        f"mf should map to velocity {SINE_LEVEL_VELOCITY}, got {note_ons[0]}"
    )

    level_audio, level_sr = decode_audio(level_wav)
    level_window = level_audio[int(0.10 * level_sr) : int(0.40 * level_sr)]
    level_rms = float(np.sqrt(np.mean(level_window**2)))
    level_relative = abs(level_rms - SINE_LEVEL_RMS) / SINE_LEVEL_RMS
    assert level_relative <= SINE_LEVEL_RMS_RELATIVE_TOLERANCE, (
        f"Sine mf RMS {level_rms:.5f} differs from measured {SINE_LEVEL_RMS:.5f} by "
        f"{level_relative * 100:.2f}% (tolerance {SINE_LEVEL_RMS_RELATIVE_TOLERANCE * 100:.1f}%)"
    )

    evidence["pitch_and_onset"] = {
        "status": "passed",
        "onset_limit_ms": SINE_ONSET_MAX_FRAMES * 1000.0 / SINE_ONSET_REFERENCE_RATE,
        "pitch_limit_cents": SINE_PITCH_MAX_CENTS,
        "onsets": onset_results,
        "pitches": pitch_results,
    }
    evidence["sine_level"] = {
        "status": "passed",
        "dynamic": "mf",
        "velocity": SINE_LEVEL_VELOCITY,
        "measured_rms": round(level_rms, 5),
        "expected_rms": SINE_LEVEL_RMS,
        "relative_tolerance": SINE_LEVEL_RMS_RELATIVE_TOLERANCE,
    }
    print(
        f"  Pitch and onset tests PASSED: max onset diff = "
        f"{max(r['diff_ms'] for r in onset_results):.9f} ms "
        f"(<= {SINE_ONSET_MAX_FRAMES}/{SINE_ONSET_REFERENCE_RATE} s), max pitch diff = "
        f"{max(r['cents_diff'] for r in pitch_results):.9f} cents (<= {SINE_PITCH_MAX_CENTS:.2f} cent)"
    )
    print(
        f"  Sine level PASSED: mf RMS {level_rms:.5f} vs {SINE_LEVEL_RMS:.5f} "
        f"({level_relative * 100:.2f}% <= {SINE_LEVEL_RMS_RELATIVE_TOLERANCE * 100:.1f}%)"
    )


def midi_fixtures() -> list[tuple[str, Path]]:
    return [
        ("evening", REPO_ROOT / "tests/data/inputs" / "evening.musicxml"),
        (
            "hairpins_and_repeats",
            REPO_ROOT / "tests/data/inputs" / "golden" / "hairpins_and_repeats.mscx",
        ),
        ("pedal", REPO_ROOT / "tests/data/inputs" / "golden" / "pedal.mscx"),
        ("bend.gp", REPO_ROOT / "tests/data/inputs" / "golden" / "bend.gp"),
        ("repeat70", REPO_ROOT / "tests/data/inputs" / "golden" / "repeat70.mscx"),
    ]


def midi_golden_file(name: str, golden_dir: Path) -> Path:
    platform_file = golden_dir / golden_platform() / f"{name}.json"
    if platform_file.is_file():
        return platform_file
    return golden_dir / f"{name}.json"


CC_EXPRESSION = 11

NATURAL_EXPRESSION_LEVEL = 64

SND_FALLBACK_VELOCITY = 64

MIDI_ACCEPTED_RULES: dict[str, dict[str, Any]] = {
    "evening": {
        "reference_sha256": "1e81e3a06b59c6505be90e4003dea2eaa92bd5c42248d6990985a8cc60dc2088",
        # 4.7.6: 313 events (140 NoteOn, 140 NoteOff, 3 PitchBend, 24 CC11, 3 CC64,
        # 3 CC123); 5.0: 295 (24 -> 6 CC11, 76 SND NoteOn velocities -> 64).
        "reference_event_total": 313,
        "expected_event_total": 295,
        "expected_class_totals": {
            "NoteOn": 140,
            "NoteOff": 140,
            "PitchBend": 3,
            "CC11": 6,
            "CC64": 3,
            "CC123": 3,
        },
        "snd_channels": (0, 2),
        "no_dynamics_curve_channels": (),
        "cc11_duplicate_collapse": 18,
        "cc11_natural_no_curve": 0,
        "noteon_velocity_changes": 76,
        "noteon_velocity_remap": {(59, 64): 2, (62, 64): 37, (65, 64): 37},
    },
    "hairpins_and_repeats": {
        "reference_sha256": "ad51523b9ed0b349bb86fe9809bae17be6e9e588124d920d85c851ad53941001",
        "reference_event_total": 35,
        "expected_event_total": 35,
        "expected_class_totals": {
            "NoteOn": 16,
            "NoteOff": 16,
            "PitchBend": 1,
            "CC64": 1,
            "CC123": 1,
        },
        "snd_channels": (),
        "no_dynamics_curve_channels": (),
        "cc11_duplicate_collapse": 0,
        "cc11_natural_no_curve": 0,
        "noteon_velocity_changes": 0,
        "noteon_velocity_remap": {},
    },
    "pedal": {
        "reference_sha256": "cd932ed9f7b909d8eb404d48d8eee338df76cb247871cb6b29ccdbea4d40bbd4",
        # 4.7.6: 55 events (18 NoteOn, 18 NoteOff, 1 PitchBend, 8 CC11, 9 CC64,
        # 1 CC123); 5.0: 47 (the 8 natural-level CC11 events of the no-curve piano
        # track are out of band). Velocities and every other event are unchanged.
        "reference_event_total": 55,
        "expected_event_total": 47,
        "expected_class_totals": {
            "NoteOn": 18,
            "NoteOff": 18,
            "PitchBend": 1,
            "CC64": 9,
            "CC123": 1,
        },
        "snd_channels": (),
        "no_dynamics_curve_channels": (1,),
        "cc11_duplicate_collapse": 0,
        "cc11_natural_no_curve": 8,
        "noteon_velocity_changes": 0,
        "noteon_velocity_remap": {},
    },
    "bend.gp": {
        "reference_sha256": "12eb4328d9941b9fe04ab265b6ca351dab147fa27abbf279561e1b1c7cfa43d8",
        "reference_event_total": 373,
        "expected_event_total": 373,
        "expected_class_totals": {
            "NoteOn": 6,
            "NoteOff": 6,
            "PitchBend": 359,
            "CC64": 1,
            "CC123": 1,
        },
        "snd_channels": (),
        "no_dynamics_curve_channels": (),
        "cc11_duplicate_collapse": 0,
        "cc11_natural_no_curve": 0,
        "noteon_velocity_changes": 0,
        "noteon_velocity_remap": {},
    },
    "repeat70": {
        "reference_sha256": "20e63965d78db755fff65e1683c7306e81ae9f801e0d307f44bdfd8ded2f1447",
        "reference_event_total": 15,
        "expected_event_total": 15,
        "expected_class_totals": {
            "NoteOn": 6,
            "NoteOff": 6,
            "PitchBend": 1,
            "CC64": 1,
            "CC123": 1,
        },
        "snd_channels": (),
        "no_dynamics_curve_channels": (),
        "cc11_duplicate_collapse": 0,
        "cc11_natural_no_curve": 0,
        "noteon_velocity_changes": 0,
        "noteon_velocity_remap": {},
    },
}


def midi_event_class(event: dict[str, Any]) -> str:
    opcode = str(event["opcode"]).rsplit("::", 1)[-1]
    if opcode == "ControlChange":
        return f"CC{event['index']}"
    return opcode


def midi_class_totals(events: list[dict[str, Any]]) -> dict[str, int]:
    return dict(sorted(Counter(midi_event_class(event) for event in events).items()))


def predict_50_midi_events(
    name: str, reference_events: list[dict[str, Any]]
) -> tuple[list[dict[str, Any]], dict[str, Any]]:
    """Derive the expected 5.0 stream from the 4.7.6 reference (rules above)."""
    rule = MIDI_ACCEPTED_RULES[name]
    seen_cc11: dict[tuple[Any, Any, Any], dict[str, Any]] = {}
    predicted: list[dict[str, Any]] = []
    duplicates = 0
    natural_level = 0
    velocity_remap: Counter[tuple[Any, Any]] = Counter()

    for reference_event in reference_events:
        event = dict(reference_event)
        event_class = midi_event_class(event)
        if event_class == f"CC{CC_EXPRESSION}":
            if event["channel"] in rule["no_dynamics_curve_channels"]:
                assert event["frame"] == 0 and event["data"] == NATURAL_EXPRESSION_LEVEL, (
                    f"{name}: pinned no-dynamics channel {event['channel']} has a non-natural "
                    f"CC11 event {reference_event}; the accepted rule only covers the initial "
                    "natural level, so this fixture needs a new reviewed rule"
                )
                natural_level += 1
                continue
            key = (event["frame"], event["channel"], event["data"])
            if key in seen_cc11:
                assert event == seen_cc11[key], (
                    f"{name}: CC11 events at {key} differ in other fields; only exact duplicates may be collapsed"
                )
                duplicates += 1
                continue
            seen_cc11[key] = event
        elif event_class == "NoteOn" and event["channel"] in rule["snd_channels"]:
            if event["velocity"] != SND_FALLBACK_VELOCITY:
                velocity_remap[(event["velocity"], SND_FALLBACK_VELOCITY)] += 1
                event["velocity"] = SND_FALLBACK_VELOCITY
        predicted.append(event)

    stats = {
        "cc11_duplicate_collapse": duplicates,
        "cc11_natural_no_curve": natural_level,
        "noteon_velocity_changes": sum(velocity_remap.values()),
        "noteon_velocity_remap": dict(velocity_remap),
    }
    return predicted, stats


def describe_event_difference(actual: list[dict[str, Any]], expected: list[dict[str, Any]]) -> str:
    for index, (actual_event, expected_event) in enumerate(zip(actual, expected)):
        if actual_event != expected_event:
            return f"event {index} is {actual_event}, expected {expected_event}"
    if len(actual) > len(expected):
        return f"unexpected extra event {len(expected)}: {actual[len(expected)]}"
    if len(actual) < len(expected):
        return f"missing event {len(actual)}: {expected[len(actual)]}"
    return "no difference"


def check_midi_stream_against_reference(
    name: str,
    golden: dict[str, Any],
    actual_events: list[dict[str, Any]],
    actual_total: Any,
    truncated: Any,
) -> dict[str, Any]:
    """Assert the 5.0 stream is the 4.7.6 reference plus only the pinned differences."""
    rule = MIDI_ACCEPTED_RULES.get(name)
    assert rule is not None, (
        f"No documented 5.0 accepted-difference rule for MIDI fixture {name}; add a reviewed "
        "entry to MIDI_ACCEPTED_RULES instead of re-baselining the 4.7.6 reference"
    )
    reference_events = golden["events"]
    assert golden["eventTotal"] == len(reference_events) == rule["reference_event_total"], (
        f"MIDI golden for {name} has eventTotal {golden['eventTotal']} and "
        f"{len(reference_events)} stored events, but the audio baseline pins the 4.7.6 reference at "
        f"{rule['reference_event_total']}. Do not re-baseline this file on 5.0 output; "
        "document accepted 5.0 changes in MIDI_ACCEPTED_RULES with an upstream cause"
    )

    predicted_events, stats = predict_50_midi_events(name, reference_events)
    for key in (
        "cc11_duplicate_collapse",
        "cc11_natural_no_curve",
        "noteon_velocity_changes",
    ):
        assert stats[key] == rule[key], (
            f"{name}: accepted-difference count {key} is {stats[key]}, pinned {rule[key]}; "
            "an unexpected playback difference must be reviewed against its upstream cause "
            "before the pin is changed"
        )
    assert stats["noteon_velocity_remap"] == rule["noteon_velocity_remap"], (
        f"{name}: SND velocity remap is {stats['noteon_velocity_remap']}, pinned {rule['noteon_velocity_remap']}"
    )

    expected_total = len(predicted_events)
    assert expected_total == rule["expected_event_total"], (
        f"{name}: accepted rules predict {expected_total} events, pinned {rule['expected_event_total']}"
    )
    class_totals = midi_class_totals(predicted_events)
    assert class_totals == rule["expected_class_totals"], (
        f"{name}: expected per-class totals {class_totals}, pinned {rule['expected_class_totals']}"
    )

    assert isinstance(actual_total, int), f"Probe did not report midiEventTotal for {name}"
    assert actual_total > 0, f"MIDI golden for {name} has no events"
    assert actual_total == expected_total, (
        f"MIDI event total mismatch for {name}: got {actual_total}, expected {expected_total} "
        f"(4.7.6 reference {len(reference_events)} minus the pinned accepted differences)"
    )
    assert truncated is False, f"Probe truncated {name} events"
    assert actual_total == len(actual_events), (
        f"MIDI event count mismatch for {name}: total {actual_total}, printed {len(actual_events)}"
    )
    if actual_events != predicted_events:
        raise AssertionError(
            f"MIDI events (including render-frame offsets) mismatch for {name}: "
            f"{describe_event_difference(actual_events, predicted_events)}. Only the documented "
            "5.0 CC11 and SND-velocity differences are accepted; every other field must match "
            "the 4.7.6 reference exactly"
        )

    return {
        "event_total": actual_total,
        "reference_event_total": len(reference_events),
        "class_totals": class_totals,
        "accepted_differences": {
            "cc11_duplicate_collapse": stats["cc11_duplicate_collapse"],
            "cc11_natural_no_curve": stats["cc11_natural_no_curve"],
            "noteon_velocity_changes": stats["noteon_velocity_changes"],
            "noteon_velocity_remap": {
                f"{old}->{new}": count for (old, new), count in sorted(stats["noteon_velocity_remap"].items())
            },
        },
        "matches_reference_with_accepted_differences": True,
    }


def midi_oracle_negative_controls(name: str, golden: dict[str, Any], actual_events: list[dict[str, Any]]) -> list[str]:
    """Exercise the same comparison used by the lane with deliberately bad streams."""
    rejected = []

    def reject(label: str, mutated: list[dict[str, Any]]) -> None:
        try:
            check_midi_stream_against_reference(name, golden, mutated, len(mutated), False)
        except AssertionError:
            rejected.append(label)
        else:
            raise AssertionError(f"MIDI oracle for {name} accepted mutation {label}")

    for event_class, field in (
        ("NoteOn", "frame"),
        ("NoteOn", "note"),
        ("NoteOn", "velocity"),
        ("NoteOff", "frame"),
        ("PitchBend", "pitchBend"),
        ("CC64", "data"),
    ):
        index = next(
            (i for i, event in enumerate(actual_events) if midi_event_class(event) == event_class),
            None,
        )
        if index is None:
            continue
        mutated = [dict(event) for event in actual_events]
        mutated[index][field] += 1
        reject(f"{event_class}.{field}+1", mutated)

    # In evening the oracle allows exactly 18 duplicate CC11 removals. Remove one
    # further surviving CC11 from a formerly duplicated triple (19 removals), even
    # though it is in the accepted event class: the pinned count must reject it.
    if MIDI_ACCEPTED_RULES[name]["cc11_duplicate_collapse"]:
        reference_cc11 = Counter(
            (event["frame"], event["channel"], event["data"])
            for event in golden["events"]
            if midi_event_class(event) == "CC11"
        )
        index = next(
            i
            for i, event in enumerate(actual_events)
            if midi_event_class(event) == "CC11"
            and reference_cc11[(event["frame"], event["channel"], event["data"])] > 1
        )
        mutated = [dict(event) for event in actual_events]
        mutated.pop(index)
        reject("CC11.extra_removal_beyond_pinned_count", mutated)
    return rejected


def test_midi_event_goldens(
    probe_bin: Path,
    assets: Path,
    soundfont: Path,
    out_dir: Path,
    evidence: dict[str, Any],
) -> None:
    print("[2/3] Testing the 4.7.6 MIDI event reference plus the accepted 5.0 differences...")
    fixtures = midi_fixtures()
    golden_dir = REPO_ROOT / "tests/data/engine_audio" / "midi"
    golden_results = {}

    with ThreadPoolExecutor(max_workers=min(5, os.cpu_count() or 2)) as pool:
        futures = []
        for name, fix_path in fixtures:
            assert fix_path.is_file(), f"Fixture missing: {fix_path}"
            golden_file = midi_golden_file(name, golden_dir)
            assert golden_file.is_file(), f"MIDI golden file missing: {golden_file}"
            tmp_wav = out_dir / f"midi_{name}.wav"
            if tmp_wav.exists():
                tmp_wav.unlink()
            futures.append(pool.submit(run_probe, probe_bin, assets, soundfont, fix_path, tmp_wav, ["--midi-events"]))
        results = [future.result() for future in futures]

    for (name, _fix_path), res in zip(fixtures, results):
        golden_file = midi_golden_file(name, golden_dir)
        tmp_wav = out_dir / f"midi_{name}.wav"
        if tmp_wav.exists():
            tmp_wav.unlink()

        golden = json.loads(golden_file.read_text(encoding="utf-8"))
        assert res.get("ok") is True, f"Probe failed for {name}: {res}"
        assert isinstance(golden, dict) and "events" in golden and "eventTotal" in golden, (
            f"{golden_file} is not a 4.7.6 reference MIDI golden with an exact total"
        )
        assert golden.get("fixture") == name, (
            f"MIDI golden {golden_file} is for fixture {golden.get('fixture')!r}, not {name!r}"
        )
        reference = json.dumps(
            {"eventTotal": golden["eventTotal"], "events": golden["events"]},
            sort_keys=True,
            separators=(",", ":"),
        ).encode("utf-8")
        reference_sha256 = hashlib.sha256(reference).hexdigest()
        assert reference_sha256 == MIDI_ACCEPTED_RULES[name]["reference_sha256"], (
            f"MIDI reference {golden_file} has event SHA-256 {reference_sha256}; expected "
            f"the pinned 4.7.6 events {MIDI_ACCEPTED_RULES[name]['reference_sha256']}"
        )
        events = res.get("midiEvents", [])
        result = check_midi_stream_against_reference(
            name,
            golden,
            events,
            res.get("midiEventTotal"),
            res.get("midiEventsTruncated"),
        )
        result["golden"] = str(golden_file.relative_to(REPO_ROOT))
        result["reference_sha256"] = reference_sha256
        result["negative_controls_rejected"] = midi_oracle_negative_controls(name, golden, events)
        golden_results[name] = result

    evidence["midi_goldens"] = {
        "status": "passed",
        "reference": "4.7.6 events (commit 9a74eb1), not re-baselined for 5.0",
        "accepted_classes": [
            "CC11 duplicates collapsed (a1)",
            "natural-level CC11 on tracks without a dynamics curve removed (a2)",
            "SND NoteOn velocity fallback 64 (b)",
        ],
        "fixtures": golden_results,
    }
    reference_total = sum(item["reference_event_total"] for item in golden_results.values())
    total = sum(item["event_total"] for item in golden_results.values())
    accepted = {
        key: sum(item["accepted_differences"][key] for item in golden_results.values())
        for key in (
            "cc11_duplicate_collapse",
            "cc11_natural_no_curve",
            "noteon_velocity_changes",
        )
    }
    controls = sum(len(item["negative_controls_rejected"]) for item in golden_results.values())
    print(
        f"  MIDI reference PASSED across {len(fixtures)} fixtures: 4.7.6 {reference_total} "
        f"events -> 5.0 {total} events, accepted differences exactly "
        f"{accepted['cc11_duplicate_collapse']} duplicate CC11 + "
        f"{accepted['cc11_natural_no_curve']} natural-level CC11 + "
        f"{accepted['noteon_velocity_changes']} SND velocities; all other fields exact; "
        f"{controls} deliberately mutated events rejected"
    )
    print("  evening negative controls rejected: " + ", ".join(golden_results["evening"]["negative_controls_rejected"]))


def test_determinism_and_decoding(
    probe_bin: Path,
    assets: Path,
    soundfont: Path,
    out_dir: Path,
    evidence: dict[str, Any],
) -> None:
    print("[3/3] Testing determinism, decoded durations and non-ASCII paths across wav, flac, ogg, mp3...")
    score_path = REPO_ROOT / "tests/data/inputs" / "golden" / "hairpins_and_repeats.mscx"
    formats = ["wav", "flac", "ogg", "mp3"]
    det_results = {}

    with ThreadPoolExecutor(max_workers=min(6, os.cpu_count() or 2)) as pool:
        futures = {}
        for fmt in formats:
            for run in (1, 2):
                out = out_dir / f"det_run{run}.{fmt}"
                if out.exists():
                    out.unlink()
                futures[fmt, run] = pool.submit(run_probe, probe_bin, assets, soundfont, score_path, out)
        results = {key: future.result() for key, future in futures.items()}

    for fmt in formats:
        out1 = out_dir / f"det_run1.{fmt}"
        out2 = out_dir / f"det_run2.{fmt}"
        res1 = results[fmt, 1]
        res2 = results[fmt, 2]

        data1 = out1.read_bytes()
        data2 = out2.read_bytes()
        assert data1 == data2, f"Format {fmt} repeated exports are not byte-identical!"
        assert res1.get("frames") == res2.get("frames"), f"Format {fmt} frame counts differ"

        expected_dur = res1.get("playTime", 0.0) + 3.0
        dec_info: dict[str, Any] = {
            "byte_identical": True,
            "size": len(data1),
            "sha256": hashlib.sha256(data1).hexdigest(),
            "expected_duration": round(expected_dur, 6),
        }

        audio, sr = decode_audio(out1)

        dec_info["decoded_sr"] = sr
        assert sr == DECODED_RATE[fmt], f"Format {fmt} decoded sample rate {sr} != {DECODED_RATE[fmt]}"
        decoded_dur = len(audio) / sr
        tolerance = DECODED_DURATION_TOLERANCE[fmt]
        assert abs(decoded_dur - expected_dur) <= tolerance, (
            f"Decoded {fmt} duration {decoded_dur:.6f} != play time {res1.get('playTime')} + 3 s "
            f"(tolerance {tolerance} s)"
        )
        if fmt in ("wav", "flac"):
            assert len(audio) == res1.get("frames"), (
                f"Decoded {fmt} frames {len(audio)} != probe frames {res1.get('frames')}"
            )
        dec_info["decoded_frames"] = len(audio)
        dec_info["decoded_duration"] = round(decoded_dur, 6)
        dec_info["duration_tolerance"] = tolerance
        det_results[fmt] = dec_info

    # Non-ASCII SoundFont copy and output paths for every audio format.
    sine_sf2 = REPO_ROOT / "tests/data/engine_audio" / "sine.sf2"
    if not sine_sf2.is_file():
        generate_sine_soundfont(sine_sf2)
    nonascii_sf = out_dir / "非ASCII 音色" / "正弦 音色.sf2"
    nonascii_sf.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(sine_sf2, nonascii_sf)
    pitch_score = REPO_ROOT / "tests/data/engine_audio" / "pitch_test.musicxml"
    nonascii_dir = out_dir / "输出 音频"
    nonascii_dir.mkdir(parents=True, exist_ok=True)
    nonascii_results = {}
    with ThreadPoolExecutor(max_workers=min(6, os.cpu_count() or 2)) as pool:
        futures = {}
        for fmt in formats:
            out_path = nonascii_dir / f"输出 音频.{fmt}"
            if out_path.exists():
                out_path.unlink()
            futures[fmt] = pool.submit(run_probe, probe_bin, assets, nonascii_sf, pitch_score, out_path)
        results = {fmt: future.result() for fmt, future in futures.items()}

    for fmt in formats:
        out_path = nonascii_dir / f"输出 音频.{fmt}"
        res = results[fmt]
        assert res.get("ok") is True, f"Non-ASCII {fmt} export failed: {res}"
        assert res.get("soundfont", {}).get("uriRoundTrip") is True, (
            f"Non-ASCII SoundFont URI did not round-trip for {fmt}: {res.get('soundfont')}"
        )
        assert out_path.is_file() and out_path.stat().st_size > 0, f"Missing non-ASCII {fmt} output"
        expected_dur = res.get("playTime", 0.0) + 3.0
        audio, sr = decode_audio(out_path)
        decoded_dur = len(audio) / sr
        assert abs(decoded_dur - expected_dur) <= DECODED_DURATION_TOLERANCE[fmt], (
            f"Non-ASCII {fmt} decoded duration {decoded_dur:.6f} != {expected_dur:.6f}"
        )
        nonascii_results[fmt] = {
            "bytes": out_path.stat().st_size,
            "decoded_sr": sr,
            "decoded_duration": round(decoded_dur, 6),
            "soundfont_uri_round_trip": True,
        }

    evidence["determinism_and_codecs"] = {
        "status": "passed",
        "formats": det_results,
    }
    evidence["non_ascii_paths"] = {
        "status": "passed",
        "soundfont": str(nonascii_sf.relative_to(out_dir)),
        "soundfont_uri_round_trip": True,
        "formats": nonascii_results,
    }
    print(f"  Determinism and decoded-duration checks PASSED for {', '.join(formats)}")
    print(f"  Non-ASCII SoundFont and output paths PASSED for {', '.join(formats)}")


def engine_checks(probe_bin, resources, soundfont, out_dir, evidence):
    return [
        ("sine_threshold_mutations", test_sine_threshold_mutations),
        ("pitch_onset_level", lambda: test_pitch_onset_and_level(probe_bin, resources, out_dir, evidence)),
        ("midi_goldens", lambda: test_midi_event_goldens(probe_bin, resources, soundfont, out_dir, evidence)),
        (
            "determinism_codecs",
            lambda: test_determinism_and_decoding(probe_bin, resources, soundfont, out_dir, evidence),
        ),
    ]


def main() -> int:
    parser = argparse.ArgumentParser(description="Standalone engine audio checks")
    parser.add_argument("--engine-only", action="store_true", help="accepted for host wrapper compatibility")
    parser.add_argument("--bin-dir", type=Path, required=True)
    parser.add_argument("--resources", type=Path, required=True)
    parser.add_argument("--soundfont", type=Path, required=True)
    parser.add_argument("--engine-source", type=Path, default=REPO_ROOT)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    probe_bin = find_probe_binary(args.bin_dir)
    out_dir = args.output.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    evidence = {}
    checks = engine_checks(probe_bin, args.resources, args.soundfont, out_dir, evidence)
    code = run_audio_checks(checks, evidence)
    (out_dir / "evidence.json").write_text(json.dumps(evidence, indent=2), encoding="utf-8")
    return code
