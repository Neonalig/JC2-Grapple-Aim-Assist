# JC2 Grapple Aim Assist

![Grapple Aim Assist](artwork/cover.png)

Keep the grapple indicator on a fixed surface when the crosshair moves slightly past its edge. The hook uses the retained target. Gun aim and the main crosshair use the stock aim point.

The preview supports a first grapple shot at fixed surfaces. The stock path handles moving targets, wall hangs, and aiming a second tether anchor.

The retention limits use JC3's `grappling_hook.gtunec`. Slow aiming allows 8% of the field of view. A quick turn gives 25% for one second, using the speed of JC2's aim ray to measure the turn. At 3 m/s or faster, Rico gets 30%. The mod uses stock JC2 target acquisition and checks the retained surface for obstructions. The spinning grapple icon follows the retained point.

See [installation, settings, and playtest](INSTALL.md).
