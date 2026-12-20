# JC2 Grapple Aim Assist

![Grapple Aim Assist](artwork/cover.png)

Requires Asset Composition 0.11.0 or later.

Keep the grapple icon on geometry, destructibles and vehicles when the crosshair moves past their edges. A reachable target under the crosshair always takes priority. The hook follows the retained point as a target moves and steers onto it when the shot would pass just beside it. Gun aim and the main crosshair use the stock aim point.

Aim assist works on foot and in the air for the first grapple shot, including shots at moving targets. Choose 1x, 1.5x (default), 2x, 3x, 5x or 10x range. The chosen range also holds after the hook attaches. Click on Miss plays a dry click instead of launching into empty space by default. A shot still fires when Rico's fall carries the hook onto a surface just beyond range. The game handles second-anchor aiming.

The normal retention limits use JC3's `grappling_hook.gtunec`. Slow aim allows 8% of the field of view, a quick turn widens the margin to 25% for one second, and movement at 3 m/s or faster uses 30%. The general and flick margins can be tuned separately. The mod uses stock JC2 target acquisition and checks the retained surface for obstructions.

Step Over lets Rico jump onto a clear roof from a wall grip. Hold Move Forward just below the edge. Pull back to cancel the assist.

See [installation, settings, and playtest](INSTALL.md).

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
