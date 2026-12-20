# Regeln für den Audio-Thread

`processBlock()` läuft auf einem Echtzeit-Thread. Der Host gibt ihm pro Block nur wenige
Millisekunden. Alles, was *unvorhersehbar lange* dauern kann, führt zu Aussetzern (Knacken,
Dropouts). Diese Regeln gelten für jeden Code, der aus `processBlock()`, `processBlockBypassed()`
oder einem davon aufgerufenen Pfad läuft.

## Die Regeln

1. **Keine Speicher-Allokation.** Kein `new`/`delete`, kein `std::vector::push_back` über die
   Kapazität hinaus, kein `juce::String`-Aufbau, kein `std::function`-Kopieren mit Captures,
   kein `juce::MidiMessage` mit SysEx kopieren. Speicher wird in `prepareToPlay()` reserviert.
2. **Keine Locks.** Kein `std::mutex`, kein `juce::CriticalSection`, kein `ScopedLock`, kein
   `MessageManagerLock`. Daten zwischen Threads gehen über Atomics oder lock-freie Queues.
3. **Kein I/O.** Keine Dateien, kein Logging (`DBG`, `std::cout`, `Logger`), kein Netzwerk.
4. **Nicht warten.** Kein `sleep`, kein Warten auf andere Threads, keine Systemaufrufe mit
   unbekannter Dauer.
5. **Keine unbegrenzten Schleifen.** Aufwand nur proportional zur Blockgröße und zur festen
   Stimmenzahl.

## Parameter lesen: Atomics

Der Host setzt Parameter von beliebigen Threads. `juce::AudioParameterFloat::get()` ist ein
atomarer Load, also sicher. Die Referenz holt man **einmal** im Konstruktor, nicht pro Block:

```cpp
// Konstruktor (Message-Thread)
gainParam(tmpl::getParameter<juce::AudioParameterFloat>(apvts, ParamIDs::gain))

// processBlock (Audio-Thread)
gain.setTargetValue(juce::Decibels::decibelsToGain(gainParam.get())); // lock-free
```

Nicht im Audio-Thread: `apvts.getParameter("gain")` (String-Vergleich, Suche) oder
`apvts.state` lesen (`ValueTree` ist nicht thread-sicher).

Werte, die hörbar springen würden, glätten: `juce::SmoothedValue` (siehe `ExampleGain`).

## Eigene Werte zwischen Threads: `std::atomic`

```cpp
std::atomic<int> reportedLatency { 0 };     // Message-Thread schreibt, Audio-Thread liest

// Audio-Thread
if (wanted == reportedLatency.load())
    delay.setDelay(wanted);                 // setDelay() alloziert nicht (Puffer aus prepare)
```

## Daten zwischen Threads: `tmpl::SpscQueue`

Für Ereignisse oder Datenpakete gibt es `tmpl::SpscQueue<T, Capacity>` (`tmpl/Realtime.h` in AudioPluginsCore),
eine lock-freie Queue auf Basis von `juce::AbstractFifo`. Genau **ein** Thread schreibt, genau
**ein** anderer liest. `T` muss trivial kopierbar sein, damit das Kopieren nicht alloziert.

```cpp
// ExampleSynth: MIDI vom Message-Thread (z. B. Bildschirmtastatur) zum Audio-Thread
tmpl::SpscQueue<ShortMidiMessage, 256> midiFromMessageThread;

bool addMidiFromMessageThread(const juce::MidiMessage& m)   // Message-Thread
{
    ShortMidiMessage msg; /* 3 Bytes kopieren */
    return midiFromMessageThread.push(msg);                  // false, wenn voll: nie blockieren
}

// processBlock
ShortMidiMessage queued;
while (midiFromMessageThread.pop(queued))
    handleMidiEvent(juce::MidiMessage(queued.bytes.data(), queued.size));
```

## Host benachrichtigen

Dinge wie `setLatencySamples()` informieren den Host. JUCE leitet das teils über Nachrichten an
den Message-Thread weiter. Das Template ruft solche Funktionen deshalb nur auf dem
Message-Thread auf: `ExampleGain` erkennt die Änderung auf dem Audio-Thread nicht selbst,
sondern ein `juce::Timer` meldet sie. Erst danach schaltet der Audio-Thread um (siehe
`ExampleGainAudioProcessor::updateLatencyOnMessageThread()`).

## Bekannte, bewusst akzeptierte Ausnahmen

- `juce::ScopedNoDenormals` am Anfang von `processBlock` ist erwünscht (setzt nur CPU-Flags).
- `juce::MidiBuffer`-Iteration und `metadata.getMessage()` allozieren für Nachrichten bis 8 Byte
  nicht. Die Beispiele erzeugen keine SysEx.

## Prüfen

- Die Unit-Tests laufen zusätzlich mit AddressSanitizer + UBSan (`linux-asan`).
- pluginval prüft mit Strictness 10 u. a. Parameter-Automation während der Verarbeitung.
  pluginval kann Allokationen im Audio-Thread zusätzlich mit `--rtcheck` melden (Linux/macOS).
  Das ist im Template nicht eingeschaltet, weil JUCE-interne Pfade (z. B. Host-Benachrichtigungen)
  Fehlalarme auslösen können. Für eigene Untersuchungen:
  `pluginval --rtcheck relaxed --validate <plugin>`.
