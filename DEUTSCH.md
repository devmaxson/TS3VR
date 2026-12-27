# TS3VR · Schnellstart für die öffentliche Beta v0.9.0

[English](README.md) · [Nutzungsbedingungen](PERMISSIONS.txt) · [Datenschutz](PRIVACY.md)

Zum Spielen brauchst du nur [TS3VR-Setup.exe](https://github.com/devmaxson/TS3VR/releases/download/v0.9.0/TS3VR-Setup.exe). Die Prüfsumme findest du in den [Versionshinweisen](https://github.com/devmaxson/TS3VR/releases/tag/v0.9.0).

## Vor der Installation

Die Beta unterstützt die Windows-Spielversion **1.67.2.024037**. Das Setup prüft die Spieldateien. Andere Versionen und die einzelnen Vertriebswege sind ungeprüft. Für diesen Build steht der Test im Headset noch aus.

* Du brauchst deine eigene Ausgabe des Grundspiels, 64-Bit-Windows, .NET Framework 4.8, einen Vulkan-fähigen Grafiktreiber und die DirectX-9-Komponenten des Spiels.
* Für VR brauchst du zwei getrackte Controller und eine aktive OpenXR-Laufzeit mit Unterstützung für 32-Bit-Anwendungen.
* Starte das Grundspiel vorab einmal, beende Spiel und Launcher und sichere deine Spielstände.
* Das Setup ist unsigniert. Vergleiche seine SHA-256-Prüfsumme mit den Versionshinweisen. Bei einer Abweichung oder Sicherheitswarnung brich ab. Lass den Windows-Schutz eingeschaltet.

## In drei Schritten ins Spiel

1. Öffne **TS3VR-Setup.exe**. Prüfe den Ordner des Grundspiels und den Spielerdatenordner mit deiner `Options.ini`.
2. Wähle **Installieren**. Folge bei Bedarf den Hinweisen zum Mods-Ordner. TS3VR erzeugt benötigte Dateien lokal aus deinem Spiel. Die Spiel-EXE bleibt unverändert.
3. Verbinde dein Headset, aktiviere OpenXR und starte **Die Sims 3** wie gewohnt. Ohne 32-Bit-OpenXR bleibt die Monitoransicht.

Wähle für den Einstieg **Neues Spiel**. Erstelle einen Haushalt oder wähle einen aus der Bibliothek. Wenn das Tutorial im Spiel aktiviert ist, beginnt die Einführung in die VR-Steuerung nach dem Einzug.

Falls Windows den Zugriff auf den Sims-Ordner verhindert, öffnet **Zugriff zulassen …** die App-Freigaben in Windows-Sicherheit. Wenn du der geprüften TS3VR-Anwendung vertraust, füge sie unter „Zuletzt blockierte Apps“ hinzu. Wähle anschließend **Wiederholen**. Alternativ klicke auf **Datei kopieren & Ordner öffnen** (bei mehreren Elementen **Dateien kopieren & Ordner öffnen**) und füge die Datei bzw. Dateien im geöffneten Ordner ein (Strg+V). Die Installation wird anschließend automatisch fortgesetzt. Läuft der Launcher nach dem Beenden des Spiels noch, schließe ihn über den Infobereich der Windows-Taskleiste.

Bei einer zu schmalen Auflösung bietet das Setup die automatische Anpassung an deinen Bildschirm an. Wenn du deine bisherige Auflösung behalten möchtest, entferne das Häkchen. Unter **Optionen → Grafik** kannst du die Einstellung jederzeit ändern. Die Auflösung des Headsets wird separat eingestellt.

## Bedienung

| Was du tun möchtest | So geht es |
| --- | --- |
| Haushalt, Wünsche und Modi aufrufen | Drehe die linke Handfläche zu dir. Auf dem Handrücken findest du Zeitsteuerung, Geld und Warteschlange. Die Bedienseite lässt sich spiegeln. |
| Auswählen | Ziele mit der anderen Hand und drücke den Trigger. |
| Handfenster neigen | Wähle in den **VR-Optionen** unter **Neigung der Handfenster** den Winkel zu den Fingerspitzen oder zum Handgelenk. Mit 0° stellst du den ursprünglichen Winkel wieder her. |
| Im VR-Hub drehen | Zeige mit dem rechten Controller am Bildschirm vorbei. Lass den Stick in die Mitte zurückkehren und bewege ihn dann nach links oder rechts. |
| Zeigestrahl einblenden | Der Strahl verschwindet nach sechs Sekunden ohne Eingabe in der Spielwelt. Zeige auf eine Schaltfläche oder drücke den Trigger leicht, um ihn wieder einzublenden. |
| Panel verschieben | Greife den Rand mit Grip, verschiebe ihn und lass los. Zum Andocken führst du das Panel zur gewünschten Handseite. |
| Panel fixieren und lösen | Halte den Rand eines frei schwebenden Panels mit einer Hand und halte den Trigger gedrückt. Gold zeigt die Fixierung an. Beim Lösen leuchtet der Rand kurz grün. |
| Welt bewegen und skalieren | Halte abseits der Fenster eine Grifftaste gedrückt und bewege die Hand. Mit beiden Grifftasten kannst du die Ansicht drehen. Ziehe die Hände auseinander, um näher heranzuzoomen. |
| Warteschlange mitnehmen | Nimm die Zeitsteuerung von der Hand. Die Warteschlange folgt ihr, auch wenn erst beim Verschieben eine Aktion hinzukommt. Du kannst sie auch einzeln abnehmen. |
| Optionenmenü öffnen | Bewege den rechten Stick nach links. Beim Vive-Controller berührst du die linke Seite des rechten Touchpads. |
| Aktion wählen | Halte den Trigger gedrückt, zeige auf die Aktion im Kreismenü und lass den Trigger los. |
| Mit dem Stick auswählen | Aktiviere in den **VR-Optionen** beim **Kreismenü** die Einstellung **Mit Stick**. Drücke kurz den Trigger. Wähle die Aktion mit dem Stick oder Touchpad desselben Controllers und drücke erneut den Trigger. |

### Neue Stadt und Haushalt

Wähle mit dem Strahl einen Haushalt und ein verfügbares Grundstück. In „Erstelle einen Sim“ kannst du mit dem Trigger auf einen Körperbereich zeigen und ihn auswählen. Halte den Trigger gedrückt und bewege den Controller, um deinen Sim oder dein Tier zu drehen. Zeige zum Scrollen auf eine Liste und halte den rechten Stick in die gewünschte Richtung.

Möchtest du die Einführung erneut spielen? Wähle im Hauptmenü **Tutorial zurücksetzen** und starte ein neues Spiel. Deine bisherigen Spielstände bleiben erhalten.

In der Stadtübersicht können Gebäude vereinfacht erscheinen. Neue Städte, Tutorial und Tiergestaltung sind noch in der Erprobung. Lass das Spielfenster am Monitor erreichbar. Fehlt in VR ein Farbwähler oder ein Hinweis, kannst du dort fortfahren oder ein Dialogfenster mit Esc verlassen. Nenne bei Problemen im Tutorial bitte auch den aktuellen Schritt.

## Update, Reparatur und Entfernung

Schließe das Spiel und den Launcher. Öffne das neue Setup und wähle **Aktualisieren**. Deine VR-Einstellungen bleiben erhalten.

Öffne das Setup bei Bedarf erneut. **Reparieren** stellt fehlende Komponenten wieder her. **Mod entfernen** entfernt TS3VR. Mit dem Häkchen „Auch meine VR-Einstellungen entfernen“ kannst du deine Panelpositionen, Steuerungs- und VR-Grafikeinstellungen zurücksetzen. Standardmäßig bleiben sie für eine spätere Neuinstallation erhalten. Die Tutorialeinstellungen des Grundspiels bleiben in beiden Fällen bestehen. Die lokalen Protokolle bleiben verfügbar.

### Bericht finden

Wähle im Setup **Bericht ansehen**. Liegt ein Bericht vor, findest du die Datei `TS3VR-Support.txt` über **Datei im Ordner zeigen**. Es wird nichts automatisch gesendet.

### Bei Problemen

Eine fremde `d3d9.dll` im Spielordner wird geschützt. Überschreibe keine fremden Dateien und tausche keine Spiel-EXE aus.

Melde Fehler auf [meinem Discord](https://discord.gg/KzWw8BFdrS) oder [auf GitHub](https://github.com/devmaxson/TS3VR/issues). Eine Meldung genügt. Nenne die Modversion, die Spielversion, den Vertriebsweg und die Schritte bis zum Fehler. Bitte poste keine Protokolle, privaten Pfade, Spielstände oder Bildschirmfotos öffentlich.

TS3VR ist kostenlos und unabhängig von EA. Der eigene Programmcode steht unter der [Mozilla Public License 2.0](LICENSE). In der [Bauanleitung](BUILDING.md) erfährst du, wie du die Mod selbst erstellst.
