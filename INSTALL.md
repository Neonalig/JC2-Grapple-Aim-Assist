# Install

Requires Just Cause 2 for Steam, Win32 executable 1.0.0.2, and a Win32 ASI loader that calls `InitializeASI`.

1. Exit Just Cause 2.
2. Install the ZIP in Vortex or extract the game files beside `JustCause2.exe`. For manual installation, skip the `fomod` folder.
3. Start the game.

Change the options in Vortex or edit `JC2GrappleAimAssist.ini` and restart the game. `GeneralMargin` and `FlickMargin` accept `Half`, `Normal` and `Double`. `FlickMargin=Off` keeps the general margin through quick turns. Set `Geometry`, `Objects` or `Vehicles` to `0` to use stock aim for that category. `Enabled=0` disables the assist. `Logging=1` creates `JC2GrappleAimAssist.log`.

## Preview Test

1. Aim at the roof edge of a distant building. Slowly move into the sky and stop just past the edge. The spinning grapple icon should stay at the roof. Tap Grapple and check that the hook lands there.
2. Flick off the edge and stop farther from the roof. On foot, the wider margin should narrow after about one second. Also check that the assist lets go behind cover or when you aim at another target. Repeat while falling and under the parachute.
3. Repeat with a stationary destructible and a moving vehicle. Check that the icon tracks each target and the hook attaches to it. Break or obscure a retained target and check that the icon releases.
4. Equip a gun and look from an ally toward an empty area. Check that the centered crosshair loses its green tint with stock timing. Try a second tether anchor with Independent Tether installed.
5. If a shot misses where the icon held, save the diagnostic log and record the approach and crosshair in a short clip.

To uninstall, exit the game and remove the ASI and INI.
