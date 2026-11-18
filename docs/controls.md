# Controls

Every key is an action with a name, and the game only ever asks for the action. The table below
lists them with their default keys and buttons. It is written by `starspeed --controls` (a test
fails when this file and the program disagree).

## Changing them

Put a `[bindings]` table in the settings file (`--settings <file>`, TOML). An action named there takes
the codes you give and none of its defaults; actions you leave out keep theirs. Write the name quoted,
or as a key in a table named for its first part:

```toml
[bindings]
"flight.fire" = ["key:f", "pad:south"]
"flight.view_next" = ["key:tab"]

[bindings.flight]          # the same thing, another way
kamikaze = ["key:z"]
```

A code is `key:`, `pad:` or `mouse:` and the name the platform gives the key or button, in lower
case with spaces and dashes as `_` (`key:left_ctrl`, `pad:dpad_up`, `mouse:left`).

At start the program warns about a name that is not an action, and about two actions used on the
same screen (a fight, or the menus and trading) that share a code.

## The actions

| Action | Default keys and buttons | What it does |
|---|---|---|
| `ui.up` | `key:up`, `pad:dpad_up` | Menus: move up |
| `ui.down` | `key:down`, `pad:dpad_down` | Menus: move down |
| `ui.left` | `key:left`, `pad:dpad_left` | Menus: move left |
| `ui.right` | `key:right`, `pad:dpad_right` | Menus: move right |
| `ui.select` | `key:return`, `key:space`, `pad:south`, `mouse:left` | Menus: choose |
| `ui.back` | `key:escape`, `pad:east`, `mouse:right` | Menus: back out |
| `chart.left` | `key:left` | Chart: turn the view to the left |
| `chart.right` | `key:right` | Chart: turn the view to the right |
| `chart.up` | `key:up` | Chart: tip the view up |
| `chart.down` | `key:down` | Chart: tip the view down |
| `chart.zoom_in` | `key:z` | Chart: move the view in |
| `chart.zoom_out` | `key:x` | Chart: move the view out |
| `chart.next` | `key:.`, `mouse:right` | Chart: choose the next system out from the ship |
| `chart.previous` | `key:,`, `mouse:left` | Chart: choose the previous system |
| `chart.info` | `key:i` | Chart: what is known of the chosen system (then , . or left, right choose its star and planets, Escape goes back) |
| `chart.home` | `key:h` | Chart: choose the home base |
| `chart.drive` | `key:s`, `key:return`, `pad:south` | Chart: spindrive to the chosen system |
| `chart.leave` | `key:escape`, `pad:east` | Chart: leave |
| `chart.alt` | `key:left_alt`, `key:right_alt` | Chart over a fight: hold with the drive key for the emergency spindrive |
| `trade.accept` | `key:a`, `pad:north` | Trading: settle the deal |
| `trade.cancel` | `key:c`, `pad:west` | Trading: clear the table |
| `trade.category` | `key:tab`, `pad:right_shoulder` | Trading: switch component and resource lists |
| `flight.pitch_up` | `key:up`, `key:keypad_8` | Fight: nose up (the ship, or the craft or turret looked from) |
| `flight.pitch_down` | `key:down`, `key:keypad_2` | Fight: nose down |
| `flight.left` | `key:left`, `key:keypad_4` | Fight: turn left (with Shift: roll) |
| `flight.right` | `key:right`, `key:keypad_6` | Fight: turn right (with Shift: roll) |
| `flight.shift` | `key:left_shift`, `key:right_shift` | Fight: hold to roll instead of turn |
| `flight.navigate` | `key:n`, `pad:east` | Fight: the star chart over the fight (choose where to go, S there is the spindrive, Escape goes back) |
| `flight.alt` | `key:left_alt`, `key:right_alt` | Fight: hold with the spindrive key for the emergency spindrive |
| `flight.fire` | `key:return`, `key:left_ctrl`, `pad:south`, `mouse:left` | Fight: fire the main gun, the turret's barrels or a fighter's blasters |
| `flight.view_next` | `key:space` | Fight: the next view: blaster turret, each craft in flight, then the ship |
| `flight.kamikaze` | `key:k` | Fight: launch a kamikaze (a missile you fly yourself) |
| `flight.guided_missile` | `key:g` | Fight: launch a guided missile (it follows the chosen target) |
| `flight.fighter` | `key:f` | Fight: launch a fighter (a small ship you fly, with blasters) |
| `flight.missile_return` | `key:r` | Fight: give up the craft being flown (its chassis goes back in the store) |
| `flight.match_speed` | `key:m` | Fight: a craft flown goes as fast as what is in its sights |
| `flight.target_next` | `key:t` | Fight: choose the next enemy ship as the target |
| `flight.escape_pod` | `key:escape` | Fight: abandon the ship in the escape pod, with Shift held (it takes you home to a new one) |
| `flight.spindrive` | `key:s` | Fight: spindrive to the chosen system (not while the enemy fights); with Alt held, the emergency spindrive (at a cost in components) |
| `flight.jettison` | `key:j` | Fight: give up the components an enemy demands |
| `flight.throttle_full` | `key:+` | Fight: full throttle |
| `flight.throttle_up` | `key:=`, `key:keypad_+` | Fight: throttle up |
| `flight.throttle_down` | `key:_`, `key:keypad__` | Fight: throttle down |
| `flight.radar_out` | `key:.` | Fight: the radar sees twice as far |
| `flight.radar_in` | `key:,` | Fight: the radar sees half as far |
| `game.save` | `key:f5` | Save the game |
| `game.load` | `key:f9` | Load the game |
