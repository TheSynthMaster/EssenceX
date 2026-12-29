# EssenceX

**EssenceX** is an open-source alternative firmware for the **Kodamo EssenceFM MK1** synthesizer, powered by a custom 4-core adaptation of the **InfeKt-FM1** virtual analog / Virus-compatible sound engine.

It transforms the EssenceFM into a **4-part multitimbral virtual analog powerhouse** while keeping your original Kodamo firmware completely safe via dual-boot.

> **Status:** Active development (**v12.0**). Tested live on Kodamo EssenceFM MK1 hardware.

---

## Key Features

- **4-Part Real Multitimbral Performance (`MULTI`)**
  - One dedicated Cortex-A53 core per part (4 independent synth instances running in parallel, up to 40 voices).
  - Live vertical console mixer with dual LED peak meters, draggable volume faders, pan, mute/solo, MIDI channel, transpose (`TR`), and per-part CPU/voice telemetry.
  - **4 independent stereo outputs (`OUT 1-2 / 3-4 / 5-6 / 7-8`)** over the EssenceFM's 192 kHz I2S bus (10.67 ms DMA headroom), full-headroom float32 pipeline (`-DSY_I24_ONLY`), bit-exact InfeKt-FM1 engine optimizations for improved high-register polyphony, patch-complexity polyphony budget (`-DPOLY_LOAD=1`), proactive per-core CPU Overload Governor (with a flashing red part border on `MULTI` when polyphony limiting engages), automatic/manual Clock-Last `HardwareResync`, and a transparent C1 master soft-clipper.
- **LIVE Performance Mode (`LIVE` — first tab)**
  - Stage-safe live screen (no destructive editing controls) with beat/bar-quantized song section launching (`2×4` pads), 4 on-screen Beat LEDs mirrored onto the **4 physical front-panel LEDs (`PERF / PATCH / VOICE / GLOBAL`)**, **`TAP` Tempo**, and momentary `±5%` **`NUDGE - / +`** phase alignment.
  - **Per-part Composite Cutoff Offsets (`[1..4] P1..P4 CUT`)**: non-destructive full-range `-128..+126` sweep respecting `CUT LINK` & dual `F1+F2` filters, with **Touch-to-Zero** on every encoder strip cell.
  - **Master 24 dB/oct Stereo `DJ FLT` (`[5]` & central jog wheel)**: post-mix bipolar ZDF SVF (`LP ← OFF → HP`) across synth + drums with bit-exact bypass at center.
  - **Switchable Macro `[6]` (`SPACE` / `DECAY` / `BPM`)**: tempo-synced dotted-8th stereo dub wash (`HP ~180 Hz / LP ~4.5 kHz`), global synth + 808/909 drum decay offset, or `BPM`.
  - **Dedicated `BD` Kick Kill & `M.QNT` Bar-Quantized Mutes**: `P1 | P2 | P3 | P4 | BD | DRUM` pads; when `M.QNT` is active (`BAR`), mute toggles arm in amber and switch together on the next bar downbeat.
  - **Bar-Quantized Live Transpose (`-12 / -1 / TR / +1 / +12`)** & bar-quantized **`RST FX`** safety net (resets all live offsets, FX tails, `BD` kill, and transpose in one tap).
  - **Pro-DJ Slip Roll / Loop Roll**: non-destructive beat-anchored stutter stepping `1/4 → 1/8 → 1/16 → 1/32` with configurable Roll speed per song, retroactive flam-free quantized capture, offbeat/breakdown fallback, true Slip Timeline tracking, and finish-current-stage release landing cleanly on the Slip Timeline or queued section.
  - **Momentary `FILL`**: active while held, beat-quantized under `QNT` (with `ROLL` priority), triggering genre-tailored per-row melodic/drum fill patterns (including fill-only hook teasers) pre-programmed across all 8 factory genre songs, with automatic last-beat buildup fallback (`AUTO FILL`).
- **SONG Arranger (`SEQ -> SONG`)**
  - Multi-row song arrangement storing per-row melodic/drum patterns, per-part repeats, patches, Roll speed, and per-row `FILL` assignments.
  - Touch row editor modal with tap-to-select / second-tap-to-edit workflow, dedicated pattern list picker (`PRESET` / `USER 1` / `USER 2`), and automatic marker scrolling during playback.
  - **8 curated read-only Factory Electronic Genre Songs** matched to audited Banks `A` & `B`: `CLASSIC HOUSE`, `PEAK TECHNO`, `ACID RAVE`, `TRANCE`, `ELECTRO 808`, `INDUSTRIAL EBM`, `HARDCORE`, and `DRUM & BASS`.
  - **2 User Song banks** (`CLEAR`, `COPY`, `PASTE`, `RENAME`, `LOAD`, `SAVE` to `SD:/ESSOSSNG.BIN`, v7 format with automatic v6 migration).
- **4-Part Melodic Sequencer, 11-Track 808/909 Drum Sequencer, Drum Kit & Expanded Librarian (`SEQ`)**
  - **4 independent per-part 64-step melodic sequencers** with per-step note, velocity, gate, accent, probability, ratchet, and swing; tap-to-select / second-tap-to-toggle; long-press step editor; quick timing modal for `BPM` / `DIV` / `LEN`.
  - **Dedicated 11-track 64-step 808/909 Drum Sequencer** (`BD`, `SD`, `LT`, `MT`, `HT`, `RS`, `CP`, `CH`/`OH` choke, `CY`, `CB`) with optional melodic/drum sync, short-tap toggle / long-press step editor, interactive draggable **`DRUM KIT`** sound editor, master bus drive/comp, and stereo **`OUT 1-2..7-8`** routing.
  - **Shared `MELODIC`, `DRUM`, and `SONG` Librarian**: expanded **16 Preset + 16 User 1 + 16 User 2** slots (48 total) for Melodic and Drum patterns (`SD:/ESSOSSEQ.BIN`, `SD:/ESSOSDRM.BIN`), plus 8 Factory + 2 User Song banks.
- **Full InfeKt Engine Parity & Editing Workflow**
  - Full 74-parameter InfeKt engine parity across column-first sub-tabs (`OSC`, `FILT` with `F1 0..7` & `LINK`, `ENV`, `LFO`, `MOD`, `FX`, `ARP`) and dynamic per-sub-tab encoder mapping.
  - Persistent `PART 1..4` selector in the top bar (high-contrast amber highlight; hidden automatically on `DRUM SEQ` and `DRUM KIT`).
  - Front-panel mode button cycling (`PERF`, `PATCH`, `VOICE`, `GLOBAL`), **`DEC` / `INC` panel navigation** (cycles sub-tabs when present, else Parts 1–4), and cyclic sub-tab switching when tapping an already-selected bottom tab.
  - Integrated **Contextual Help (`?`)** system across all 5 languages (`EN / FR / ITA / DE / ES`).
  - Full synthesis pages: `LIVE`, `MULTI`, `PERF`, `PATCH`, `BRWS`, `OSC`, `FILT`, `ENV`, `LFO`, `MOD`, `FX`, `ARP`, `SEQ`, `GLO`, `CRED`.
  - **Per-part 88-key piano swipe range selector (`KEY`)** on `MULTI` to define `LOW..HIGH` keyboard splits visually.
  - **Dedicated `PERF` Performance Manager** (32 slots saved to `SD:/ESSOSPRF.BIN`) with `LOAD`, `SAVE`, `RENAME`, `CLEAR`, and selective part copy (`P1–P4` / `ALL`).
  - **Virtual QWERTY touch keyboard** for renaming Performances, Patches, Songs, and Patterns.
  - **USB mouse support** (arrow cursor, left-click/drag for touch controls, scroll wheel).
- **Professional Editing Workflow**
  - Contextual element selection across `OSC`, `FILT`, `ENV`, `LFO`, `MOD`, and `FX` (touch to select, targeted `DEC`/`INC` control).
  - **Undo / Redo** editing history (with continuous encoder gesture grouping).
  - Typed **Copy / Paste** clipboard with an explicit **Copy Scope** modal (`SINGLE` / `ALL` / `CANCEL`) and confirmation prompts before destructive pastes.
  - Full **Part Copy / Paste** in `MULTI` (copies patch data plus part mixer settings).
  - **`NOTE`** button auditions a C major chord on the active part without altering patch data or history.
- **MIDI Learn & 16-Slot Controller Set Librarian (`(L)` & `GLO -> LEARN`)**
  - Top-bar circular **`(L)`** button (next to `?`) activates Learn mode across every page and the 6-encoder strip; already-mapped controls flash and stay outlined in magenta/purple matching the `(L)` button and screen frame.
  - Interactive Learn modal shows live incoming MIDI CC feedback, lets you narrow valid **`MIN / MAX`** parameter ranges, choose **`CH`** (`ANY` or `1–16`) and **`PART`** (`ACTIVE` or `P1–P4`), temporarily bypass with **`ON/OFF`**, **`UNMAP`**, or **`RE-LEARN`** a control on the fly — and automatically exits Learn mode after saving each mapping.
  - Dedicated **`GLO -> LEARN`** manager: **`MAPPINGS`** list with real-time value mini-sliders, quick `ON/OFF` bypass, `EDIT`, `RE-LEARN`, `DEL`, and `CLEAR ALL`; plus a 16-slot **`SETS` Librarian** (`SD:/ESSOSMLN.BIN`) with `LOAD`, `SAVE`, `RENAME`, `COPY`, `PASTE`, and `DELETE`.
- **Zero-Loss DIN & USB MIDI Pipeline, MIDI Monitor & Velocity Curves**
  - Lock-free USB FIQ + USB-MIDI ring buffer, USB boost polling, full DIN drain, and NoteOff priority queues.
  - MIDI IN, DIN & **USB MIDI OUT** (notes, `NOTE` audition, `ARP`/`SEQ`), configurable **SEQ MIDI** (`ON/OFF` in `GLO`: melodic out, 808/909 GM Ch 10 drum out, 24 PPQN MIDI Clock OUT, batched stall-protected USB TX with critical `NoteOff` reserve), configurable **SOFT THRU** (`ON/OFF` in `GLO`, no `USB->USB` loopback), and full **PANIC** stopping all notes, sequencers, and song playback.
  - Live **MIDI Monitor (`GLO -> MIDI`)** with 5-state `SRC` filter (`ALL / DIN / USB / SEQ / ALL+SEQ`; `ALL` hides `SEQ` by default), throttled redraws, and USB drive diagnostics logging.
  - Interactive **Velocity Curves (`GLO -> VEL`)** with 6 preset curves, `SMOOTH`, freehand touch drawing, rename, and persistence to `SD:/ESSOSVEL.BIN`.
- **26 Patch Banks (`A–Z`, 3,328 slots) & MicroSD Persistence**
  - Preloaded factory Banks `A` and `B` (restorable at any time).
  - Save to any slot in any bank, copy entire banks or ranges (`START..END`), clear single patches or whole banks — always with confirmation prompts.
  - Saves automatically to `SD:/ESSOSBNK.BIN` with a clear `SAVING - DON'T POWER OFF` banner (never touches Kodamo's own files).
- **USB Virus `.SYX` Bank Importer**
  - Import standard Access Virus `.SYX` patch banks directly from a USB drive into any bank `A–Z`.
- **Multi-Language UI (`EN / FR / ITA / DE / ES`)**
  - Switch language on the fly from `GLO`; saved automatically to `SD:/ESSOSCFG.BIN` along with screensaver timeout, output level, screen backlight, viewing angle compensation, key LED level, and MIDI Soft Thru.
- **Global Controls & Built-In SD Installer (`GLO`)**
  - Configurable black screensaver (`OFF / 1 / 3 / 5 / 10 min`, powers off DSI backlight automatically), digital output level (`0–100%`), 7" DSI backlight (`10–100%`), viewing angle compensation (`0–6`), key LED backlight, `SOFT THRU`, soft `DAC SYNC`, `OS -> SD` installer, and silent `REBOOT`.
- **Dual-Boot Safety (`bootloader/`)**
  - Keeps your original Kodamo firmware intact: boot EssenceX from USB, or tap the screen within 3 seconds to boot it directly from microSD. Without touch, it boots straight into the original Kodamo OS.

---

## Repository Structure

Our **EssenceX** code is kept cleanly separated from the upstream **InfeKt-FM1** sound engine:

| Folder | Description |
| :--- | :--- |
| `os/` | **EssenceX firmware** — HAL, 4-core performance engine, 800×480 UI, MIDI Learn (`midi_learn`), editing workflow (`edit_ctx`), contextual Help (`help.cpp`), I18n (`EN/FR/ITA/DE/ES`), melodic sequencer (`seq`), 808/909 drum engine/sequencer (`drums`), SONG arranger & LIVE mode (`song`), banks & SD persistence |
| `bootloader/` | Dual-boot loader (`USB:/BOOT.IMG`, `USB:/ESSENCE.IMG`, `SD:/ESSENCE.IMG` on touch within 3s, default `SD:/KODAMO.IMG`) |
| `patches/` | Our 4-core thread-safety patch against upstream `InfeKt-FM1` (`infekt-fm1-multicore.patch`) |
| `tests/` | Host unit tests (e.g. `test_edit_ctx.cpp` for selection, clipboard, and Undo/Redo) |
| `third_party/infekt-fm1/` | Original upstream **InfeKt-FM1** sound engine source & license (unmodified) |

> **Note:** No proprietary Kodamo firmware files, binaries, or SD card backups are included in this repository.

---

## Getting Started (Installation & Boot Guide)

### 1. Download the Latest Release
Go to the **Releases** page on GitHub and download both files from the latest release (currently **`v12.0`**):
- **`BOOT.IMG`** — the EssenceX dual-boot bootloader
- **`ESSENCE.IMG`** — the EssenceX firmware image

### 2. One-Time microSD Card Setup
1. Power off the EssenceFM and remove its internal microSD card.
2. **Make a full backup** of the entire microSD card on your computer before changing anything.
3. In the **root directory** of the microSD card:
   - Rename the original `kernel8.img` to **`KODAMO.IMG`**.
   - Copy the downloaded **`BOOT.IMG`** to the root of the microSD card and rename it to **`kernel8.img`**.
   - *(Optional, recommended)* Copy **`ESSENCE.IMG`** to the root of the microSD card so you can boot EssenceX without keeping a USB stick plugged in.
4. Safely eject the microSD card and put it back into the EssenceFM.

> Do **not** delete or modify any other Kodamo files on the microSD card.

### 3. Boot Priority & Daily Use
Whenever you power on the EssenceFM, the bootloader checks in this exact order:

| Priority | Condition | Result |
| :---: | :--- | :--- |
| 1 | USB stick (**FAT32, MBR**) contains **`BOOT.IMG`** | Updates `SD:/KERNEL8.IMG` automatically. Remove the USB stick and power-cycle when prompted. |
| 2 | USB stick (**FAT32, MBR**) contains **`ESSENCE.IMG`** | Chain-boots **EssenceX** directly from USB. |
| 3 | No USB stick — **tap the screen within 3 seconds** | Boots `SD:/ESSENCE.IMG` (**EssenceX**). |
| 4 | No USB stick — **do not touch (3s timeout)** | Boots `SD:/KODAMO.IMG` (**original Kodamo OS**). |

> **Tip (No SD card removal needed for updates):**
> - To **update the firmware on SD** later, put the new `ESSENCE.IMG` on a FAT32 USB stick, boot into EssenceX, open **`GLO` → `OS -> SD`**, and follow the on-screen prompt (unplug & replug the USB stick when asked so the OS can read `USB:/ESSENCE.IMG` and copy it to `SD:/ESSENCE.IMG`).
> - To **update the bootloader**, place the new `BOOT.IMG` on a FAT32 USB stick and power on.

### 4. Quick Controls & Saving
- **Navigating:** Tap any bottom tab (`LIVE`, `MULTI`, `PERF`, `PATCH`, `BRWS`, `OSC`, `FILT`, `ENV`, `LFO`, `MOD`, `FX`, `ARP`, `SEQ`, `GLO`, `CRED`) or use the front-panel mode buttons (`PERF`, `PATCH`, `VOICE`, `GLOBAL`). Tapping an already-selected bottom tab cycles through its sub-tabs.
- **Editing:** Turn the **6 physical encoders** beneath the screen to adjust `[1]..[6]`. Tap any element card (`OSC`, `FILT`, `ENV`, `LFO`, `MOD`, `FX`) to select it for `DEC`/`INC`, `COPY`/`PASTE`, and `UNDO`/`REDO`. Tap **`?`** for contextual help on any screen.
- **Saving:** All user data is stored safely on microSD without touching Kodamo's files: patch banks (`SD:/ESSOSBNK.BIN`), performances (`SD:/ESSOSPRF.BIN`), global settings (`SD:/ESSOSCFG.BIN`), velocity curves (`SD:/ESSOSVEL.BIN`), MIDI Learn sets (`SD:/ESSOSMLN.BIN`), melodic patterns (`SD:/ESSOSSEQ.BIN`), drum patterns (`SD:/ESSOSDRM.BIN`), and songs (`SD:/ESSOSSNG.BIN`).

### 5. Building from Source (Developers)
If you want to compile EssenceX yourself instead of using a prebuilt release:
1. Install the `aarch64-none-elf-gcc` cross-compiler toolchain.
2. Clone **Circle** into `external/circle` (not included in this repo) and build its libraries for Raspberry Pi 3 / AArch64.
3. Apply `patches/infekt-fm1-multicore.patch` to `third_party/infekt-fm1` if needed.
4. Build the firmware (`os/kernel8.img` → rename to `ESSENCE.IMG`) and bootloader (`bootloader/kernel8.img` → rename to `BOOT.IMG`) with `make` inside `os/` and `bootloader/`.

---

## Credits & Special Thanks

- **Lead Developer & EssenceFM Port:** **Fabio Montarsolo** (*aka PandaR1 / TheSynthMaster*)
- **InfeKt-FM1 Synth Engine:** **J0KERPACK** (`https://github.com/j0kerpack/InfeKt-FM1`)
- **Circle Bare-Metal Library:** **Rene Stange** (`https://github.com/rsta2/circle`)

**Sound Designers — Special Thanks**
Special thanks go to three sound designers. With their sound designs a synth like this is particularly great fun:
- **Manuel Schleis (Vengeance Sound)** — known worldwide for his legendary soundsets, producer sound packs and VST plug-ins
- **Alan Marcero** — sound designer and trance producer
- **Sete** — sound designer

---

## License

EssenceX is built on top of **Circle** and **InfeKt-FM1**, both licensed under the **GNU GPL v3**. See `third_party/infekt-fm1/LICENSE` for details.
