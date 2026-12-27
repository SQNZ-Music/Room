# Stecki Room

Algorithmischer Raumhall als VST3, AU (nur Mac) und Standalone-App.

Die Klangrichtung orientiert sich an frühen deutschen Raumsimulatoren wie dem Quantec QRS von 1982:
ein einziger dichter Raum ohne Modulation, Raumvolumen in m³, getrennte Nachhallzeiten für Bass und
Höhen, eine einzelne erste Reflexion und Freeze. Der DSP-Code ist neu geschrieben. Es ist keine
Emulation: Der Original-Algorithmus ist nicht öffentlich, und es wurde nicht gegen ein Gerät
abgeglichen. Das Projekt steht in keiner Verbindung zu Quantec.

## Auf dem Mac bauen

Voraussetzungen: Xcode (einmal gestartet) und CMake ab 3.22 (`brew install cmake`).

```
cmake -B build -DSTECKI_INSTALL=ON
cmake --build build --config Release
```

JUCE 8.0.10 wird beim ersten Mal automatisch geladen. `STECKI_INSTALL=ON` kopiert VST3 und AU
nach `~/Library/Audio/Plug-Ins/`. Danach die DAW neu starten.
Ein Xcode-Projekt entsteht mit `cmake -B build-xcode -G Xcode`.

## Fertig gebaut herunterladen

GitHub baut bei jedem Push Pakete für macOS (Apple Silicon und Intel) und Windows: unter "Actions"
den neuesten Lauf öffnen und unten das Artefakt laden. Das Mac-Paket ist nur ad hoc signiert.
Nach dem Herunterladen deshalb die Quarantäne entfernen:

```
xattr -dr com.apple.quarantine "Stecki Room.vst3" "Stecki Room.component"
```

Zum Weitergeben an andere braucht es eine Apple Developer ID und eine Notarisierung.

## Aufbau

- `Source/RoomReverb.h`: die Hall-Engine, reines C++17
- `Source/PluginProcessor.*`: Parameter, Presets, Host-Anbindung
- `Source/PluginEditor.*`: Oberfläche
- `Tests/EngineTest.cpp`: Messungen (`ctest --test-dir build -C Release`)

## Lizenz von JUCE

JUCE steht unter AGPLv3 oder einer kommerziellen Lizenz. Vor einer Veröffentlichung ohne
offenen Quellcode die Bedingungen auf juce.com prüfen.
