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

- `Anonymous Virtual Microphone` Windows endpoint
- Xbox Game Bar / Xbox Party Chat routing
- Driver installation and diagnostics
- Per-app compatibility testing
- Soundboard
- Keybind system
- Preset import/export

> **Important:** the virtual microphone is a project target and is not implemented in the current codebase yet.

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

The target workflow on Windows is for users to select a device named:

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
