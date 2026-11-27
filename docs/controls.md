Keys and buttons are bound to actions, which can be changed in the settings file (`[bindings]`). What the actions do
in a fight is up to its control layer, chosen with `[controls] flight = "..."` or `--flight-controls`:
`original`, which behaves as the games did and is used unless another is chosen, or `quick`, with the same keys,
where what is flown turns up to 3.75 times as fast, the blaster turret keeps its aim while the ship is flown and
`[controls] mouse_speed` (0.25 to 4) scales the mouse (see [flight](subsystems/flight.md#control-layers)).
`starspeed --controls` prints this table from the program itself.

The "Settings" line of the first menu (and of the Pause menu) changes the control layer, the mouse speed, airplane
control and the bindings while the program runs, with sound and display settings; what it changes is kept in the
settings file (see the [README](../README.md)).

Codes are `key:<name>`, `mouse:left` or `mouse:right`, and `pad:<button>` for a gamepad's buttons: `south`, `east`,
`west` and `north` (the four face buttons, by where they are), `dpad_up`, `dpad_down`, `dpad_left`, `dpad_right`,
`left_shoulder`, `right_shoulder`, `left_stick`, `right_stick`, `back`, `start` and `guide`. Besides the buttons, a
gamepad's left stick works as the original's joystick: in a fight it steers (see [flight](subsystems/flight.md)),
and on the other screens it moves the pointer. The mouse steers in a fight and points on the other screens. The
window holds it in the cockpit, the chart and the status page. The menus (the Pause menu among them) and the file
dialog leave the mouse free: the pointer chooses the line it is over, and a click takes it. Where Escape has no
use (a cockpit that is taking no orders, as while the ship comes out of the drive), it lets the mouse go, and a
click takes it back.
Alt-D steps the graphics detail down (after the least, the most). With Full everything is drawn. With Still Target
the picture of the chosen target stands still, seen from one side, instead of turning. With Simple Ships the ships
are also drawn in their simpler shapes (where they have one) at every distance.

In a cockpit that is taking orders, Escape (without Shift) or the gamepad's Start button opens the Pause menu:
Resume, Save game and Load game (not in battle), Settings, Main menu (what is not saved is lost: it asks first) and
Quit game; in a practice fight, Resume, Leave practice, Settings and Quit game. Escape, the right mouse button or a
pad's east button resumes. The pointer starts in
the middle of its lines (Resume stays chosen until the mouse moves). Nothing in the cockpit goes on while it is up; what is changed in its Settings holds
as soon as the fight goes on.

Alt-Q asks, from any screen, whether to end the game, and so does backing out of the first menu or choosing to
quit there: Y (or a gamepad's south button) ends it, any other key goes back. (The window's close button ends it
at once.) Alt-V turns the sound off and on. These two key combinations are not among the actions below and
cannot be bound to other keys.

The settings warn about a bound name that is not an action, and about a code bound to two actions that are used
on the same screens.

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
| `chart.mine` | `key:m` | Chart: on a planet's information, mine its deposit (a pod and the ship at that system) |
| `chart.info` | `key:i` | Chart: what is known of the chosen system (then , . or left, right, or a sideways movement of the pointer, choose its star and planets; Escape goes back) |
| `chart.home` | `key:h` | Chart: choose the home base |
| `chart.drive` | `key:s`, `key:return`, `pad:south` | Chart: spindrive to the chosen system |
| `chart.leave` | `key:escape`, `pad:east` | Chart: leave |
| `chart.alt` | `key:left_alt`, `key:right_alt` | Chart over a fight: hold with the drive key for the emergency spindrive |
| `trade.accept` | `key:a`, `pad:north` | Trading: settle the deal |
| `trade.cancel` | `key:c`, `pad:west` | Trading: clear the table |
| `trade.choose` | `key:return`, `pad:south` | Trading: choose the marked entry or button with the keys |
| `trade.mode` | `key:space`, `pad:left_shoulder` | Trading: move the keys between the lists and the buttons |
| `trade.category` | `key:tab`, `pad:right_shoulder` | Trading: switch component and resource lists |
| `flight.pitch_up` | `key:up`, `key:keypad_8` | Fight: nose up (the ship, or the craft or turret looked from) |
| `flight.pitch_down` | `key:down`, `key:keypad_2` | Fight: nose down |
| `flight.left` | `key:left`, `key:keypad_4` | Fight: turn left (with Shift: roll) |
| `flight.right` | `key:right`, `key:keypad_6` | Fight: turn right (with Shift: roll) |
| `flight.shift` | `key:left_shift`, `key:right_shift` | Fight: hold to roll instead of turn |
| `flight.navigate` | `key:n`, `pad:east` | Fight: the star chart over the fight (choose where to go, S there is the spindrive, Escape goes back) |
| `flight.alt` | `key:left_alt`, `key:right_alt` | Fight: hold with the spindrive key for the emergency spindrive |
| `flight.fire` | `key:return`, `pad:south`, `mouse:left` | Fight: fire the main gun, the turret's barrels or a fighter's blasters |
| `flight.view_next` | `key:space` | Fight: the next view: blaster turret, each craft in flight, then the ship |
| `flight.kamikaze` | `key:k` | Fight: launch a kamikaze (a missile you fly yourself) |
| `flight.guided_missile` | `key:g` | Fight: launch a guided missile (it follows the chosen target); with Alt held, the save dialog (not in battle) |
| `flight.fighter` | `key:f` | Fight: launch a fighter (a small ship you fly, with blasters) |
| `flight.missile_return` | `key:r` | Fight: give up the craft being flown (its chassis goes back in the store) |
| `flight.match_speed` | `key:m` | Fight: a craft flown goes as fast as what is in its sights |
| `flight.target_next` | `key:t` | Fight: choose the next enemy ship as the target |
| `flight.load` | `key:l` | Fight: with Alt held, the load dialog (not in battle) |
| `flight.status` | `key:c` | Fight: the cluster's status page (what has been found, treaties, races gone, time and rating) |
| `flight.probe` | `key:p` | Fight: launch the probe (it looks for a system to answer) |
| `flight.pause` | `key:escape`, `pad:start` | Fight: the Pause menu |
| `flight.escape_pod` | `key:escape` | Fight: abandon the ship in the escape pod, with Shift held (it takes you home to a new one) |
| `flight.spindrive` | `key:s` | Fight: spindrive to the chosen system (not while the enemy fights); with Alt held, the emergency spindrive (at a cost in components) |
| `flight.engine_room` | `key:e` | Fight: the engine room (from the ship or its turret) |
| `flight.mouse_roll` | `mouse:right` | Fight: hold to roll with the mouse's sideways motion instead of turning |
| `flight.airplane` | `key:a` | Fight: with Alt held, turn the up and down steering round (airplane control) |
| `flight.detail` | `key:d` | Fight: with Alt held, the next lower graphics detail (after the least, the most) |
| `flight.stick_roll` | `pad:left_shoulder` | Fight: hold to roll with the joystick's sideways motion instead of turning (held as the ship viewer opens: every race) |
| `flight.origin` | `key:home` | Fight: put what is flown back at the middle of space, level and standing |
| `flight.jettison` | `key:j` | Fight: give up the components an enemy demands |
| `flight.throttle_full` | `key:+` | Fight: full throttle (also Shift with throttle up) |
| `flight.throttle_up` | `key:=`, `key:keypad_+` | Fight: throttle up |
| `flight.throttle_down` | `key:_`, `key:keypad__` | Fight: throttle down (with Shift: stop) |
| `flight.radar_out` | `key:.`, `key:x` | Fight: the radar sees twice as far |
| `flight.radar_in` | `key:,`, `key:z` | Fight: the radar sees half as far; Z with Alt held shows ten times the frames in a second (from the ship) |
