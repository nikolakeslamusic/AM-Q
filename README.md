# AM-Q

A free, open-source EQ plugin (VST3 / AU) with a clean digital mode and three analog console modes.

> **Honest disclaimer:** this plugin was entirely "vibe coded" with AI. I'm an audio engineer, not a programmer — I just wanted to try out an idea for a *Transient EQ* (an EQ that can treat the attack and the sustain of a sound separately). In my own opinion it didn't turn out as well as I hoped. If you can do better, please do — all the code is here. I will **not** be updating or supporting this project. Fork it, change it, improve it.

(Formerly "AMK EQ" — renamed in 1.0.1.)

## Features
- 24-band parametric EQ: Bell, Low/High Shelf, Low/High Cut, Notch, Band Pass, Tilt Shelf, slopes 6–96 dB/oct for every shape
- Zero Latency and Linear Phase modes, dynamic EQ per band with the controls of a compressor (automatic, or threshold / ratio / knee / attack / release / lookahead, up or down), mid/side and L/R per band
- **Analog EQ** with three console models — *British E*, *Class A 73*, *Abbey 12345* — each with its own saturation (fitted to black-box harmonic measurements) and its own look
- Preamp drive/mix that behaves like a console input gain
- **Transient / Sustain bands**: a band can work on the hits or on the tails only, with its own sensitivity and duration
- Spectrum analyzer (pre/post), A/B, undo/redo

The control layout is inspired by FabFilter Pro-Q 4 so Pro-Q users can work from muscle memory. AM-Q is **not** affiliated with or endorsed by FabFilter. All product names and trademarks mentioned belong to their respective owners; the console models are only named after the *style* of sound they aim for.

## Download
On **[Gumroad](https://onderyigitturk.gumroad.com)**, free or pay what you want (older versions are under [Releases](../../releases)):
- macOS (Apple Silicon + Intel): `AM-Q 1.1.0 macOS Installer.pkg` — VST3 + AU
- Windows (x64): `AM-Q-1.1.0-Windows-Setup.exe` — VST3 (built automatically by GitHub Actions)

### macOS: "unidentified developer"
The installer is not signed with an Apple Developer ID. Right-click the `.pkg` → **Open** → **Open**. If macOS still blocks it: System Settings → Privacy & Security → **Open Anyway**.

### Windows: SmartScreen
The `.exe` is not code-signed. Click **More info** → **Run anyway**.

## Building from source
Requirements: CMake ≥ 3.22, a C++17 compiler, [JUCE](https://github.com/juce-framework/JUCE) (9.x) cloned into `ThirdParty.nosync/JUCE`.

```bash
git clone --depth 1 https://github.com/juce-framework/JUCE.git ThirdParty.nosync/JUCE
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
On macOS, `build.command` does everything (downloads CMake + JUCE, builds a universal binary, installs, makes the `.pkg`).
On Windows, GitHub Actions builds the VST3 and the Inno Setup installer (`win-installer/AMKEQ.iss`) on every push.

## AM Console
The console section of AM-Q as a small plugin of its own (three consoles, Drive, Trim, Mix, oversampling), in the folder `AM-Console`. It compiles the same saturation files as AM-Q, so both sound the same. Downloads are on [Gumroad](https://onderyigitturk.gumroad.com) too.

```bash
cmake -S AM-Console -B AM-Console/build -DCMAKE_BUILD_TYPE=Release
cmake --build AM-Console/build --config Release
```

## Known issues
- No AAX (Pro Tools) version.
- The transient / sustain detector is a simple real-time one; on dense material the separation is far from perfect.
- Unsigned binaries (see above).

## License
AGPL-3.0 (required by JUCE's open-source license). See `LICENSE`.
