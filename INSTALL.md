# Install

Requires Just Cause 2 for Steam, Win32 executable 1.0.0.2, and a Win32 ASI loader that calls `InitializeASI`.

1. Exit Just Cause 2.
2. Install the ZIP in Vortex or extract the game files beside `JustCause2.exe`. For manual installation, skip the `fomod` folder.
3. Start the game.

Edit `JC2GrappleAimAssist.ini` and restart to change the settings. `Enabled=0` disables the assist. `SnapMode=JC3` scales retention with the camera FOV and uses a wider margin at 3 m/s or faster. Set `SnapMode=Fixed` to use `SnapDegrees` instead. `Logging=1` creates `JC2GrappleAimAssist.log`.

## Preview Test

1. Aim at the roof edge of a distant building. Slowly move into the sky and stop just past the edge. The spinning grapple icon should stay at the roof. Tap Grapple and check that the hook lands there.
2. Flick off the edge and stop farther from the roof. On foot, the wider margin should narrow after about one second. Also check that the assist lets go behind cover or when you aim at another target. Repeat while falling and under the parachute.
3. Repeat with a gun equipped. The gun and main crosshair should follow the mouse. Test a moving vehicle and a second tether anchor with Independent Tether installed.
4. If a shot misses where the indicator held, save the diagnostic log and record the approach and crosshair in a short clip.

To uninstall, exit the game and remove the ASI and INI.
