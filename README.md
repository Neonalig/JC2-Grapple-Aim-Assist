# JC2 Grapple Aim Assist

![Grapple Aim Assist](artwork/cover.png)

Keep the grapple icon on geometry, destructibles and vehicles when the crosshair moves past their edges. The hook follows the retained point as a target moves. Gun aim and the main crosshair use the stock aim point.

The preview supports a first grapple shot at fixed surfaces. The stock path handles moving targets, wall hangs, and aiming a second tether anchor.

The normal retention limits use JC3's `grappling_hook.gtunec`. Slow aim allows 8% of the field of view, a quick turn widens the margin to 25% for one second, and movement at 3 m/s or faster uses 30%. The general and flick margins can be tuned separately. The mod uses stock JC2 target acquisition and checks the retained surface for obstructions.

See [installation, settings, and playtest](INSTALL.md).
