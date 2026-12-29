# The flow between screens

This is [experimental](README.md): it may change, and it is for a game's module, not a mod's script yet.

The campaign moves between screens by itself: a new game opens its first fight or its chart, a journey ends at a
system, a talk goes back to where it began. A game that is not one of the originals can say where each of these goes
instead, with a `game_flow` service (`games/common/hooks/game_flow.h`).

## The service

On each event the campaign asks `next(view, event)`. The answer is a `flow_step`: the name of a screen of the
campaign's catalogue (the names `screen_catalog` lists) and the arguments it is made with (`species`, `level`,
`cluster`, `kind`, `table`, and a `system`). An answer of none leaves the campaign to do what it does when no flow is
given, which is what the originals do: with no answer, nothing about the game changes.

| Event | When | What it carries |
|---|---|---|
| `game_started` | a new game is made, from a menu or a pack's first screen | `cluster` |
| `arrived` | a journey brings the ship to a system (after the game's own arrival rules, such as an ending) | `cluster`, `system` |
| `talk_ended` | a conversation is left | `cluster`, `species`, `system` |
| `fight_ended` | a fight is left by going back where it began (not a practice fight, and not one the ship stays in) | `cluster`, `species`, `level`, `won`, `system` |
| `ship_lost` | the escape pod has come home | `cluster`, `system` |
| `named` | the game raised an event of its own, with `campaign::raise_flow_event(name)` | `name`, `cluster`, `system` |

The campaign itself raises two `named` events from its pages, which the originals' flow does not answer (so leaving the
chart pops it, and flying from a system page opens the flight view over the page):

- `chart_left`: the chart that a flow opened (the screen `chart`) is left with Escape. `system` is the system the ship
  is at. An answer takes the chart's place, so a game can send the player to its cockpit instead of back to what lay
  under the chart.
- `fly`: the page of a system (`system_view`) was told to fly. `system` is that system. An answer takes the page's
  place.

The campaign also asks the flow about the probe: the cockpit's probe key, pressed at a system, raises the `named`
event `probe` (`system` is the system the ship is at) when the probe has flown its time and nothing is hostile. An answer
takes the cockpit's place (a game answers the page of the system, `system_view`); with none the original games' probe
is what happens. A probe launched at a system for which the flow has an answer costs no item of the ship's: it is out
already.

The screen `cockpit` takes the argument `approach` (any number): the cockpit is then the one an arrival finds at the
system `system`, with the people whose base stands there in sight at peace (whether or not they have been spoken to)
and the system's name as the greeting, as the original games show an arrival. Without it the cockpit is the plain one.
A cockpit that an answer to `arrived` names shows the ship coming out of the drive: the stars' streaks fall away to
points, and the bodies of the system (see [ship content](ship-content.md), `scenery`) are there in its space and sky.

A flow must not change the game: it is asked, and the campaign opens the screen.

A flow that answers `game_started` says where a new game begins, so the new game has no opening fight to leave the ship
adrift ten units off the home base: the ship is at the system it starts in, and its first journey is measured from there.

A pack may say it without a script, and for more kinds of place, in
[`rules/new_game.json`](packs.md#where-a-new-game-starts-rulesnew_gamejson); the file then stands and the flow is not
asked where the game begins.

A name the campaign has no screen of, or a screen that cannot be made with the arguments (a system page for a system
that has none, a screen of content the game lacks), is refused: the reason is written to the error stream, once for each
name, and the campaign goes on as if the flow had given no answer.

## A talk's follow-up

An action of a conversation hands over to a screen with `talk_result::follow_up`. Besides `trade`,
`trade_special:<table>` and `ending`, it may now be any name of the catalogue; `follow_args` holds what the screen is
asked for, and the species spoken to is given as `species` unless it says otherwise. A name that cannot be made is
refused as above, and the conversation goes on. The `ending` follow-up takes an `outcome` in `follow_args`: the name of
one of the outcomes the game's [ending layout](layouts-ending.md#the-outcomes) declares, so that a talk can end the game
in a way of its own. The screen `ending` is asked for the same way (`outcome`).

## The home visit and the pod

A game's `world_events` (a C++ module's service) has two steps beside `ship_lost`, each of which a module may replace;
by default each is what the original games do.

- `home_visit(view, arriving)` is asked when the ship comes home (or a species' gift refits it): it is given the ship's
  fuel, missiles, mining pods, armour and the days since it was last home, and answers the same after the visit. The
  original's answer fills the tank, the craft store and the pods from the game's numbers and turns each fifty days away
  into one point of armour, up to fifteen.
- `pod(view)` is asked when the escape pod brings the player home, before `ship_lost` is told. It answers a `pod_trip`:
  whether the ship is replaced by the new one (`replaces_ship`), whether the hold is given the starting goods
  (`restocks`), the `days` the trip adds to the expedition's time (2,000, less the days since the ship was last home),
  and the armour the new ship has once home (15), and the `home_species` whose system the pod goes to (the player's
  own people, with none of them in the world the pod is refused: "The pod has nowhere to go"). A game whose loss ends it gives `replaces_ship` and `restocks` false,
  no days, and ends the game from `ship_lost` (or from a flow's answer to the `ship_lost` event).

Lua mods have no override point for either step (their `world.*` rules cover `leg_flown`, `arrived` and `fight_won`
only). A game with `own_rules = true` stops the program when a visit home or a pod trip reaches the original's step, so
such a game needs a C++ module that replaces `world_events` and answers both.

## Refusing a journey, warning at a system, marking the chart

Three more steps of `world_events` are optional: the original games' answer to each is none, and a C++ module may give one.

- `refuse_journey(view, from, to, legs)` is asked as the spindrive is asked for, from the chart and from the cockpit
  (the plain and the emergency drive alike), after the refusals the program has of its own (the ship is where it was
  told to go, a navigator that is out) and before the fuel is looked at. `from` is the system the ship is at (null in
  open space), `to` the system chosen and `legs` the number of legs the journey has (`travel.legs`). The answer is the
  line the chart puts in its bar or the cockpit's console says; empty lets the journey begin. It changes nothing.
- `journey_note(view, from, to, legs)` (with `notes_journeys()`, which a game that says nothing leaves false) is asked with the
  same arguments for a journey that is let go. A line it answers is a warning, not a refusal: the chart's bar says it in place
  of the chosen system's name, and the cockpit says it as the drive starts. Empty: none (the original games). It changes nothing.
- `cockpit_warning(view, system)` is asked as a cockpit is made at `system`. A line it answers is the first the console
  says and is said again every twenty seconds while the cockpit stays, when the console is quiet (it takes the place of
  the system's greeting).
- `cockpit_notice(view)` is asked as a cockpit is made, after the warning. A line it answers is said once, as the cockpit's
  first line (over the greeting and the warning, which keeps its place in the reminders); the game marks in its own
  variables what it has told, so that the next cockpit does not say it again and a saved game keeps that. Without it
  nothing is said.
- `chart_marks(view)` is asked each time a star chart drawn as a [map](layouts-chart.md) is drawn. It answers a
  `chart_overlay` (`screens/chart_overlay.h`): a `chart_mark` for any of the systems, each with words set under the
  system's name, a palette entry for the words and a ring round its place, a ring's half width, and a colour for the
  system's name (on the star map in three dimensions the words count as part of the name, and the ring is a box about
  the system; `dim`: the whole system is dimmed, see `map.dim` of the chart's layout, and its name
  keeps that colour even when chosen); and `tide`, 0 to 100, how high the tide stands over the view (drawn as the layout's `map.tide` says).
  system's name; and `tide`, 0 to 100, how high the tide stands over the view (drawn as the layout's `map.tide` says); and `day`, the day of the run (0 without a clock), which the layout's `map.dial` reads.
- `cockpit_clock(view)` is asked every frame the cockpit is drawn, for a [dial](layouts-cockpit.md#dials) or a bar whose
  source is `ebb_days`. It answers a `clock_reading` (`screens/instruments.h`): the `day` the dial reads and a `warning`
  that lights the dial's lamp. Without it the day is 0 and there is no warning. It changes nothing.
- `music_stage(view)` is asked as the cockpit's tune is about to start. The word it answers, `early` say, chooses the
  cues: `music.flight.early` while no fight is on and `music.fight.early` while one is
  ([sound](sound.md#music-for-a-screen)). Without it, or empty, the cockpit has no tune of its own. It changes nothing.

## Refusing to trade

A trading page of one table asks `trade_rules::refusals(species, offered, requested, standard)` after every change of
the table: every unit on each side as item numbers, and `standard`, what the rows of
[`rules/trade_refusals.json`](layouts-trade.md#refusing-to-trade-while-something-is-on-the-table) refuse. The answer
is a list of items the species will not give, each with the words it says; it draws and changes nothing. A C++ module
may wrap it, and a Lua mod overrides it as [`trade.refuse`](../README.md#overriding-rules):

    ss.override("trade.refuse", function(base, a)
        local out = base(a).refused
        for _, id in ipairs(a.offered) do
            if a.species == 3 and id == "ore" then
                out[#out + 1] = {item = "hull", message = "NOT FOR ORE"}
            end
        end
        return {refused = out}
    end)

## Writing one

A flow wraps the one beneath it, as the other services do:

```cpp
class my_flow final : public hooks::game_flow_forward {
public:
    using game_flow_forward::game_flow_forward;
    std::optional<hooks::flow_step> next(hooks::campaign_view& view, const hooks::flow_event& event) override {
        if (event.what == hooks::flow_event::kind::arrived)
            return hooks::flow_step{"system_view", {.system = event.system}};
        return base().next(view, event);
    }
};
```

Passing the event down keeps the answers of the rules beneath.
