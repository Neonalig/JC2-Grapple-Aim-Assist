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
4. With a gun equipped, aim from an ally into empty sky. The spinning grapple icon should stay green on the ally. Aim from the ally to the ground and check that the icon and the gun crosshair follow stock aim.
5. While the grapple icon is held on a target, Alt-Tab away and back. Repeat after opening the pause menu. If the game closes, save `JC2GrappleAimAssist.log`. The preview records focus changes, exceptions and the game exit stack there.
6. Aim just past a nearby roof toward a building beyond grapple range. If the icon stays on the near roof, fire and check that the hook hits the roof. Repeat with a red or green target against empty sky to check the held icon's tint.

The preview restores stock instructions at the start of a focus or display change. It rearms the assist after focus stabilizes and a stock gameplay update completes.

## Alt-Tab Isolation

To check the game with the diagnostics alone, set `TraceOnly=1` and `Logging=1`, restart, and repeat the test in the same display mode. The log should say `Trace-only mode is active`. Restore `TraceOnly=0` for the full mod.

Set `TraceOnly=0` and `DiagnosticMode=HooksOnly` to install the gameplay and HUD hooks with stock behavior. Alt-Tab after the log says `Hooks-only mode is active`. If the game stays open, try `DiagnosticMode=NoHud`. This keeps grapple retention and firing active with the stock icon position and color. Hold a snag and Alt-Tab again. Restore `DiagnosticMode=Full` for regular gameplay.

To test borderless windowed mode with the full mod, add `/windowed /borderless` to JC2's Steam launch options and restart.

To uninstall, exit the game and remove the ASI and INI.
