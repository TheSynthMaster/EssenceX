# EssenceX

**EssenceX** is an open-source alternative firmware for the **Kodamo EssenceFM MK1** synthesizer, powered by a custom 4-core adaptation of the **InfeKt-FM1** virtual analog / Virus-compatible sound engine.

It transforms the EssenceFM into a **4-part multitimbral virtual analog powerhouse** while keeping your original Kodamo firmware completely safe via dual-boot.

> **Status:** Active development (**v9.7.1**). Tested live on Kodamo EssenceFM MK1 hardware.

---

## Key Features

- **4-Part Real Multitimbral Performance (`MULTI`)**
  - One dedicated Cortex-A53 core per part (4 independent synth instances running in parallel, up to 40 voices).
  - Live vertical console mixer with dual LED peak meters, draggable volume faders, pan, mute/solo, MIDI channel, transpose (`TR`), and per-part CPU/voice telemetry.
  - **4 independent stereo outputs (`OUT 1-2 / 3-4 / 5-6 / 7-8`)** over the EssenceFM's 192 kHz I2S bus.
- **Virus TI-Inspired 800×480 Touch & Mouse Interface**
  - Persistent `PART 1..4` selector in the top bar (high-contrast amber highlight).
  - Contextual **6-encoder strip (`[1]..[6]`)** mapped 1:1 to the six physical encoders under the screen.
  - Full synthesis pages: `MULTI`, `PERF`, `PATCH`, `BRWS`, `OSC`, `FILT`, `ENV`, `LFO`, `MOD`, `FX`, `ARP`, `SEQ`, `GLO`, `CRED`.
  - **Per-part 88-key piano swipe range selector (`KEY`)** on `MULTI` to define `LOW..HIGH` keyboard splits visually.
  - **Dedicated `PERF` Performance Manager** (32 slots saved to `SD:/ESSOSPRF.BIN`) with `LOAD`, `SAVE`, `RENAME`, `CLEAR`, and selective part copy (`P1–P4` / `ALL`).
  - **Virtual QWERTY touch keyboard** for renaming both Performances and single Patches.
  - **USB mouse support** (arrow cursor, left-click/drag for touch controls, scroll wheel).
- **Professional Editing Workflow**
  - Contextual element selection across `OSC`, `FILT`, `ENV`, `LFO`, `MOD`, and `FX` (touch to select, targeted `DECK`/`INC` control).
  - **Undo / Redo** editing history (with continuous encoder gesture grouping).
  - Typed **Copy / Paste** clipboard with an explicit **Copy Scope** modal (`SINGLE` / `ALL` / `CANCEL`) and confirmation prompts before destructive pastes.
  - Full **Part Copy / Paste** in `MULTI` (copies patch data plus part mixer settings).
  - **`NOTE`** button auditions a C major chord on the active part without altering patch data or history.
- **Full DIN & USB MIDI**
  - MIDI IN, DIN **MIDI OUT** (notes, `NOTE` audition, `ARP`/`SEQ`), and configurable **SOFT THRU** (`ON/OFF` in `GLO`).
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
| `os/` | **EssenceX firmware** — HAL, 4-core performance engine, 800×480 UI, editing workflow (`edit_ctx`), I18n (`EN/FR/ITA/DE/ES`), sequencer, banks & SD persistence |
| `bootloader/` | Dual-boot loader (`USB:/BOOT.IMG`, `USB:/ESSENCE.IMG`, `SD:/ESSENCE.IMG` on touch within 3s, default `SD:/KODAMO.IMG`) |
| `patches/` | Our 4-core thread-safety patch against upstream `InfeKt-FM1` (`infekt-fm1-multicore.patch`) |
| `tests/` | Host unit tests (e.g. `test_edit_ctx.cpp` for selection, clipboard, and Undo/Redo) |
| `third_party/infekt-fm1/` | Original upstream **InfeKt-FM1** sound engine source & license (unmodified) |

> **Note:** No proprietary Kodamo firmware files, binaries, or SD card backups are included in this repository.

---

## Getting Started (Installation & Boot Guide)

### 1. Download the Latest Release
Go to the **Releases** page on GitHub and download both files from the latest release (currently **`v9.7.1`**):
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
- **Navigating:** Tap any bottom tab (`MULTI`, `PATCH`, `BRWS`, `OSC`, `FILT`, `ENV`, `LFO`, `MOD`, `FX`, `ARP`, `SEQ`, `GLO`, `CRED`) or use the front-panel mode buttons (`PERF`, `PATCH`, `VOICE`, `GLOBAL`).
- **Editing:** Turn the **6 physical encoders** beneath the screen to adjust `[1]..[6]`. Tap any element card (`OSC`, `FILT`, `ENV`, `LFO`, `MOD`, `FX`) to select it for `DECK`/`INC`, `COPY`/`PASTE`, and `UNDO`/`REDO`.
- **Saving:** Patches saved in `BRWS` are written to `SD:/ESSOSBNK.BIN`. Global preferences (language, screensaver, digital output level, backlight, angle compensation, key LED, MIDI Soft Thru) are written to `SD:/ESSOSCFG.BIN`.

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
