# Changelog

## 4.0.0 “Rebjörn” — 2026-12-14

- Reduce Vocoder and Talkbox overdrive, add Clarity and Envelope Response controls, and separate Tuned's hard-pitch lead stack from Harmony's natural lead plus four-voice choir.
- Add eight Talking Head presets adapted and rebalanced from Quackapella's GPL-3.0-or-later preset recipes, with attribution and license text in ThirdParty/quackapella.
- Add a globally persistent Cyberpunk palette that activates on entry to Talking Head, and reflow the editor to remove the selector overlap.


- Replace the placeholder Talking Head DSP with a matched 20-band vocoder, an LPC Talkbox core, a tuned lead plus six harmony voices, and a natural lead plus four-voice choir. Add consonant-aware noise excitation and moods across all four machines.
- Add Classic, Warm, Bright and Dark moods, dry/effect Blend, host MIDI carrier support and local pitch-following fallback. No model download is required.

## 3.0.0 “Amphi” — 2026-10-26

- Original native perspective amphitheatre, two camera elevations, separated selectable singers, stage mute/solo and automatic bank/row selection.
- Twelve Bollywood, Italodisco, disco polo and classical starting sounds; 77 factory sounds total. Genre presets preserve the chosen root and scale/raga.

- Up to 24 choir voices, with three banks of eight individual controls, mute and solo.
- Abbey Ensemble 24, Chamber Ensemble 16 and Velvet Abbey 24 original DSP starting sounds (77 including the genre expansion).
- Last user-chosen theme/light-dark mode becomes the default for new instances. Project restoration does not overwrite that preference.
- Original 75 sound parameters retain IDs, order and ranges; 112 extra voice controls and Additional Choir Voices are appended (188 total). Original Choir Voices remains 1–8; total is Choir Voices + Additional Choir Voices. The UI provides one 1–24 selector.
- 24 aligned stereo stem outputs and expanded optional AI input buffers. Inactive voices skip pitch shifting.

## 2.0.0 — 2026-10-25

- Notes + lyrics workspace with MIDI import, editable syllable timing and velocity, overlapping-note support and monophonic audio transcription.
- In-plugin downloads for ten Supertonic 3 voices; English, Hindi, German, Japanese, Russian and Dutch pronunciation. Core ML GPU-preferred inference with CPU PSOLA pitch/timing.
- Exact MIDI, velocity-led and chord-root lyric modes. Common triads/sevenths support inversions; uncertain roots use bass. Chord modes share the leader word, so sequential words need sequential timing.
- Dry WAV drag to Live for auditioning through the current VoxGarden track before separately printing harmonies.
- Rose, Ocean and Sunset themes with light/dark modes; five interface/documentation languages.
- Floating lyrics window, selectable note rows, multi-selection and deletion.
- Existing plugin identity and 75 sound parameters retained; SnappySnapFX morphing and Live audition workflow user-confirmed.
- Known limitation: export Live MIDI clips to .mid before import. Neural singing requires Apple Silicon macOS 14+ and remains speech adapted into singing.

## 1.0.0

- 62 factory sounds, including original, female-choir/male-lead and male-choir/female-lead versions of eight raga textures.
- Key/scale-aware DSP harmony and optional local Seed-VC AI printing.
- Per-voice mute/solo, 1–8 voice count, dry input capture and aligned stem export.
- Light/dark themes and English, Hindi, German, Dutch and Russian interfaces.
- Stable earlier host parameter identities; 75 sound controls plus wrapper bypass.

See Ragas.md for note-set relationships and VALIDATION.txt for verification limits.
