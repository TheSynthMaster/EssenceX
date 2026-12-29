# EssenceX v12.0 — Release Notes

A major update bringing a complete **MIDI Learn & Controller Set Librarian**, **bit-exact synth engine optimizations** with improved polyphony protection, **Sequencer MIDI Out**, and important stability and workflow improvements since **v11.6**.

---

## What's New

### MIDI Learn & 16-Slot Controller Librarian
- **Quick `(L)` button in the top bar** (next to `?`): tap it to enter MIDI Learn mode from any screen and map external MIDI CC controllers directly to knobs, sliders, buttons, and the 6-encoder strip.
- **Visual feedback on mapped controls**: when Learn mode is activated, controls that already have a MIDI mapping briefly flash and stay outlined in magenta/purple (matching the `(L)` button and screen border).
- **Live Learn modal**: touching a control opens a modal showing the control name and a real-time slider as you move your external MIDI controller. You can:
  - Set custom **`MIN / MAX`** limits within the parameter's valid range.
  - Filter by MIDI channel (`ANY` or `CH 1–16`) and scope to `ACTIVE` or a fixed part (`P1–P4`).
  - Temporarily disable (`ON/OFF`), remove (`UNMAP`), or **`RE-LEARN`** a different external CC on the fly.
  - Saving a mapping automatically turns off Learn mode so you can go straight back to playing.
- **New `GLO -> LEARN` page**:
  - **`MAPPINGS` view**: summary table of all active mappings with a **live mini-slider** showing each parameter's real-time value, quick `ON/OFF` toggle, `EDIT`, **`RE-LEARN`**, `DEL`, and `CLEAR ALL`.
  - **`SETS` Librarian (16 slots)**: save, load, rename, copy, paste, and delete complete controller profiles (e.g., *Keystep 37*, *Launchcontrol*, etc.), persisted safely to `SD:/ESSOSMLN.BIN`.

### Engine Optimization & Polyphony Protection
- **Bit-exact synth engine optimization**: reduced CPU usage across the InfeKt-FM1 engine—especially noticeable on dense and high-register chords—while keeping the audio output mathematically identical (bit-for-bit unchanged).
- **Proactive overload protection**: prevents audio distortion, crackling, and output desync under extreme polyphony loads (such as wide 16-note chords in high octaves).
- **Visual polyphony warning**: on the `MULTI` screen, the border of any part actively limited by the polyphony safeguard flashes rapidly in red so you can immediately see when a core reaches its limit.

### Sequencer MIDI Out & MIDI Monitor Improvements
- **New `SEQ MIDI` toggle in `GLO`**: lets you send internal melodic sequencers, 808/909 drum sequences (GM Channel 10), and 24 PPQN MIDI clock to both **DIN OUT** and **USB MIDI OUT**.
- **Cleaner MIDI Monitor filtering**: added an `ALL+SEQ` source option so internal sequencer messages are hidden under the default `ALL` view unless you explicitly want to inspect them.
- **Improved MIDI stability**: eliminated stuck notes when playing a keyboard live while both the sequencer and MIDI Monitor are active.

---

## Workflow & Bug Fixes
- **`DEC` / `INC` front-panel navigation**: on pages with sub-tabs they continue to cycle sub-tabs; on pages without sub-tabs they now cycle **Parts 1–4**.
- **Fixed `DAC SYNC` freeze**: resolved a crash/lockup when triggering `DAC SYNC` from `GLO`.
- **Fixed high-note keyboard dropout**: resolved a build/ABI issue that could stop the keyboard from playing notes after engine changes.
- **Updated Help (`?`)**: contextual help across all 5 languages (`EN / FR / ITA / DE / ES`) now documents MIDI Learn, `RE-LEARN`, live value sliders, and `SEQ MIDI`.
- **Cleaner build reliability**: updated `os/Makefile` so configuration flag changes automatically trigger clean rebuilds of affected objects, and refreshed `patches/infekt-fm1-multicore.patch`.

---

## Verification
- Built cleanly for ARMv8 / EssenceFM MK1 with **0 errors and 0 warnings** in `os/`.
- Host unit tests passing: `test_midi_learn` (4/4 suites) and `verify_roll` (7/7 suites).

---

## Checksums (SHA-256)
- `ESSENCE.IMG` (`1,182,888` bytes): `893c875fbb1fec1c18365df65339f6c82d95f21bc0215c16919ecd691e283160`
- `BOOT.IMG` (`295,752` bytes, unchanged): `d5e6873dd01504b7cb9c233d38d950503b84f11197615aae17901c5f10b87a57`
