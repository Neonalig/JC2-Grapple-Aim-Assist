# Grapple Aim Assist

![Grapple Aim Assist](artwork/cover.png)

The grapple keeps its target as the crosshair slips past an edge. A reachable target under the crosshair takes priority. The hook follows moving targets and corrects near misses. Gun aim stays unchanged.

Aim assist works on foot and in the air for the first grapple shot, including shots at moving targets. Choose 1x, 1.5x (default), 2x, 3x, 5x or 10x range. The chosen range also holds after the hook attaches. Click on Miss plays a dry click instead of launching into empty space by default. A shot still fires when Rico's fall carries the hook onto a surface just beyond range. The game handles second-anchor aiming.

Step Over lets Rico jump onto a clear roof from a wall grip. Hold Move Forward just below the edge. Pull back to cancel the assist.

The normal retention limits use JC3's `grappling_hook.gtunec`. Slow aim allows 8% of the field of view, a quick turn widens the margin to 25% for one second, and movement at 3 m/s or faster uses 30%. The general and flick margins can be tuned separately. The mod uses stock JC2 target acquisition and checks the retained surface for obstructions.

Requires Steam Just Cause 2 (Win32 1.0.0.2), a Win32 ASI loader and [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition). See [installation and settings](INSTALL.md).

## Build

Check out Asset Composition and [Vortex Extension](https://github.com/Neonalig/JC2-Vortex-Extension) beside Grapple Aim Assist. Run from the workspace root in PowerShell 7.4 or later.

```powershell
& './Vortex Extension/build-fomods.ps1' -Project 'Grapple Aim Assist'
```

[Nexus Mods](https://www.nexusmods.com/games/justcause2/mods) | [Download Vortex](https://www.nexusmods.com/site/mods/1) | [MIT license](LICENSE)

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
