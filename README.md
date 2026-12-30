<p align="center"><img src="images/banner.jpg" alt="StormworkVR: a rescuer wearing a VR headset steers a boat through a storm" width="100%"></p>

<p align="center"><b>English</b> · <a href="README.fr.md">Français</a></p>

# StormworkVR

**Take the helm with your own hands.** StormworkVR is a free VR mod for *Stormworks: Build and Rescue*. Climb aboard, turn the key, grab the wheel and head out into the storm. The goal: never reach for the keyboard or the mouse.

> **[Download version 1.0](../../releases/latest)**, free, for Windows and SteamVR. This is the first public version: if something goes wrong, use the forms below.

![Flying a helicopter over the coast, one hand on the stick, your own arms and legs in view](images/helicoptere.jpg)

## What your hands can do

| Action | What you can take hold of |
|---|---|
| **Drive and fly** | boat helm, steering wheel, handlebars, plane and helicopter sticks, control handles, space seat. In a cockpit, your right thumb works the throttle and the pedals while you look around with your head |
| **Operate** | buttons, key, throttle lever, keypad, crank, hand pump, valve |
| **Get around** | climb ladders, swim and dive, haul yourself aboard from the water, open doors and hatches |
| **Carry** | flashlight, radio, tools: one item in each hip holster, the rest in the compartments of a backpack you hold open, passed from hand to hand as you like |
| **Use** | binoculars you raise to your eyes, a remote control held flat, weapons you aim through their sights or red dot and reload by hand; a ring shows where each item goes back |

## What it feels like

- **You have a body.** A normal adult's body, in your character's colours, that follows your moves, with a belt and a backpack that really hang on it. Prefer plain gloves? One setting is enough.
- **Your hands have weight.** Walls stop them, they close around what they hold, and the controllers let you feel the contact.
- **The cockpit leans, not your stomach.** Bank a helicopter and the cabin stays put around you while the horizon tilts outside.
- **Water pushes back.** A flat palm drives you forward, an edge slices through. You glide, you dive, and you feel the current in your hands.
- **Everything is on your forearm.** Map, game menus, keyboard and settings sit on a tablet strapped to your left arm. Nothing floats in front of you unless you ask for it.
- **You can build in VR.** The workbench opens in a large, sharp window: point to place a part, use the thumbsticks to fly around your build, turn parts, undo, copy, erase.
- **VR or screen, whenever you like.** Press Ctrl+Tab to switch either way.
- **Your key bindings are respected.** If you changed the controls in Stormworks, the mod sends yours.
- **Your game stays untouched.** No game file is changed. The mod loads in memory and is gone when the game closes.

| At the helm | On your forearm | In your hands |
|---|---|---|
| ![A boat helm held with both hands](images/barre.jpg) | ![The tablet strapped to the left forearm, a finger about to touch it](images/tablette.jpg) | ![A remote control held flat with both hands above a workbench](images/objets.jpg) |

## Where the mod stands

| State | Features |
|---|---|
| Tried in a real headset | walking, jumping, swimming, ladders, climbing out of the water, wheel doors, key, boat helm, steering wheel, visible body, forearm tablet and menus, passing an item from hand to hand, binoculars, weapons, driving and flying with the thumbsticks, the sharper image shaped to your headset |
| New in version 1.0, seen in the game with a simulated headset | building at the workbench, English menus |
| Also seen with a simulated headset, not worn yet | flying with a hand on the stick, handlebars, space seat, reloading a weapon, crank, pump, valve, sliding door |
| Still to do | higher frame rate, trying multiplayer |

## Install

1. Download `StormworkVR-1.0.0.zip` from the [latest release](../../releases/latest) and extract the whole folder anywhere you like.
2. Open SteamVR, then start `StormworkVR.exe`. It launches Stormworks through Steam and loads the mod.
3. Put on your headset. Press Ctrl+Tab to switch between VR and the screen.

Windows or your antivirus may warn you: the program is not signed, and it loads a module into the game. Only download it from this page. To remove the mod, delete its folder.

## What you need

- *Stormworks: Build and Rescue* on Steam, 64-bit Windows
- SteamVR and a compatible headset with two controllers
- A strong graphics card: the game is drawn twice, once per eye

Tried with a Meta Quest 3S over Steam Link and a laptop GeForce RTX 5060. Other headsets have not been checked. The mod speaks English and French.

**Multiplayer has not been tested.** On someone else's server, ask the host first.

**Close any game protected by an anti-cheat** before you start the mod.

## Stormworks was updated?

Keep playing in VR: the mod is not tied to a version of the game and never refuses one. If an update breaks something, [tell me with this form](../../issues/new?template=incompatible.yml) and I will update the mod. Last version checked: v1.15.33.

The first line of `swvr_hook.log`, next to the mod, gives the version of the mod and of the game. Please attach that file: it nearly always shows what changed.

Something else wrong? [Report a problem](../../issues/new?template=defaut.yml).

## Read or build the code

The source code of the released version is in this repository, so that anyone can check what the program does. The comments are in French. It stays under the [license](LICENSE): you may read it, build it and change it for yourself, not redistribute it.

To build it on Windows, with Visual Studio 2022 or later and its C++ and CMake tools:

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

You get `StormworkVR.exe` and `swvr_hook.dll` in `build/Release`.

## Support the creator

The mod is free and complete for everyone. A donation rewards its author's work: it is optional and unlocks nothing.

[PayPal](https://www.paypal.com/donate/?hosted_button_id=LCNUQKQAJL5VS) · [Patreon](https://www.patreon.com/harmonyfidelis)

Donations go to the author of the mod, not to Geometa, which is not affiliated with this project.

## Rights

© 2026 Jérémy Salettes-Wozniak. All rights reserved, see the [license](LICENSE).

Independent project, neither affiliated with nor approved by Geometa. *Stormworks: Build and Rescue* is a trademark of its owner. The banner and the logo are illustrations made with an AI image generator; the other pictures were taken in the game; the boat was built by Peter Morin. Hand model: [WebXR Input Profiles](https://github.com/immersive-web/webxr-input-profiles), MIT license.
