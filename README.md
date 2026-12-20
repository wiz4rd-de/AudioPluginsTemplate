# Audio Plugins Template (JUCE 8)

Wiederverwendbares Template für Audio-Plugins mit JUCE 8, CMake und C++20: virtuelle Instrumente
(MIDI rein, Audio raus) und Audio-Effekte (Audio rein, Audio raus). Es enthält Build-System,
Docker-Umgebung, CI, Tests und zwei bewusst minimale Beispiel-Plugins, aber **keine Produktlogik**.

| Plugin | Typ | Zeigt |
|---|---|---|
| `ExampleSynth` | Instrument | polyphone Sinus-Stimmen, sample-genaue MIDI-Verarbeitung, Stereo-Main + 2 optionale Stereo-Aux-Ausgänge, Gain/Attack/Release |
| `ExampleGain` | Effekt | Mono/Stereo/Mono→Stereo, optionaler Sidechain (Ducking), Host-Bypass ohne Klicks und mit Latenzausgleich, Lookahead mit gemeldeter Latenz, geglätteter Gain |

Formate: **VST3** und **Standalone** überall, **AU** auf macOS, **LV2** auf Linux,
**CLAP** optional (`-DTEMPLATE_ENABLE_CLAP=ON`, über clap-juce-extensions).

## Gepinnte Versionen

Dieses Repo pinnt nur die Version von [AudioPluginsCore](https://github.com/wiz4rd-de/AudioPluginsCore) in
[`cmake/Versions.cmake`](cmake/Versions.cmake) (aktuell **v1.0.0**). JUCE, Catch2, pluginval und
clap-juce-extensions pinnt der Core in `cmake/CoreVersions.cmake`; mit einem neueren Core-Tag
kommen sie mit.

| Abhängigkeit | Version | Hinweis |
|---|---|---|
| JUCE | **8.0.15** | neuester 8.0.x-Tag, plus ein kleiner Patch (siehe [`cmake/patches/` im Core](https://github.com/wiz4rd-de/AudioPluginsCore/blob/main/cmake/patches/README.md)) |
| Catch2 | **v3.16.1** | Unit-Tests, über CTest eingebunden |
| pluginval | **v1.0.4** | vorgebaute Binaries, beim Konfigurieren geladen und per SHA-256 geprüft |
| clap-juce-extensions | **main @ `1a1f724`** (2026-12-04) | nur mit `TEMPLATE_ENABLE_CLAP=ON`; der letzte Tag 0.26.0 baut nicht mit JUCE 8.0.15 |
| CMake | ≥ 3.25 | Ubuntu 24.04 bringt 3.28 mit |
| Linux-Basis | Ubuntu 24.04 LTS | Docker-Image und CI |

## Schnellstart

### Linux oder macOS mit Docker

Voraussetzung ist nur Docker.

```bash
scripts/docker-build.sh                          # Release: bauen, Unit-Tests, pluginval
scripts/docker-build.sh linux-release linux-asan # zusätzlich Unit-Tests mit ASan + UBSan
```

Das Skript baut beim ersten Lauf das Image (`docker/Dockerfile`, Ubuntu 24.04), mountet das Repo
und läuft **als dein User**, sodass `build/` und `.cache/` dir gehören. Ergebnisse:

- Plugins: `build/linux-release/plugins/<Name>/<Name>_artefacts/Release/{VST3,LV2,Standalone}/`
- Testlogs: `build/linux-release/Testing/`, pluginval-Logs: `build/linux-release/pluginval-logs/`
- Quell-Caches (JUCE, Catch2, pluginval): `.cache/deps/`, wiederverwendet bei jedem Lauf

**Hinter einem Firmen-Proxy:** `HTTP(S)_PROXY`/`NO_PROXY` werden in den Container
durchgereicht. Bricht ein TLS-Proxy die Zertifikatsprüfung (git/CMake-Downloads), das Firmen-CA-Bundle
mounten, ggf. mit Host-Netzwerk, falls der Proxy auf `localhost` läuft:

```bash
DOCKER_RUN_ARGS="--network host -v /pfad/firmen-ca.pem:/etc/ssl/certs/ca-certificates.crt:ro" \
    scripts/docker-build.sh
```

**macOS mit Docker** baut arm64-**Linux**-Binaries. Das dient nur zum Kompilieren und Testen
der Linux-Version, nicht zum Anhören auf dem Mac. pluginval gibt es nur für Linux x86_64 vorgebaut,
deshalb wird es auf arm64 übersprungen (mit Warnung). Wer es trotzdem will:
`DOCKER_PLATFORM=linux/amd64 scripts/docker-build.sh` (emuliert, deutlich langsamer).

### Nativ: Ubuntu 24.04

```bash
scripts/install-deps.sh                  # einzige Liste der Build-Abhängigkeiten (nutzt sudo)
cmake --workflow --preset linux-release  # configure + build + ctest (inkl. pluginval)
```

Einzeln: `cmake --preset linux-debug`, `cmake --build --preset linux-debug`,
`ctest --preset linux-debug`. Nur Unit-Tests: `ctest --preset linux-debug -L unit`.

### Nativ: macOS

Voraussetzungen: Xcode (Command Line Tools), CMake ≥ 3.25, Ninja (`brew install cmake ninja`).

```bash
cmake --workflow --preset macos-release     # Universal Binary (arm64 + x86_64)
scripts/validate-au-macos.sh build/macos-release   # AU installieren, auval + pluginval
```

Xcode-Projekt zum Entwickeln: `cmake --preset macos-xcode`, dann
`build/macos-xcode/AudioPluginsTemplate.xcodeproj` öffnen.

### Nativ: Windows

Voraussetzungen: Visual Studio 2022 oder neuer mit „Desktop development with C++“
(bringt CMake und Ninja mit). In einer **Developer PowerShell / x64 Native Tools Prompt**:

```bat
cmake --workflow --preset windows-release
```

Visual Studio und VS Code (CMake Tools) können `CMakePresets.json` auch direkt öffnen.

### Presets

| Preset | Zweck |
|---|---|
| `linux-debug`, `linux-release` | Ninja, GCC |
| `linux-asan` | Debug mit AddressSanitizer + UBSan, baut und testet nur die Unit-Tests |
| `macos-debug`, `macos-release` | Ninja, Universal Binary, Deployment Target 11.0 |
| `macos-xcode` | Xcode-Projekt |
| `windows-debug`, `windows-release` | Ninja + MSVC, statische Runtime |

Alle Presets schreiben nach `build/<preset>/` und erzeugen `compile_commands.json` (Ninja).
Den Quell-Cache verlegt man mit `-DTEMPLATE_DEPS_CACHE_DIR=<pfad>` oder der gleichnamigen
Umgebungsvariable (Standard: `.cache/deps/` im Repo).

### CMake-Optionen

| Option | Standard | |
|---|---|---|
| `TEMPLATE_BUILD_TESTS` | `ON` (Top-Level) | Unit-Tests + CTest |
| `TEMPLATE_ENABLE_PLUGINVAL` | `ON` | pluginval laden und als CTest-Tests registrieren |
| `TEMPLATE_PLUGINVAL_EXECUTABLE` | leer | eigenes pluginval statt Download |
| `TEMPLATE_PLUGINVAL_STRICTNESS` | `10` | |
| `TEMPLATE_ENABLE_CLAP` | `OFF` | zusätzlich CLAP bauen |
| `TEMPLATE_ENABLE_SANITIZERS` | `OFF` | ASan + UBSan für alles (GCC/Clang) |
| `TEMPLATE_COPY_PLUGIN_AFTER_BUILD` | `OFF` | nach dem Build in die Plugin-Ordner des Users kopieren |
| `TEMPLATE_ALIASING_THRESHOLD_DB` | `-90` | Aliasing-Tests schlagen oberhalb dieses Pegels fehl (dB relativ zum Grundton) |

## Neues Plugin anlegen

```bash
scripts/new-plugin.sh MyFx Mfx1 effect          # Effekt aus ExampleGain
scripts/new-plugin.sh MySynth Mys1 instrument   # Instrument aus ExampleSynth
```

Danach baut und testet das Plugin ohne Handarbeit. Details, Instrument vs. Effekt und was man
danach anpasst: [docs/ADDING_A_PLUGIN.md](docs/ADDING_A_PLUGIN.md).

**Vor dem ersten Release:** Hersteller-Daten in der Top-Level-`CMakeLists.txt` setzen
(`TEMPLATE_MANUFACTURER_CODE`, Firmenname, Bundle-ID-Präfix, LV2-URI-Präfix). Solange der
Platzhalter `Xmpl` gesetzt ist, warnt CMake deutlich. Was danach nicht mehr geändert werden darf:
[docs/FIXED_DECISIONS.md](docs/FIXED_DECISIONS.md).

## Aufbau

```
CMakeLists.txt            Hersteller-Daten (eine Stelle), AudioPluginsCore einbinden, Plugins
CMakePresets.json         Presets für Linux, macOS, Windows (configure/build/test/workflow)
cmake/
  Versions.cmake          gepinnter AudioPluginsCore-Tag
  FetchCore.cmake         holt den Core in .cache/deps/ (oder nimmt TEMPLATE_CORE_SOURCE_DIR)
  PackagePlugins.cmake    Zips für CI/Releases
plugins/<Name>/           ein Verzeichnis pro Plugin: CMakeLists.txt, source/, tests/
.templatesyncignore       was die Template-Synchronisation in diesem Repo nie anfasst
docker/Dockerfile         Ubuntu 24.04, ruft scripts/install-deps.sh auf
scripts/                  install-deps.sh, docker-build.sh, new-plugin.sh, validate-au-macos.sh
.github/workflows/        ci.yml (jeder Push/PR), full.yml (PRs auf main, wöchentlich, manuell, Tags),
                          template-sync.yml (Updates aus dem Template, nur in abgeleiteten Repos)
docs/                     Anleitungen und Regeln
```

Aus [AudioPluginsCore](https://github.com/wiz4rd-de/AudioPluginsCore) kommen: `add_template_plugin()`, `template_add_plugin_tests()`,
Optionen und Compiler-Einstellungen, Warnungen als Fehler, Catch2/CTest/pluginval, der JUCE-Patch,
die Header-Bibliothek `tmpl/` (State-Versionierung, Echtzeit-Helfer) und der Test-Harness
`tmpl_test/` (Offline-Renderer, Aliasing-Messung).

Jedes Plugin wird mit **einem** Aufruf konfiguriert:

```cmake
add_template_plugin(ExampleGain
    PRODUCT_NAME "Example Gain"   # Name im Host
    VERSION      0.1.0
    PLUGIN_CODE  Exgn             # 4 Zeichen, genau ein Großbuchstabe, eindeutig
    TYPE         effect           # instrument | effect | midi_effect
    SOURCES      source/PluginProcessor.cpp source/PluginProcessor.h source/DelayLine.h)
```

Aus `TYPE` leitet die Funktion `IS_SYNTH`, `NEEDS_MIDI_INPUT`, `NEEDS_MIDI_OUTPUT`,
`IS_MIDI_EFFECT`, den AU-Typ (`aumu`/`aufx`/`aumi`), die VST3-Kategorien
(`Instrument|Synth` / `Fx` / `Fx|Tools`) und die CLAP-Features ab. LV2-URI, Bundle-ID und CLAP-ID
entstehen aus den Hersteller-Daten und dem Namen. Das Bus-Layout steht im Processor
(`createBusesProperties()`, `isBusesLayoutSupported()`).

## Tests

- **Unit-Tests** (Catch2 v3, CTest-Label `unit`): pro Plugin ein Executable `<Name>Tests`, das den
  kompilierten Plugin-Code direkt nutzt, Die Tests für Harness und `tmpl/` (`TemplateSharedTests`)
  laufen in der CI von AudioPluginsCore.
- **Offline-Render-Harness** (`tmpl_test/OfflineRenderer.h` im Core): setzt
  Bus-Layout, Samplerate und Blockgrößen, schickt Audio und MIDI durch, gibt alle Ausgänge zurück.
  Getestet wird bei 44,1/48/96 kHz mit ungeraden, wechselnden Blockgrößen. Ausgangskanäle
  werden vorher mit Müll gefüllt, wie es echte Hosts tun.
- **Aliasing-Tests** (`tmpl_test/Aliasing.h` im Core, Catch2-Tag `[aliasing]`):
  rendern einen reinen Ton bei 44,1 und 48 kHz offline durch das Plugin (Effekt: Sinus bei
  5/10/15 kHz mit voller Aussteuerung, Instrument: hohe Noten bis C9), machen eine FFT
  (7-Term-Blackman-Harris, 16384 Punkte) und summieren alle Energie, die weder Grundton noch
  Oberton unterhalb von Nyquist noch DC ist. Das Ergebnis in dB relativ zum Grundton muss unter
  `TEMPLATE_ALIASING_THRESHOLD_DB` liegen (Standard −90 dB), ein Test kann auch eine eigene Grenze
  nutzen. Die Fehlermeldung nennt den stärksten Störton mit Frequenz. Weil es normale Unit-Tests
  sind, laufen sie in `ci.yml` bei **jedem Push auf jeden Branch**, also schon auf `develop`.
  Ein naiver Sägezahn-Oszillator oder ein harter Clipper ohne Oversampling liegt bei etwa −5 bis
  −15 dB und fällt sofort durch. Einzeln ausführen: `ctest --preset linux-release -R "[Aa]liasing"`
  oder `<Name>Tests "[aliasing]" -s`.
- **pluginval** (CTest-Label `pluginval`), Strictness 10, gegen VST3 und LV2 (Linux), unter Linux
  in `xvfb-run`. AU prüft `scripts/validate-au-macos.sh` mit `auval` und pluginval.
- **ASan + UBSan**: Preset `linux-asan` (in CI bei jedem Push).

Abgedeckt: State speichern/laden identisch, alte State-Versionen, unterstützte und abgelehnte
Bus-Layouts, Synth (Stille ohne Noten, Note erzeugt Signal und klingt aus, Notenstart sample-genau,
Aux-Ausgänge, Fallback auf Main, MIDI aus dem Message-Thread), Gain (0 dB bit-identisch,
Mono→Stereo, Gain, Bypass = Eingang verzögert um die gemeldete Latenz für Parameter- und
Host-Bypass, klickfreies Umschalten, gemeldete Latenz = gemessene Verzögerung auch beim
Umschalten zur Laufzeit, Sidechain-Ducking), Aliasing für beide Plugins und für den Messcode selbst.

## Manuell prüfen: Standalone und Host

Das ist Handarbeit, CI kann es nicht. Nach `scripts/docker-build.sh` oder einem nativen Build:

**Standalone (Linux, nativ gebaut oder Docker-Build auf x86_64-Linux):**

```bash
build/linux-release/plugins/ExampleSynth/ExampleSynth_artefacts/Release/Standalone/ExampleSynth
build/linux-release/plugins/ExampleGain/ExampleGain_artefacts/Release/Standalone/ExampleGain
```

1. Unter „Options“ das Audio-Gerät (ALSA/JACK) und beim Synth ein MIDI-Eingabegerät wählen.
2. Synth: Noten spielen, Gain/Attack/Release ändern. Gain: Eingang wählen (Achtung,
   Rückkopplung mit Mikrofon und Lautsprechern), Gain und Bypass bedienen.
3. Auf macOS liegen die Standalone-Apps unter `.../Release/Standalone/<Name>.app`, auf Windows
   unter `...\Release\Standalone\<Name>.exe` (bei Ninja ohne `Release`-Unterordner).

**Reaper (Linux):**

1. Plugins in die Standardpfade kopieren:
   `cp -r build/linux-release/plugins/*/*_artefacts/Release/VST3/*.vst3 ~/.vst3/` und
   `cp -r build/linux-release/plugins/*/*_artefacts/Release/LV2/*.lv2 ~/.lv2/`.
   (Alternativ einmalig mit `-DTEMPLATE_COPY_PLUGIN_AFTER_BUILD=ON` konfigurieren.)
2. Reaper: *Options → Preferences → Plug-ins → VST → Re-scan* (LV2: *Plug-ins → LV2*).
3. Track anlegen, „Example Synth“ als Instrument einfügen, MIDI-Item zeichnen, abspielen.
   Aux-Ausgänge: im Routing-Fenster des Tracks weitere Ausgangspaare aktivieren, Noten auf MIDI-Kanal
   2/3 landen dort.
4. „Example Gain“ auf einen Audio-Track. Sidechain: Kanäle 3/4 des Tracks von einem anderen Track
   speisen (Send auf 3/4). Lookahead einschalten und im Plugin-Fenster die PDC-Anzeige
   (Latenz in Samples) beobachten. Bypass über den Host-Button: darf nicht knacken.
5. Projekt speichern, Reaper neu starten, Projekt laden: Parameter müssen erhalten bleiben.

**Carla (Linux):** *Add Plugin → Refresh* (VST3/LV2-Pfade wie oben), Plugin hinzufügen,
im Patchbay-Modus MIDI- bzw. Audio-Ein- und Ausgänge verbinden, Parameter im Plugin-Editor ändern.

## CI (GitHub Actions)

| Workflow | Wann | Linux (Docker-Image) | macOS + Windows (nativ) |
|---|---|---|---|
| `ci.yml` | jeder Push / PR | Build, Unit-Tests, pluginval; ASan/UBSan-Tests | — |
| `full.yml` | PRs auf `main` | — (deckt `ci.yml` ab) | Build, Tests, pluginval; macOS zusätzlich `auval` und Universal-Binary-Prüfung |
| `full.yml` | wöchentlich, `workflow_dispatch`, Tags `v*` | Build, Tests, pluginval | wie oben |

Das Docker-Image wird über den GitHub-Actions-Cache (buildx) gecacht, die Quellen der
Abhängigkeiten über `actions/cache`. Plugin-Binaries werden als Artefakt (Zip pro Plattform)
hochgeladen. Bei Tags `v*` legt `full.yml` ein GitHub-Release mit den drei Zips an.

## Updates aus dem Template

GitHub verknüpft ein aus einem Template erzeugtes Repo nicht mit dem Template. Updates kommen auf
zwei Wegen:

1. **Gemeinsamer Code über AudioPluginsCore.** Build-Logik, Test-Harness, Aliasing-Messung,
   `tmpl/`-Header und die gepinnten Abhängigkeiten liegen in [AudioPluginsCore](https://github.com/wiz4rd-de/AudioPluginsCore). Ein Plugin-Repo
   holt eine neue Version, indem es `TEMPLATE_CORE_VERSION` in `cmake/Versions.cmake` auf den neuen
   Tag setzt. Am Core selbst arbeiten: `-DTEMPLATE_CORE_SOURCE_DIR=<checkout>` beim Konfigurieren
   (oder gleichnamige Umgebungsvariable; mit Docker muss der Checkout unter `.core/` im Repo liegen).
2. **Alles andere über die Template-Synchronisation.** `.github/workflows/template-sync.yml`
   ([actions-template-sync](https://github.com/AndreasAugustin/actions-template-sync)) prüft montags
   und auf Knopfdruck (*Actions → Template sync → Run workflow*), ob sich das Template geändert hat,
   und öffnet dann einen PR mit den Änderungen (Doku, Skripte, Presets, CI, Core-Version).
   Was in `.templatesyncignore` steht (Plugins, Produkt-Doku, Top-Level-`CMakeLists.txt`), bleibt
   unberührt. Die Datei wird selbst nie synchronisiert und kann pro Repo angepasst werden.
   Im Template selbst läuft der Workflow nicht.

Einmalig pro abgeleitetem Repo:

- *Settings → Actions → General → Workflow permissions*: „Allow GitHub Actions to create and approve
  pull requests" einschalten.
- Secret `TEMPLATE_SYNC_TOKEN` anlegen: ein Fine-grained Token nur für dieses Repo mit
  *Contents*, *Pull requests* und *Workflows* (Read and write). Ohne ihn nimmt der Workflow den
  eingebauten Token; das klappt, bis eine Template-Änderung Dateien in `.github/workflows/` betrifft,
  denn die darf der eingebaute Token nicht ändern.

## Lizenz: offene Frage

> **Entscheidung offen, bitte festlegen.** Die Datei `LICENSE` im Repo (MIT, aus der
> Repo-Erstellung) ist **nicht** als Entscheidung zu verstehen und wurde bewusst nicht geändert.

JUCE 8 ist doppelt lizenziert. Daraus folgen die Optionen für Plugins aus diesem Template:

1. **AGPLv3:** kostenlos. Jedes verteilte Plugin muss dann unter AGPLv3 (oder kompatibel) stehen,
   inklusive Quellcode für alle Nutzer. Eigener Code kann zusätzlich unter einer kompatiblen
   Lizenz (z. B. MIT) stehen, das gebaute Plugin unterliegt aber der AGPLv3.
2. **JUCE-Lizenz (kommerziell):** Closed-Source-Vertrieb erlaubt. Je nach Umsatz gibt es die
   kostenlose „Starter“-Stufe oder kostenpflichtige Stufen (Indie, Pro); die aktuellen Grenzen
   stehen unter <https://juce.com/get-juce/>.
3. **Getrennt:** das Template selbst (CMake, Skripte, Doku) z. B. unter MIT und die daraus
   entstehenden Produkte je nach Produkt unter 1. oder 2.

Weitere Lizenzen im Build: VST3 SDK (über JUCE, MIT seit 3.8), LV2 (ISC), Catch2 (BSL-1.0, nur
Tests), pluginval (GPLv3, nur Werkzeug, wird nicht ausgeliefert), clap-juce-extensions (MIT).

## Abweichungen von der Vorgabe und Entscheidungen

- **JUCE 8.0.15 statt JUCE 9:** Es gibt inzwischen JUCE 9.0.x. Die Vorgabe verlangt JUCE 8,
  daher ist der neueste 8.0.x-Tag gepinnt. Ein Wechsel auf 9 ist ein eigener Schritt.
- **JUCE wird gepatcht:** ein 9-Zeilen-Fix im LV2-Wrapper (unverbundene optionale Sidechain-Ports
  führten in pluginval zum Absturz). Begründung und Ablauf: [`cmake/patches/README.md` im Core](https://github.com/wiz4rd-de/AudioPluginsCore/blob/main/cmake/patches/README.md).
- **FetchContent per Git statt Tarball:** funktioniert auch hinter Proxys, die Archiv-Downloads
  blocken. Die Quellen landen versionsgenau in `.cache/deps/` und werden nicht erneut geladen.
- **Plugin-Tests liegen bei den Plugins** (`plugins/<Name>/tests/`) So kopiert `new-plugin.sh` sie mit.
- **`tmpl/` und `tmpl_test/` sind header-only:** JUCE wird pro Plugin mit plugin-spezifischen Defines kompiliert.
  Eine separat kompilierte Bibliothek bräuchte einen zweiten, passenden JUCE-Build.
- **Warnungen als Fehler pro Quelldatei:** JUCE kompiliert seine Modul-`.cpp`-Dateien im
  Plugin-Target mit. Deshalb hängen die `-Werror`-Flags nur an den eigenen Quelldateien,
  JUCE-Header kommen als SYSTEM-Includes.
- **Ducking-Tiefe ist fest** (bis ca. −12 dB), damit `ExampleGain` bei der vorgegebenen
  Parameterliste (Gain, Bypass, Lookahead) bleibt.
- **Lookahead zur Laufzeit:** die Latenz meldet ein Timer auf dem Message-Thread, erst danach
  schaltet der Audio-Thread die Verzögerung um. Gemeldete und tatsächliche Latenz stimmen so
  immer überein. Ohne Message-Loop (reines Offline-Rendering ohne Host) bleibt die beim
  `prepareToPlay` gültige Einstellung aktiv.
- **clap-juce-extensions auf einen Commit gepinnt** statt auf einen Tag: 0.26.0 kennt das in
  JUCE 8.0.13 eingeführte Modul `juce_audio_processors_headless` noch nicht. Gebaut ist CLAP
  lokal (Linux) verifiziert, aber nicht mit einem CLAP-Validator geprüft und nicht Teil der CI.
- **pluginval `--rtcheck`** ist nicht aktiv (siehe [docs/REALTIME_RULES.md](docs/REALTIME_RULES.md)).
- **Windows-Preset nutzt Ninja + MSVC** statt eines Visual-Studio-Generators: unabhängig von der
  installierten VS-Version und mit `compile_commands.json`. Braucht eine Developer-Shell.

## Später (offen, nicht Teil dieses Templates)

- **Codesigning und Notarisierung auf macOS** (Developer-ID-Zertifikat, `codesign`, `notarytool`,
  `stapler`). Die CI-Builds sind nur ad-hoc signiert. Gatekeeper blockiert sie auf fremden Macs.
- Codesigning unter Windows.
- Installer (pkg/dmg, Inno Setup/MSI), AAX (braucht PACE/iLok-Signierung).
- Eigenes UI statt `GenericAudioProcessorEditor`.
- Registrierung des Hersteller-Codes bei Apple.

## Weiterführend

- [docs/ADDING_A_PLUGIN.md](docs/ADDING_A_PLUGIN.md): neues Plugin, Schritt für Schritt
- [docs/FIXED_DECISIONS.md](docs/FIXED_DECISIONS.md): was nach dem ersten Release fest ist
- [docs/REALTIME_RULES.md](docs/REALTIME_RULES.md): Regeln für den Audio-Thread
