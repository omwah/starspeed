# Combat

How ships fight: what is in space, how the first enemy race (the Brood) decides what to do, what
a shot does. The rules below are the original's. Each of them has been compared with the original
over tens of thousands of random scenes: spawning, aiming, steering, collision, the Brood ships'
decisions, shots, damage, explosions, movement and the cannon.

## What is in space

A fixed table of 30 objects. The first two are the player's own (the ship, and a second one riding
on it). Everything else is created as the fight goes on: ships, the parts that ride on them, shots,
sparks and explosions. An object is free when its state is zero.

An object's state is two bytes. The low byte is its kind: 1 a shot from the player's cannon, 2 a shot,
3 a missile, 5 a ship, 7 a part that rides on a ship. The high byte is whose it is: 1 for the player,
2 and up for the enemy race (the race's number); the top bit means it is being destroyed. A ship's
part keeps the ship's angles and sits at a fixed offset from it, turned with it.

Each object has a position (and where it was a frame ago), three angles, a speed, how much more
turning it was asked for and how fast it may turn, a lifetime, a gun delay, a collision radius, the
damage it has taken, what it does when it hits, and its hull.

## One frame

1. Everything moves along its heading by `speed x frame length / 32` (see flight). Parts follow
   their ship.
2. Each object decides: a shot looks for what it hit; an enemy ship runs its race's rules; an object
   that is being destroyed counts down its explosion.
3. Each object then turns toward what it was asked, by at most its turn rate, divided over the
   frame.

## Hits

A shot hits what is on its path if two tests pass: the paths of the two objects this frame overlap
when grown by their radii, and the shot (a point as big as its radius plus half the distance it
travelled) is inside one of the target's collision boxes. Each model has a short list of boxes in the
model's own frame. Hits on the player are checked against a smaller player radius when the shot is
an enemy's.

On a hit:

- the shot's life is cut to one frame;
- the target takes the shot's damage; when twice its hull is reached it is destroyed: an explosion
  object replaces it, its parts go, and the score goes up by twice its hull;
- a player's cannon bolt that does not destroy a ship either turns into a spark (if the ship's hull is
  under 201) or is shrugged off (the damage is taken back). **The cannon cannot hurt a ship of 201 or
  more hull** (the heavier Brood ships).
- a hit on the player rolls a random number against the shield on that side, and if it gets through
  adds to the ship's damage.

## The player's cannon

Fires a bolt (speed 400, damage 20) from 30 units either side of the ship, aimed to cross the line of
fire up to 800 units ahead. A bolt lives five frames, so about 250 units.

## The Brood

Four kinds of ship, each with its own hull, speed, turn rate and number of guns (1, 2, 4 or 6):

| Kind | Hull | Top speed | Turn rate | Guns |
|---|---|---|---|---|
| 0 | 100 | 50 | 4096 | 1 |
| 1 | 200 | 40 | 3072 | 2 |
| 2 | 400 | 30 | 2048 | 4 |
| 3 | 800 | 20 | 1024 | 6 |

(The tables come from the user's program file.) A ship is made with a part riding on its nose.

Each frame a ship aims at the player. If it is within 2000 units and the player is within about
15 degrees of dead ahead (both ways), it stops, and when its guns are ready fires all of them at once:
shots of speed 200 that live 28 frames, doing 64 damage (kind 0) or 64 to 191 (the others). Otherwise
it turns toward the player and goes full speed. It dodges only when the player launches a missile.

The Brood have two model files: the single-ship fights use the second, the fleet fights the first.

## What is done and not

Done: the single-ship practice fights (levels 2 and 3) of the Brood, and the player's cannon.

Not done: the fleet fights and their carrier and turrets (levels 0 and 1); the other sixteen races'
rules; the player's missiles and probes; the turrets that shoot missiles down; what a hit does to the
player's ship systems (the screen makes up a simple damage count); the player's shields and how they are
set; a ship that rams the player; the cockpit's displays and targeting.
