# TS3VR: Unofficial VR Mod for The Sims 3

The Sims 3, now in VR!

TS3VR is a free, unofficial PC VR mod for The Sims 3 by **devmaxson**, with motion-controlled hands, physical interactions and VR menus.

**[Join my Discord](https://discord.gg/KzWw8BFdrS)** for updates on TS3VR and my other VR mods.

## Download

[Download TS3VR](https://github.com/devmaxson/TS3VR/releases) · [Controls](#controls) · [Bugs and feedback](#bugs-and-feedback)

## Installation

1. Download the latest setup `.exe` under **Assets** on the [Releases page](https://github.com/devmaxson/TS3VR/releases).
2. Start The Sims 3 once, then close the game and launcher. Back up your saves.
3. Run the setup, check your game and player data folders and choose **Install**. If you already have TS3VR installed, choose **Update**.
4. Connect your headset and launch The Sims 3 as usual.

Choose **New Game** to learn the VR controls. If the game's tutorial is enabled, it starts once your household moves in. Open **VR Options** in the game to change the controls.

Setup uses your game files to prepare the hands and interface on your PC. You can still play on your monitor when no compatible headset is available.

### Troubleshooting

**Game starts in flatscreen?** Connect your headset before launching the game. If you use SteamVR, check that it is running and set as your OpenXR runtime. Check that the runtime supports 32-bit applications. Run setup again, check the game folder and choose **Repair**.

**Seeing mouse controls after a language change?** Start the game once in the new language and close it. If the game created a different folder in Documents, select that folder in setup and choose **Repair** or **Update**. The folder should contain **Options.ini**. Your saves and other mods stay in their original folder.

**Setup cannot find the game?** Choose the base game folder. Setup checks the files against the supported build. Leave any existing graphics wrapper in place and check compatibility before installing.

**Windows blocked access to a folder?** Check Windows Security for the affected file and follow the instructions in setup. Keep your protection enabled.

### Updating or removing TS3VR

Run the latest setup and choose **Update** or **Repair**. Your saved VR settings stay the same.

For a clean install, choose **Uninstall** even if an update is available. Tick **Also remove my VR settings** and confirm with **Uninstall**. Your game saves stay intact. Reopen setup and choose **Install**.

## Requirements

- The Sims 3 for Windows, version 1.67.2.024037
- 64-bit Windows, .NET Framework 4.8 and the game's DirectX 9 prerequisites
- A Vulkan-capable graphics driver
- An OpenXR-compatible PC VR headset, an OpenXR runtime with 32-bit support and two tracked controllers

This is a public beta. Setup checks the game files before installing. Other game builds and individual storefronts remain unverified.

## Controls

The controls below use Quest button names. Open **VR Options** to change how you use the pie menu and adjust the angle of your hand panels.

| Action | How to do it |
| --- | --- |
| Move around | Hold **Grip** away from a panel and move your hand. Lift your hand to move towards the ground. |
| Turn and zoom | Hold both **Grip** buttons. Turn your hands around each other to rotate the view. Move them apart to zoom in or together to zoom out. |
| Select | Point at a button, Sim or object and press **Trigger**. |
| Find your controls | Turn your left palm towards you for household controls, wishes and modes. Turn it over for time, funds and queued actions. |
| Tilt the panels on your hands | In **VR Options**, use **Hand panel angle** to tilt them towards your fingertips or wrists. Choose 0° to reset the angle. |
| Turn in the VR Hub | Aim the right controller away from the screen, let the stick return to the centre, then move it left or right. |
| Show the pointer again | Point at a control or squeeze **Trigger** lightly. The pointer stays visible in Build and Buy Mode. |
| Move a panel | Hold **Grip** on its edge, move it and let go. Bring it back to your hand to dock it. A shared queue follows the time controls. You can move the queue separately. |
| Lock or unlock a panel | Hold **Grip** on the edge of a floating panel and hold **Trigger**. The edge turns gold when locked and briefly flashes green when unlocked. |
| Open the options menu | Move the **right stick** to the left. On a Vive wand, touch the left side of the right trackpad. |
| Use the pie menu | Tap **Trigger** to open the menu at the target. Point at an action or choose one with the stick or touchpad, then press **Trigger** again. |
| Find a Sim | In Live Mode, point at the Sim’s portrait on your palm and press **Trigger** twice. |
| Show or hide map tags | Move the **right stick** down. The tags also appear when you zoom all the way out. |
| Check your Sim’s needs | Move the **right stick** up, then left or right to find **Needs**. Move it up again to open the panel. Move it down to go back. |

The pie menu keeps your saved settings. To use the original controls, turn off **Point or use the stick** in **VR Options**. Hold **Trigger**, point at an action and release it. You can also change where the menu opens.

## Known issues

- Some buildings look less detailed in the town overview
- A colour picker or prompt can be missing in VR. Use the mouse in the desktop game window or press Esc to close the dialog

## Bugs and feedback

If you find a bug, please post it on [my Discord](https://discord.gg/KzWw8BFdrS) in `#help-and-bugs` if you can. It's easier for me to keep track of everything there. For ideas and feedback, use `#ideas-and-feedback`.

You can also use [GitHub Issues](https://github.com/devmaxson/TS3VR/issues). **Report a bug** in setup opens the same page. One report is enough. If someone already reported the same issue on Discord or GitHub, just add your info there.

### What to attach

**Setup failed?** Tell me where you got The Sims 3, which version you have and what the error message says. You don't need a game log.

**Something went wrong in VR?** Which headset are you using and how are you connected to your PC? Please include your TS3VR and game versions and any other mods you use. Tell me what you did right before it happened, if you can reproduce it and whether you saw the same thing on your monitor and in your headset. A short video helps if it's something I need to see in VR.

Since 0.9.1, TS3VR keeps a separate log for each of your last two game sessions. One log is enough.

1. Close the game after the problem and leave it closed.
2. Press **Windows + R**, paste `%LOCALAPPDATA%\TS3VR\Logs` and press **Enter**.
3. Check **TS3VR-Latest.log**. If you have restarted the game once since the problem, choose **TS3VR-Previous.log** instead.

You can also open the TS3VR setup and choose **Logs**. Select the same log and choose **Copy file** to paste it into your report or **Show file in folder** to find it.

TS3VR saves technical events as you play. No key press is needed. The log stays on your PC. It contains no screenshots and is never uploaded automatically.

**Still on 0.9.0?** Choose **View report → Show file in folder** in the old setup. **TS3VR-Support.txt** contains setup and game history. Only share it privately if I ask for it.

Please remove any personal info from logs, screenshots and videos before sharing them publicly. If you can't find a log, you can still report the bug. See [Privacy](PRIVACY.md) and [Security](SECURITY.md).

Happy Simming!

## AI Usage

This mod was made with the help of AI, but designed and tested by me. I still have worked on this mod for months, every decision and every change was made by me. AI took care of the implementation.
I know that AI usage is often associated with something negative, but please, do not underestimate the amount of work and time that went into this mod just because of vibecoding. There are no magic buttons. :)

## Source code

See [BUILDING.md](BUILDING.md) to build the mod. TS3VR is licensed under the [Mozilla Public License 2.0](LICENSE). See [third-party notices](THIRD-PARTY-NOTICES.md) for included dependencies.

TS3VR is an independent fan project and is free of charge. The Sims 3 and its game content belong to their respective rights holders. This project is not endorsed by or affiliated with EA or its licensors.
