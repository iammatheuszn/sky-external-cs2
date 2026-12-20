# Sky External

External overlay for Counter-Strike 2.

## Build

Extract or clone the complete repository. Open `Sky External.sln`, select
`Release | x64`, then build the solution. Do not send only the `.sln` or `.vcxproj`.

Prerequisites: Windows x64, Visual Studio 2022 with an up-to-date MSVC v143
toolset, or Visual Studio 2026 with MSVC v145; install Desktop development with
C++, a Windows 10/11 SDK and C++ CMake tools for Windows. Use the CMake bundled
with your Visual Studio installation (minimum project requirement: CMake 3.24).
The code requires C++23 library support. The available supported toolset and
matching Visual Studio generator are selected automatically.

The original GUI, Vesta sources, D3DX package and pinned dependency source
archives are included under `Sky External/external`. No sibling `Stopped Gui Cs2`
folder, `D:` drive, Git installation or dependency download is required to build.
Keep that directory intact. Build outputs are under `x64/Release`; distribute
the executable together with the DLLs and license notices in that directory.

For a Developer PowerShell prompt, from the repository root:

```powershell
msbuild '.\Sky External.sln' /m /p:Configuration=Release /p:Platform=x64
```

Other operating systems and 32-bit builds are not supported. A successful build
on one machine does not certify every compiler version or runtime environment.

## Features

- **Aimbot** — key bind, hold/toggle mode, team and visibility checks, maximum distance, horizontal/vertical smoothing, hitbox selection, elliptical FOV and color.
- **Triggerbot** — key bind, hold/toggle mode, target mode, delay, hit chance, minimum damage, hitbox mask, visibility/team checks, autowall, prediction, auto-stop and randomization.
- **RCS** — recoil control with adjustable strength.
- **ESP Players** — boxes, corner boxes, box fill/outline, skeleton, bone markers, head circle, view lines, China hat, health/armor bars and text, name, distance, money, weapon icon/text/ammo, offscreen arrows and chams, with individual colors and positions.
- **ESP Team** — toggleable teammate visuals with the same player ESP options.
- **ESP World** — dropped weapons, C4, chickens, hostages, grenades/projectiles, bomb indicator, timers and distance limit, with icon/name styles and colors.
- **Chams** — color-selectable player chams with clean restore.
- **Grenade Helper** — grenade lineup helper with map data, target markers and cast controls.
- **Radar Web** — private per-match web radar hosted through a temporary Cloudflare tunnel, with live players, projectiles, bomb, map layers, status and copy-link support.
- **Exploits** — Reveal Radar, FOV Changer, Aspect Ratio, No Flash, Bunny Hop, Jump Bug, Edge Jump, Crosshair Scope and Auto Accept.
- **Overlay panels** — Watermark, Features List, Spectator List and Bomb Panel with drag positioning.
- **Menu** — Inter font interface, accent color, mascot branding, splash animation, Stream Mode, Unload, profiles and per-feature configuration.
