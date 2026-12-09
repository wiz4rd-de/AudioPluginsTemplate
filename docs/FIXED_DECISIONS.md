# Was nach dem ersten Release nicht mehr geändert werden darf

Hosts speichern bestimmte Werte in Projekten, Presets, Automationsdaten und Plugin-Caches.
Ändert sich einer davon nach einem öffentlichen Release, erkennen Hosts das Plugin nicht wieder.
Projekte laden dann ohne Plugin, Automation geht verloren oder der Host sieht zwei verschiedene
Plugins. **Vor dem ersten Release** alles in dieser Liste festlegen und prüfen.

| Was | Wo im Template | Was beim Ändern passiert |
|---|---|---|
| Hersteller-Code (4 Zeichen) | `TEMPLATE_MANUFACTURER_CODE` in `CMakeLists.txt` | AU/VST3 erkennen das Plugin nicht wieder |
| Plugin-Code (4 Zeichen, pro Plugin eindeutig) | `PLUGIN_CODE` in `plugins/<Name>/CMakeLists.txt` | wie oben, VST3-Klassen-ID ändert sich |
| Plugin-Name/Target `<Name>` | Verzeichnis-/Targetname | Dateiname, Bundle-ID, LV2-URI, CLAP-ID und State-Typ hängen daran |
| Bundle-ID | `TEMPLATE_BUNDLE_ID_PREFIX` + `<Name>` | macOS/AU und CLAP-ID ändern sich |
| LV2-URI | `TEMPLATE_LV2_URI_PREFIX` + `<Name>` | LV2-Hosts finden das Plugin nicht mehr |
| CLAP-ID | wie Bundle-ID (`add_template_plugin`) | CLAP-Hosts finden das Plugin nicht mehr |
| Plugin-Typ (instrument/effect/midi_effect) | `TYPE` | AU-Typ (`aumu`/`aufx`/`aumi`) ist Teil der AU-Identität |
| Bus-Layout: Anzahl, Reihenfolge, Ein/Ausgang der Busse | `createBusesProperties()` | Routing in Projekten (Sidechain, Aux-Ausgänge) geht kaputt; LV2-Ports verschieben sich |
| Parameter-IDs | `ParamIDs` im Processor | Automation und Presets verlieren die Zuordnung |
| Parameter-Bereich und -Skalierung (`NormalisableRange`) | `createParameterLayout()` | Hosts speichern normalisierte Werte (0..1): gleiche Automation klingt anders |
| Reihenfolge der Parameter | `createParameterLayout()` | Manche Hosts (VST3 ohne IDs, AU) adressieren per Index; neue Parameter nur hinten anfügen |
| State-Typ (Wurzel des State-Baums) | `apvts(*this, nullptr, "<Name>", ...)` | gespeicherte States werden als fremd abgelehnt |

`midi_effect` ist in `add_template_plugin` vorgesehen, aber von keinem Beispiel abgedeckt.

## Wie die Versionierung damit umgeht

Ändern lässt sich nach dem Release vieles trotzdem, nur **additiv** und **mit Versionsnummer**:

### Parameter

- Jeder Parameter hat eine `juce::ParameterID { "id", versionHint }`. Der Version-Hint ist die
  Plugin-Version, mit der der Parameter **hinzugekommen** ist (ganze Zahl, steigend). AU nutzt
  ihn, um die Reihenfolge stabil zu halten, wenn Parameter dazukommen.
- Neue Parameter bekommen einen höheren Version-Hint und werden **hinten** angefügt.
  Beispiel: `ExampleGain` hat `lookahead` mit Hint `2`, weil der Parameter erst in Version 2
  dazukam.
- Parameter **nie umbenennen oder löschen**. Nicht mehr benötigte Parameter bleiben bestehen und
  werden ignoriert (oder im UI versteckt).
- Bereich oder Skalierung nicht ändern. Braucht man einen anderen Bereich, gibt es einen neuen
  Parameter, der alte wird per Migration übersetzt.

### State

- `tmpl::saveVersionedState()` schreibt den APVTS-State mit dem Attribut `stateVersion`.
  States ohne Attribut gelten als Version 0.
- Ändert sich der gespeicherte Inhalt so, dass alte States nicht mehr unverändert passen,
  wird `stateVersion` im Processor erhöht und in der Migrations-Funktion ein Schritt ergänzt:

  ```cpp
  static constexpr int stateVersion = 2;

  static void migrateState(juce::ValueTree& state, int fromVersion)
  {
      if (fromVersion == 1)
      {
          // v2 hat "lookahead" eingeführt: alte Projekte laden explizit ohne Lookahead.
      }
  }
  ```

- `tmpl::loadVersionedState()` ruft die Migration **pro Versionsschritt** auf (0→1, 1→2, …),
  danach ersetzt der Baum den aktuellen State. Fehlende Parameter setzt die APVTS auf ihren
  Default. Ist ein State **neuer** als das Plugin, wird geladen, was bekannt ist
  (`StateLoadResult::loadedFromNewer`). Fremde oder kaputte Daten ändern nichts.
- Jede Migration bekommt einen Test, der einen echten alten State (als XML im Test) lädt. Vorbild:
  `ExampleGain: version 1 state (before lookahead existed) loads`.

### Bus-Layouts

Busse nicht entfernen oder umsortieren. Neue Busse nur **hinten** und standardmäßig
**deaktiviert** anfügen. Dann bleiben vorhandene Projekte gültig. Neue unterstützte
Kanalkombinationen in `isBusesLayoutSupported()` sind unkritisch, das Entfernen
unterstützter Kombinationen dagegen nicht.
