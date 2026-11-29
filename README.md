<p align="center">
  <img src="Assets/banner.svg" alt="AnonymousVoice banner" width="100%" />
</p>

<h1 align="center">AnonymousVoice</h1>

<p align="center">
  A Windows-first JUCE/C++ voice changer focused on low-latency real-time processing, custom voice presets, and future virtual-microphone routing for Xbox Game Bar party chat and other voice applications.
</p>

<p align="center">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7c5cff?style=flat-square" />
  <img alt="JUCE" src="https://img.shields.io/badge/JUCE-audio-35d7ff?style=flat-square" />
  <img alt="Platform" src="https://img.shields.io/badge/platform-Windows-7c5cff?style=flat-square" />
  <img alt="Status" src="https://img.shields.io/badge/status-active%20development-f0a020?style=flat-square" />
</p>

## Overview

AnonymousVoice is an early-stage desktop voice changer built with JUCE and C++20. The project is being developed around a clean dark/neon interface, a low-latency microphone processing path, modular DSP effects, and a future Windows virtual microphone endpoint.

The intended end-to-end path is:

```text
Physical Microphone
        ↓
AnonymousVoice
        ↓
Real-time DSP
        ↓
Anonymous Virtual Microphone   [planned]
        ↓
Xbox Game Bar / Xbox Party / Discord / other voice apps
```

## What you need

AnonymousVoice is self-contained for DSP and the desktop app — most of this is already bundled or optional. Here's the full rundown:

| Requirement | Status | Details |
|---|---|---|
| **Windows 10/11 (64-bit)** | **Required** | The app ships as a native Windows installer — that's the only hard requirement. Run the setup `.exe`. |
| **[VB-Audio Virtual Cable](https://vb-audio.com/Cable/)** | **For mic routing** | Lets your processed voice (and soundboard) appear as a microphone in Discord, games, Xbox Party, etc. Install it, then pick **CABLE Output** as your mic in the target app and set AnonymousVoice's output device to **CABLE Input**. Not needed just to try the UI or DSP offline. |
| **JUCE 8 + CMake toolchain** | Dev builds only | Fetched/installed automatically when you build from source (see [Build](#build)). |
| **X11 / freetype / fontconfig** | Linux dev only | Required to build the GUI on Linux. ALSA is optional. |

### VB-Cable quick setup (voice chat routing)

1. Download and install [VB-CABLE Driver Pack](https://vb-audio.com/Cable/) (run Setup as administrator, reboot).
2. In AnonymousVoice, set the **output** device to **CABLE Input**.
3. In Discord / Xbox Party / your game, set the **microphone** to **CABLE Output**.
4. Use headphones for local monitoring so the processed signal doesn't feed back into the mic.

VB-CABLE is donationware from [VB-Audio Software](https://vb-audio.com/Cable/). The long-term goal remains a first-party `Anonymous Virtual Microphone` endpoint (see [Roadmap](#roadmap)); VB-Cable is the supported routing path until then.

## Current status

### Working / in repository

- JUCE desktop application shell (JUCE 8 fetched automatically by CMake)
- Dark purple/teal voice-changer UI (renders headlessly to PNG in CI tests)
- Microphone input through `AudioAppComponent`
- Real-time DSP chain: granular pitch, STFT formant, 3-band EQ, noise gate, compressor, distortion, chorus, Schroeder reverb, output limiter
- Voice presets (`Anonymous`, `Robot`, `Demon`, `Alien`, `Helium`, `Deep`, `Whisper`, `Chipmunk`, `Radio`) with bidirectional UI↔engine sync
- Input/output level metering, CPU/latency status, TEST VOICE tone
- Device selection (input/output + monitor gain)
- CMake build for Windows (MSVC) and Linux (GCC/Clang); headless test suite via CTest

### In development

- Preset persistence to disk
- Low-latency monitoring controls polish

### Planned

- Windows installer packaging (setup `.exe`)
- VB-Cable routing docs/presets (mic path via [VB-Audio Virtual Cable](https://vb-audio.com/Cable/))
- `Anonymous Virtual Microphone` Windows endpoint
- Xbox Game Bar / Xbox Party Chat routing
- Driver installation and diagnostics
- Per-app compatibility testing
- Soundboard
- Keybind system
- Preset import/export

> **Important:** a first-party virtual microphone endpoint is a project target and is not implemented yet. Until then, route output through [VB-CABLE](https://vb-audio.com/Cable/) (**CABLE Input** → apps select **CABLE Output**).

## Anonymous preset target

The initial signature preset is designed around this processing profile:

| Stage | Initial target |
|---|---:|
| Pitch | -5 semitones |
| Formant | -3 |
| EQ low | +4 dB |
| EQ mid | +1 dB |
| EQ high | -5 dB |
| Distortion | ~8% |
| Chorus | subtle |
| Reverb | subtle |
| Limiter | final protection |

These are design targets, not final tuned values.

## Build

JUCE is downloaded automatically by CMake (`FetchContent`, pinned to 8.0.9). No pre-installed JUCE checkout is required.

### Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Run the app (needs a display / audio server):

```bash
./build/AnonymousVoice_artefacts/Release/Anonymous\ Voice
```

CMake options:

- `-DANONYMOUSVOICE_BUILD_GUI=OFF` — skip the GUI target
- `-DANONYMOUSVOICE_BUILD_TESTS=OFF` — skip tests

Linux GUI dependencies: X11/Xext/Xcursor headers, freetype2, fontconfig (JUCE uses `dlopen` for X11 at runtime). ALSA is optional (`JUCE_ALSA=0` when ALSA is not found).

### Windows (Visual Studio 2022)

```bat
cmake -S . -B build -A x64
cmake --build build --config Debug -- /m:1
```

## Electron shell (alternate frontend)

A cross-platform UI using **Electron + HTML/CSS + Web Audio** — runs with only [Node.js](https://nodejs.org/), no C++ toolchain:

```bash
cd electron
npm install
npm start
```

See [electron/README.md](electron/README.md). Use the same VB-Cable routing as the native app (**CABLE Input** → chat apps select **CABLE Output**).

## Tests

- `AnonymousVoiceDspTests` — headless DSP unit tests (pitch ±12, formant warp, mix=0 delay identity, NaN safety, FIFO, test tone)
- `AnonymousVoiceUiRenderTest` — builds the full `MainComponent` offscreen and writes a PNG (no display required)

## Repository structure

```text
AnonymousVoice/
├── Assets/
│   └── banner.svg
├── docs/
│   └── ARCHITECTURE.md
├── Source/
│   ├── Main.cpp
│   ├── MainComponent.{h,cpp}
│   └── Audio/
│       ├── LightweightAudioAppComponent.{h,cpp}
│       ├── DspEngine.{h,cpp}
│       └── VirtualMicOutput.{h,cpp}
├── Tests/
│   ├── DspTests.cpp
│   └── UiRenderTest.cpp
├── electron/
│   ├── main.js
│   ├── package.json
│   └── renderer/          # HTML/CSS/JS Web Audio UI
├── .gitignore
├── CMakeLists.txt
├── README.md
└── ROADMAP.md
```

## Architecture

AnonymousVoice is being separated into four logical layers:

```text
UI / Presets
     ↓
Audio Engine
     ↓
DSP Chain
     ↓
Output Routing / Virtual Mic
```

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the engineering plan.

## Xbox / Game Bar goal

Until the first-party endpoint ships, use **VB-Audio Virtual Cable** for chat apps:

```text
AnonymousVoice output → CABLE Input
Xbox Game Bar / Discord mic → CABLE Output
```

See [What you need](#what-you-need) for setup steps and the [VB-Cable product page](https://vb-audio.com/Cable/).

The long-term target workflow on Windows is for users to select a device named:

```text
Anonymous Virtual Microphone
```

inside Xbox Game Bar party audio settings. AnonymousVoice would capture the physical microphone, process it in real time, and feed the resulting PCM stream into that virtual endpoint.

The virtual audio device is a separate engineering milestone from the JUCE GUI/DSP application and will require a proper Windows audio-device/driver strategy.

## Roadmap

See [ROADMAP.md](ROADMAP.md).

## Development principles

- Keep audio callbacks allocation-free.
- Keep UI work off the real-time audio thread.
- Prefer modular DSP components over one large processing function.
- Keep monitoring and virtual-mic routing independently controllable.
- Never allow processed output to feed back into the physical input path.
- Optimize for stable low latency before adding cosmetic effects.

---

<p align="center"><strong>Powerful. Private. Anonymous.</strong></p>
