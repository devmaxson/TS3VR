# Local diagnostics

TS3VR · Local diagnostics

Setup and the mod record technical events on this PC. TS3VR does not upload them, read Windows event history or collect crash memory dumps.

The logs can include game and setup versions, language, startup checks, OpenXR status, known module flags, error codes, GPU vendor and model codes, logical processor count, rounded memory size, per-eye resolution and timing summaries by game mode. They can also show whether you used one or both grips, whether input was blocked and whether movement, zoom or a map focus point was active. They use elapsed times and do not include hand positions or screenshots. Hardware details can help distinguish a device.

Press Windows + R and enter %LOCALAPPDATA%\TS3VR\Logs or choose “Logs” in setup. TS3VR-Latest.log covers the latest game launch. After one more launch, use TS3VR-Previous.log. Each file holds up to 256 KiB. TS3VR-Support.txt keeps up to 256 KiB of combined setup and game history. Other local logs rotate separately. An explicit logging opt-out from an earlier version is respected.

Review the relevant game log and remove any personal information before sharing it. Only share TS3VR-Support.txt privately if asked. Never share your installation record, paths, saves or the entire folder. “Copy file” puts the selected file on the clipboard. “Report a bug” opens GitHub in your browser. You decide what to attach.

Closing the game and deleting the Logs folder clears local diagnostic history. Uninstalling the mod can leave settings and logs behind. Starting the mod or setup again can create new logs. If you post on GitHub, its own privacy policy applies.
