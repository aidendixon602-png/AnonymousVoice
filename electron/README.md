# Anonymous Voice — Electron shell

Cross-platform desktop UI built with **Electron**, **HTML/CSS**, and the **Web Audio API**.
No C++/JUCE toolchain required — only Node.js.

This is an alternate frontend alongside the native JUCE app. DSP here runs in the browser audio graph (pitch/formant/EQ/gate/comp/dist/chorus/reverb) and is suitable for quick tryouts and VB-Cable routing demos.

## Requirements

- [Node.js](https://nodejs.org/) 18+ (tested on 22)
- Microphone permission when prompted
- Optional: [VB-Audio Virtual Cable](https://vb-audio.com/Cable/) for chat-app routing

## Run

```bash
cd electron
npm install
npm start
```

## Use with VB-Cable (Windows)

1. Install VB-Cable and reboot.
2. In the app: **Start engine**, set **Output** to **CABLE Input** (if listed).
3. In Discord / Xbox Party / your game: mic = **CABLE Output**.
4. Use headphones to avoid feedback.

## Scripts

| Command | Purpose |
|---|---|
| `npm start` | Launch the Electron app |
| `npm run pack` | Package a Windows x64 build into `dist/` (requires `electron-packager`) |

## Layout

```text
electron/
├── main.js           # Electron main process / window
├── package.json
└── renderer/
    ├── index.html    # UI shell
    ├── styles.css    # Dark purple/teal theme
    └── app.js        # Presets + Web Audio graph + devices
```

## Relation to the native app

| | Native (JUCE) | Electron shell |
|---|---|---|
| Language | C++20 | JS/HTML/CSS |
| DSP | `Source/Audio/DspEngine` | Web Audio nodes |
| Build | CMake + VS/Ninja | `npm install` |
| Virtual mic | Future first-party endpoint | VB-Cable output routing |
