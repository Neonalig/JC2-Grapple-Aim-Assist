# Install

Install [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition). Open **Mods** in the main or pause menu, choose this mod and change settings. Changes apply when you resume. For manual installation, extract the game files beside JustCause2.exe, skipping the fomod folder. Settings are saved per profile.

Requires Just Cause 2 for Steam, Win32 executable 1.0.0.2, and a Win32 ASI loader that calls `InitializeASI`.

1. Exit Just Cause 2.
2. Install the ZIP in Vortex or extract the game files beside `JustCause2.exe`. For manual installation, skip the `fomod` folder.
3. Start the game.

Change the options in the in-game Mods menu or edit an existing legacy `JC2GrappleAimAssist.ini`. Changes apply when you resume from the pause menu. `GeneralMargin` and `FlickMargin` accept `Half`, `Normal` and `Double`. `FlickMargin=Off` keeps the general margin through quick turns. Set `Geometry`, `Objects` or `Vehicles` to `0` to use stock aim for that category.

Set `RangeMultiplier` from `1` to `10` (default `1.5`). Click on Miss is enabled by default. Set `ClickOnMiss=0` to fire into empty space. The click uses effects from JC2's sound banks. Use [Independent Tether](https://github.com/Neonalig/JC2-Independent-Tether) for longer flights if installed.

Enable **Diagnostic Logging** in the Mods menu or set `Logging=1` to create `GrappleAimAssist.log` beside the game. Logging defaults to off.

## Black Market Test

In Asset Composition, choose Keep Multiple under Crash Dumps. Load a save and call the Black Market. Leave without placing an order. Open and close the PDA, grapple once, wait two seconds after release and call the Black Market again. Repeat after placing an order. Check that aim assist resumes after each menu. Check the diagnostic log for JC2's grapple availability, restoration of stock grapple instructions and rearming. Test cancelling the beacon, returning from the shop and firing while falling. If JC2 closes, save both logs and the latest dumps before restarting.

## Gameplay Checks

Step Over is on by default. Set `StepOver=0` for manual wall jumps. Grapple just below a flat roof, then directly at its edge. Hold Move Forward. Rico should release the wire, rise and land on the roof. Repeat at a low parapet or bridge rail with a landing behind it. Test a tall wall, an overhang and a vehicle. Rico should stay attached. Test a second grapple while holding forward. Pull back or deploy the parachute during a jump to cancel the assist. Save the Step Over log lines if a jump misses.

Grapple a building with aim assist. Retain a red destructible, Alt-Tab, return and reacquire the target. Change display mode and check that assist resumes. Fire again while hanging on the wall. Repeat on foot.

1. Walk and sweep the camera past roof edges for 5 to 10 seconds with Asset Composition's Frame Profiler recording. Check `GrappleAimAssist::RetainedRaycast` in the slow frames. Chain six grapples and check that brief drops in grapple availability leave the hooks installed.
2. Aim at the roof edge of a distant building. Slowly move into the sky and stop just past the edge. The spinning grapple icon should stay at the roof. Tap Grapple and check that the hook lands there.
3. Flick off the edge and stop farther from the roof. On foot, the wider margin should narrow after about one second. Also check that the assist lets go behind cover or when you aim at another target. Repeat while falling, under the parachute, on a wall and hanging beneath a roof. From each grip, fire at a retained ledge and then at a direct target behind it.
4. Repeat with a stationary destructible and a moving vehicle. Check that the icon tracks each target and the hook attaches to it. Break or obscure a retained target and check that the icon releases.
5. With a gun equipped, aim from an ally into empty sky. The spinning grapple icon should stay green on the ally. Aim from the ally to the ground and check that the icon and the gun crosshair follow stock aim.
6. While the grapple icon is held on a target, Alt-Tab away and back. Repeat after opening the pause menu. With logging enabled, save `GrappleAimAssist.log` if the game closes.
7. Aim just past a nearby roof toward a building beyond grapple range. If the icon stays on the near roof, fire and check that the hook hits the roof. Repeat with a red or green target against empty sky to check the held icon's tint.

8. Aim past a nearby roof or prop at reachable terrain while falling. Check the icon and hook go to the terrain. Tap Grapple before landing. Repeat at 2x and 10x range beyond normal reach.
9. With Click on Miss enabled, tap Grapple looking at empty sky. Check for one click and no hook. Immediately grapple a moving vehicle, then try a two-anchor tether.

10. Enable Diagnostic Logging. Close the parachute, tap Grapple at a reachable surface and retry during freefall. Open and close the chute and retry. Check the log for Grapple input lines through the fall. Phase 8 means input was unavailable. Save the log before restarting.

11. From the pause menu, set Grapple Range to 5 and resume. Check the log for "Applied saved settings" and that a distant roof is now reachable. Set it to 1 and check stock reach returns without a restart.
12. Turn off Click on Miss, Step Over and Fixed Geometry from the pause menu and resume. Check empty-sky taps launch the hook, Move Forward no longer climbs a ledge and the icon no longer holds on walls. Turn them back on and check each returns.
13. Turn Diagnostic Logging on mid-session and resume. Check `GrappleAimAssist.log` gains new lines.
14. With logging on, hold the icon on a distant roof edge 90 to 120 m away and fire. Repeat while standing, falling and under the parachute, and on a thin rail or pole. Each shot should attach. Check the log for a "Grapple hook hit" or "Grapple hook steered" line after each "retained aim" shot. Save the log if a line reads "Grapple hook missed the retained point".

15. With logging on, close the parachute high above flat ground. Look straight down while the grapple icon is still empty and tap Grapple as you fall. Check the hook fires instead of a click and the log shows "Kept a stock grapple past the range". Repeat at a wall straight ahead and check the log line "Grapple hook hit ... from the stock aim point" or "missed the stock aim point" with its closest pass.
16. If a grapple fired while falling does not attach, save `GrappleAimAssist.log` and `IndependentTether.log` straight away. The "First grapple" line now records Rico's velocity.
17. With logging and [Falling Control](https://github.com/Neonalig/JC2-Falling-Control) on, close the parachute high up and wait about one second until Rico tips into a skydive. Tap Grapple at a reachable surface just before and during the tip, then tap again. Save all JC2 logs if a shot does not fire. Check for "No wire observed before flight timeout ... Movement" and "Grapple press denied: the shot fired ... is still in flight".
18. With [Wingsuit](https://github.com/Neonalig/JC2-Wingsuit), [Parachute Improvements](https://github.com/Neonalig/JC2-Parachute-Improvements), Independent Tether and [Panau Radio](https://github.com/Neonalig/JC2-Panau-Radio) installed, check the log reaches "JC2 allowed grapple" after loading a save. A "did not join the player aim callback within 5 s" line means another mod hooked above the flight mods. Check aim assist still holds the icon.
19. With logging on, sweep the aim across a cliff or roof 115 to 125 m away at 1.5x range, standing and while running backwards. Check the icon drops just inside the range edge instead of holding a point the hook cannot reach, and the log shows "past the grapple range". Fire at the furthest held point and check the wire attaches.
20. Grapple while swimming and during the tip into a skydive. If the hook does not fly, check you can grapple again within half a second and the log shows "Released a grapple shot with no hook in flight and no wire".
21. At 1.5x range with logging on, tap Grapple at a surface 90 to 120 m away, standing and while running. Check Rico reels to it and the log shows "Grapple action finished. Hook range 120.0 m instead of the stock 80.0 m" followed by "First wire observed". Repeat at 1x and check the line reads 80.0 m for both.

Asset Composition suspends aim assist when leaving gameplay. After the player stabilizes, aim assist waits for a stock controller update and grapple availability before rearming.

The mod restores stock instructions at the start of a focus or display change. It rearms the assist after focus stabilizes and a stock gameplay update completes.

To uninstall, exit the game and remove the ASI and INI.
