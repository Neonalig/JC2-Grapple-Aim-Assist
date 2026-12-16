# JC2 Grapple Aim Assist

![Grapple Aim Assist](artwork/cover.png)

Requires Asset Composition 0.7.5 or later.

Keep the grapple icon on geometry, destructibles and vehicles when the crosshair moves past their edges. The hook follows the retained point as a target moves. Gun aim and the main crosshair use the stock aim point.

Aim assist works on foot and in the air for the first grapple shot, including shots at moving targets. It uses JC2's normal grapple range and leaves second-anchor aiming to the game.

The normal retention limits use JC3's `grappling_hook.gtunec`. Slow aim allows 8% of the field of view, a quick turn widens the margin to 25% for one second, and movement at 3 m/s or faster uses 30%. The general and flick margins can be tuned separately. The mod uses stock JC2 target acquisition and checks the retained surface for obstructions.

See [installation, settings, and playtest](INSTALL.md).
