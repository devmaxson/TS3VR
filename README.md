# TS3VR · Unofficial VR Mod for The Sims 3

The Sims 3, now in VR!

TS3VR is a free, unofficial PC VR mod for The Sims 3 by **devmaxson**. Hold your neighbourhood in your hands, visit your Sims at home and furnish a room from inside it.

## Download

**Public beta v0.9.0** for The Sims 3 on Windows, game build **1.67.2.024037**. Setup checks the game files before installing. Other builds and storefront combinations are unverified.

[Download TS3VR-Setup.exe](https://github.com/devmaxson/TS3VR/releases/download/v0.9.0/TS3VR-Setup.exe) · [Release notes and checksum](https://github.com/devmaxson/TS3VR/releases/tag/v0.9.0) · [Deutsche Anleitung](DEUTSCH.md)

## Installation

1. Start The Sims 3 once, then close the game and launcher. Back up your saves.
2. Download **TS3VR-Setup.exe** from [Releases](https://github.com/devmaxson/TS3VR/releases). You can check the unsigned installer against the SHA256SUMS.txt file for your release.
3. Run setup, check the base game and player data folders and select **Install**.
4. Connect your headset and start The Sims 3 the way you normally do. Open **VR Options** in the game to change the controls.

For a guided introduction, choose **New Game**. Create a household or pick one from the library. If the game's tutorial is enabled, the VR instructions start after your household moves in.

Setup prepares the hands, control graphics, crystal and settings layout on your PC using your own copy of the game. It does not replace the game executable. You can still play on your monitor when no compatible headset is available.

Already using TS3VR? Close the game and launcher, run the new setup and select **Update**. Your VR preferences stay in place. Setup also offers **Repair** and **Uninstall**. You can keep your VR preferences when you uninstall. Removing VR preferences does not reset the game's tutorial.

### Troubleshooting

**Game starts on your monitor?** Connect the headset before starting the game. Check that the active OpenXR runtime supports 32-bit applications.

**Setup cannot find the game?** Choose the base game folder. Setup checks the files against the supported build. Leave any existing graphics wrapper in place and check compatibility before installing.

**Windows blocked access to a folder?** Check Windows Security for the affected file and follow the instructions in setup. Keep your protection enabled.

## Requirements

* A copy of The Sims 3 for Windows. The supported build is **1.67.2.024037**. Expansion combinations have not all been tested.
* 64-bit Windows, .NET Framework 4.8, a Vulkan-capable graphics driver and the game's DirectX 9 prerequisites.
* An OpenXR headset, a runtime with 32-bit support and two tracked controllers.

### Beta limitations

Keep the desktop game window accessible. If a colour picker or prompt is missing in VR, use the mouse in the desktop window or press Esc to close the dialog. Distant buildings may look simpler in the town overview. This exact build has not yet been tested in a headset.

## Controls

| Action | How to do it |
| --- | --- |
| Move around | Hold a grip button away from a panel and move your hand. Lift your hand to move towards the ground. |
| Turn and zoom | Hold both grips. Turn your hands around each other to rotate the view. Move them apart to zoom in or together to zoom out. |
| Select | Point at a button, Sim or object and press the trigger. |
| Find your controls | Turn your left palm towards you for household controls, wishes and modes. Turn it over for time, funds and queued actions. |
| Tilt the panels on your hands | In **VR Options**, use **Hand panel angle** to tilt them towards your fingertips or wrists. Choose 0° to reset the angle. |
| Turn in the VR Hub | Aim the right controller away from the screen, let the stick return to the center, then move it left or right. |
| Show the pointer again | After six seconds of inactivity in the world, point at a control or squeeze the trigger lightly to bring the pointer back. |
| Move a panel | Grip its edge, move it and let go. Bring it back to your hand to dock it. A shared queue follows the time controls. You can move the queue separately. |
| Lock or unlock a panel | Hold the edge of a floating panel and hold the trigger. The edge turns gold when locked and briefly flashes green when unlocked. |
| Open the options menu | Move the right stick to the left. On a Vive wand, touch the left side of the right trackpad. |
| Use the pie menu | Hold the trigger, point at an action and release it. With **Use stick** enabled in **VR Options**, tap the trigger, choose an action with the same controller’s stick or touchpad and tap the trigger again. |

## Bugs and feedback

Post on [my Discord](https://discord.gg/KzWw8BFdrS) or [report an issue on GitHub](https://github.com/devmaxson/TS3VR/issues). English and German are both welcome. One report is enough.

### What to attach

Include the mod version, game build, headset, runtime and the steps that reproduce the problem. Tell us what you expected and what happened. Leave screenshots and support reports out of public issues.

### Find your support report

In setup, select **View report**. If a report is available, select **Show file in folder** to find `TS3VR-Support.txt`.

Keep reports, file paths and saved games out of public issues. Nothing is sent automatically. See [Privacy](PRIVACY.md) and [Security](SECURITY.md).

Happy Simming!

## AI Usage

This mod was made with the help of AI, but designed and tested by me. I still have worked on this mod for months, every decision and every change was made by me. AI took care of the implementation.
I know that AI usage is often associated with something negative, but please, do not underestimate the amount of work and time that went into this mod just because of vibecoding. There are no magic buttons. :)

## Source code

See [BUILDING.md](BUILDING.md) to build the mod. TS3VR is licensed under the [Mozilla Public License 2.0](LICENSE). See [third-party notices](THIRD-PARTY-NOTICES.md) for included dependencies.

TS3VR is an independent fan project and is free of charge. The Sims 3 and its game content belong to their respective rights holders. This project is not endorsed by or affiliated with EA or its licensors.
