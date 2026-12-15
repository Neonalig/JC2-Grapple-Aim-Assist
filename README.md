# JC2 Grapple Aim Assist

![Grapple Aim Assist](artwork/cover.png)

Keep the grapple indicator on a fixed surface when the crosshair moves slightly past its edge. The hook uses the retained target. Gun aim and the main crosshair use the stock aim point.

The preview supports a first grapple shot at fixed surfaces. The stock path handles moving targets, wall hangs, and aiming a second tether anchor.

The default retention limits come from JC3's shipped `grappling_hook.gtunec`. The normal limit is 0.25 times the camera FOV. At 3 m/s or faster, the limit is 0.30 times the FOV. The preview keeps JC2's stock target acquisition and verifies the previous surface with a fresh ray. JC3's small-input branch and candidate scoring are outside this preview.

See [installation, settings, and playtest](INSTALL.md).
