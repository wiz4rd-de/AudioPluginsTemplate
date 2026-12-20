# Ein neues Plugin anlegen

## 1. Vorher klären

- **Instrument oder Effekt?** Instrument: MIDI rein, Audio raus, kein Audio-Eingang
  (Vorlage `ExampleSynth`). Effekt: Audio rein, Audio raus (Vorlage `ExampleGain`).
  Ein MIDI-Effekt (`TYPE midi_effect`) ist in `add_template_plugin` vorgesehen, hat aber kein
  Beispiel und kein Skript-Template.
- **Name:** C++-Bezeichner mit großem Anfangsbuchstaben, z. B. `MyFx`. Er wird Verzeichnis,
  CMake-Target, Klassenpräfix, Dateiname der Binaries und Teil von Bundle-ID, LV2-URI und
  State-Typ. Er ist also nach dem Release fest (siehe [FIXED_DECISIONS.md](FIXED_DECISIONS.md)).
- **Plugin-Code:** 4 Buchstaben/Ziffern, **genau ein** Großbuchstabe (AU-Vorgabe; GarageBand
  erwartet den Großbuchstaben vorne), eindeutig im Repo, z. B. `Mfx1`.
- **Hersteller-Code** einmalig in `CMakeLists.txt` setzen, falls noch der Platzhalter `Xmpl`
  steht. CMake warnt, solange das so ist.

## 2. Anlegen

```bash
scripts/new-plugin.sh MyFx Mfx1 effect         # oder: MySynth Mys1 instrument
```

Das Skript

1. kopiert `plugins/ExampleGain` (bzw. `ExampleSynth`) nach `plugins/MyFx`,
2. benennt Dateien, Klassen (`MyFxAudioProcessor`), Targets, Testnamen und den State-Typ um,
3. setzt Plugin-Code, Anzeigenamen (`PRODUCT_NAME`) und Version `0.1.0`,
4. trägt `add_subdirectory(MyFx)` in `plugins/CMakeLists.txt` ein.

Danach bauen und testen, ohne weitere Handarbeit:

```bash
scripts/docker-build.sh                      # Linux im Container
cmake --workflow --preset linux-release      # oder nativ (macos-release, windows-release)
```

Die Tests des neuen Plugins laufen als `MyFxTests`, pluginval prüft `MyFx` automatisch mit.

## 3. Anpassen

### Anzeigename

In `plugins/MyFx/CMakeLists.txt` darf `PRODUCT_NAME` Leerzeichen enthalten
(`"My Fx"`). Das ist der Name im Host. Dateinamen bleiben `MyFx`.

### Bus-Layout

Im Processor, nicht in CMake:

- `createBusesProperties()`: welche Busse es gibt und welche standardmäßig aktiv sind.
- `isBusesLayoutSupported()`: welche Kanalkombinationen erlaubt sind.

Instrument: nur Ausgänge (Beispiel: Stereo-Main + zwei optionale Stereo-Aux).
Effekt: Haupteingang + Hauptausgang, optional Sidechain als zweiter Eingangsbus
(Beispiel: Mono→Mono, Stereo→Stereo, Mono→Stereo, Sidechain aus/Mono/Stereo).
Bus-Tests in `tests/MyFxTests.cpp` anpassen.

### Parameter

In `ParamIDs` und `createParameterLayout()`. IDs kurz und stabil halten, Version-Hint = Version,
in der der Parameter dazukommt. Im Audio-Thread nur über die im Konstruktor geholten Referenzen
lesen (`param.get()`), siehe [REALTIME_RULES.md](REALTIME_RULES.md).

### DSP

`processBlock()` ersetzen. Speicher in `prepareToPlay()` reservieren. Instrumente: MIDI
sample-genau verarbeiten, also den Block an den Event-Positionen aufteilen (Muster in
`ExampleSynthAudioProcessor::processBlock`). Effekte mit Latenz: `setLatencySamples()` in
`prepareToPlay()` setzen und `processBlockBypassed()` mit derselben Verzögerung ausgeben
(Muster in `ExampleGain`).

### State-Historie neu beginnen (Effekt-Kopie)

`ExampleGain` bringt eine kleine Versions-Historie als Beispiel mit (`stateVersion = 2`, eine
Migration für Version 1, `lookahead` mit Version-Hint 2, ein Test mit einem Version-1-State).
Für ein neues Produkt vor dessen **erstem** Release:

1. `stateVersion` auf `1` setzen,
2. in `migrateState()` den Schritt für Version 1 entfernen (die Funktion als Hook behalten),
3. alle Version-Hints in `ParamIDs` auf `1` setzen,
4. den Test `version 1 state (before lookahead existed) loads` entfernen oder durch einen
   Test für einen unversionierten State (Version 0) ersetzen, wie in `ExampleSynth`.

Ab dem ersten Release gilt dann [FIXED_DECISIONS.md](FIXED_DECISIONS.md).

### Eigenes UI

Die Beispiele nutzen `juce::GenericAudioProcessorEditor`. Für ein eigenes UI `createEditor()`
ersetzen und die Editor-Quellen in `SOURCES` aufnehmen. UI-Code läuft auf dem Message-Thread
und spricht nur über Parameter (Attachments) oder lock-freie Queues mit dem Audio-Thread.

## 4. Tests, die jedes Plugin behalten sollte

- State speichern → laden → identisch; alte State-Versionen laden.
- Unterstützte **und** abgelehnte Bus-Layouts.
- Verarbeitung bei 44,1/48/96 kHz mit ungeraden, wechselnden Blockgrößen
  (`tmpl_test::sampleRates`, `tmpl_test::oddBlockSizes`).
- Instrument: Stille ohne Noten, Notenstart sample-genau am Timestamp.
- Effekt: Null-Test bei neutraler Einstellung, Bypass = Eingang (mit Latenz), gemeldete Latenz =
  gemessene Verzögerung.
- Aliasing (`tmpl_test::measureEffectAliasing` bzw. `measureInstrumentAliasing` aus
  `tmpl_test/Aliasing.h`): mit der Einstellung, die am stärksten verzerrt (maximaler Drive, kleinster
  Oversampling-Faktor, hellster Oszillator), bei 44,1 kHz und hohen Frequenzen. Braucht ein Plugin
  bewusst eine andere Grenze als `tmpl_test::aliasingThresholdDb`, im Test einen eigenen Wert
  vergleichen und den Grund dazuschreiben.

Der Harness liegt in AudioPluginsCore unter `harness/include/tmpl_test/OfflineRenderer.h`, die
Aliasing-Messung unter `harness/include/tmpl_test/Aliasing.h` ([Core](https://github.com/wiz4rd-de/AudioPluginsCore)). Eingebunden wird er mit
`#include <tmpl_test/OfflineRenderer.h>`; nach dem ersten Konfigurieren liegt der Core in
`.cache/deps/AudioPluginsCore-<tag>/`.

## Plugin entfernen

Verzeichnis `plugins/<Name>` löschen und die Zeile in `plugins/CMakeLists.txt` entfernen.
