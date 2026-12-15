# Install

Requires Just Cause 2 for Steam, Win32 executable 1.0.0.2, and a Win32 ASI loader that calls `InitializeASI`.

1. Exit Just Cause 2.
2. Install the ZIP in Vortex or extract the game files beside `JustCause2.exe`. For manual installation, skip the `fomod` folder.
3. Start the game.

Edit `JC2GrappleAimAssist.ini` and restart to change the settings. `Enabled=0` disables the assist. `SnapDegrees=1.5` sets the angular margin. `Logging=1` creates `JC2GrappleAimAssist.log`.

## Preview Test

1. Aim at the edge of a distant building. Move slightly off the edge and tap Grapple while the grapple indicator remains visible. The hook should land near the last valid point. Repeat while falling and under the parachute.
2. Aim farther off the edge or wait for the indicator to disappear. Try moving behind nearby cover. The assist should let go and the normal reticle should take over.
3. Repeat with a gun equipped. The gun and main crosshair should follow the mouse. Test a moving vehicle and a second tether anchor with Independent Tether installed.
4. If a shot misses where the indicator held, save the diagnostic log and record the approach and crosshair in a short clip.

To uninstall, exit the game and remove the ASI and INI.
