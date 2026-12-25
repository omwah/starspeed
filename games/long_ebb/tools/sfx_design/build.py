"""The Long Ebb's sound effects: writes project.json (the new set) and current.json (the earlier set, as references).

    SFX_SKILL_SCRIPTS=.../sound-effects/scripts python3 build.py   # then: sfx.py validate project.json, sfx.py render ...

Palette (brief of 2026-12-12): a worn salvage tug, the Marrow, in a cold, thin, patched-together world. Heavy, mechanical,
dull metal; nothing bright or glassy except the radio's chirp; weight unpitched (thumps, rumbles, low noise), metal
damped soon (short t_d, recorded hits), never a bell. One small steel cabin for the shared space (size 0.5, decay 0.45 s,
mix 0.1), a dark tilt (-2 dB). Interface sounds dry. Tonal sounds use D dorian, the key of the game's tune (D E F G A B C).
Positioned effects mono, ambience beds stereo. The game's mixer plays a cue's first source, with no random choice, so
variants are for audition (the owner can pick one to ship) and for an engine that may later choose among them.
"""
import os
import sys

# The skill's scripts folder (owoevan-dev/sfx-skill, 0.5.0), where sfxkit.py is.
if not os.environ.get('SFX_SKILL_SCRIPTS'):
    sys.exit('set SFX_SKILL_SCRIPTS to the sound-effects skill\'s scripts folder (where sfxkit.py is)')
sys.path.insert(0, os.environ['SFX_SKILL_SCRIPTS'])
from sfxkit import (bp, clip, decay, equal_power, hp, looped, lp, modal, noise, rec, rumble, save, sound,  # noqa: E402
                    take, thump, tone, whoosh, fm)

DEV, EVAL, CUR = 'fsd50k-dev', 'fsd50k-eval', 'long-ebb-current'

# Notes of D dorian.
D2, F2, A2 = 73.42, 87.31, 110.0
D3, E3, F3, A3 = 146.83, 164.81, 174.61, 220.0
D4, E4, F4, G4, A4 = 293.66, 329.63, 349.23, 392.0, 440.0
C5, D5, E5, F5, A5 = 523.25, 587.33, 659.26, 698.46, 880.0
D6, E6 = 1174.66, 1318.51


def crack(start, gain=-6.0, cutoff=2500.0, length=0.008):
    """The contact at the front of a hit: a few milliseconds of white noise above `cutoff` Hz, rising in half a
    millisecond (so the file does not start on a step)."""
    return noise(start, length, 'white', env=[[0, 0], [0.0005, 1, 'db'], [length, 0]], filt=hp(cutoff), gain=gain)


def osc(start, length, pitch, wave='sine', env=None, gain=0.0, filt=None, duty=None, tremolo=None, vibrato=None):
    """An oscillator layer (pulse waves take a duty)."""
    source = {'type': 'osc', 'wave': wave}
    if duty is not None:
        source['duty'] = duty
    layer = {'source': source, 'start': round(start, 4), 'length': round(length, 4), 'pitch': pitch,
             'env': decay(length) if env is None else env}
    if gain:
        layer['gain_db'] = gain
    if filt:
        layer['filter'] = filt
    if tremolo:
        layer['tremolo'] = tremolo
    if vibrato:
        layer['vibrato'] = vibrato
    return layer


def bed(layer):
    """A layer lasting a whole loop: no envelope, so it runs round the join."""
    layer = dict(layer)
    layer.pop('env', None)
    return layer


def hold(length, attack=0.01, release=0.05):
    return [[0, 0, 'cos'], [attack, 1], [max(attack, length - release), 1, 'cos'], [length, 0]]


def arc(length, top, attack_shape='cos'):
    """A rise to full at `top` seconds, then a fall in dB to silence."""
    return [[0, 0, attack_shape], [top, 1, 'db'], [length, 0]]


ROOM_SMALL = {'room': {'size': 0.5, 'decay': 0.45, 'mix': 0.1}}

# Metal-pipe thumps (FSD50K, CC0): a fist on a short metal pipe. Takes from samples --events.
PIPE = [take('369119', 0.096), take('369111', 0.194), take('369111', 0.579, gain=6)]


# --- The fight ---------------------------------------------------------------------------------------------------------

lance = sound('lance', 'scifi',
    "The tug's lance (main gun): an industrial cannon, not a laser. A crack; a recorded metal-pipe thump played 9 semitones "
    "down as the breech's recoil (FSD50K 369119); a falling FM growl (220 to 60 Hz) for the discharge; a hot band of noise "
    "falling 2.4 kHz to 300 Hz; a low thump 140 to 40 Hz for weight. Dull, short ring. 0.55 s; the gun fires again after "
    "1.6 s at the soonest.", [
        crack(0.0, gain=-4, cutoff=2200, length=0.006),
        rec(DEV, '369119', 0.0, 0.5, offset=0.096, cents=-900, gain=-3, env=decay(0.5, 0.002), filt=lp(2200)),
        fm(0.004, 0.42, [[0, 220, 'exp'], [0.35, 60]], ratio=0.5, index=[[0, 4.0], [0.3, 0.3]], gain=-8,
           env=decay(0.42, 0.003), filt=lp(1600)),
        noise(0.002, 0.45, 'pink', env=decay(0.45, 0.002),
              filt={'type': 'bandpass', 'cutoff': [[0, 2400, 'exp'], [0.4, 300]], 'q': 0.9}, gain=4),
        thump(0.002, 140, 40, 0.5, gain=-2, glide=0.12),
        rumble(0.01, 220, 0.45, gain=-12),
    ], chain={'eq': {'low_cut_hz': 30}, 'compressor': {'threshold_db': -18, 'ratio': 3, 'attack_ms': 6, 'release_ms': 120},
              'saturation': {'drive': 0.25, 'mix': 0.5}},
    variants=3, vary={'pitch_cents': 40, 'gain_db': 1.0}, peak_at=0.01)

blaster = sound('blaster', 'scifi',
    "The hornet's blasters (and the turret's): a small craft's gun, lighter and shorter than the lance. A snapping pulse "
    "zap falling 1.5 kHz to 260 Hz through a low-pass, a knock (190 to 70 Hz), a tick of bright noise. 0.24 s; "
    "a craft fires again after 0.8 s.", [
        crack(0.0, gain=-14, cutoff=3500, length=0.004),
        osc(0.0, 0.2, [[0, 1500, 'exp'], [0.16, 260]], 'pulse', duty=0.3, env=decay(0.2, 0.001), gain=-12,
            filt={'type': 'lowpass', 'cutoff': [[0, 5000, 'exp'], [0.18, 900]], 'q': 1.2}),
        osc(0.0, 0.16, [[0, 760, 'exp'], [0.14, 150]], 'saw', env=decay(0.16, 0.001), gain=-16, filt=lp(2500)),
        thump(0.0, 190, 70, 0.14, gain=-6, glide=0.05),
        noise(0.0, 0.12, 'white', env=decay(0.12, 0.001), filt=bp(1800, 1.5), gain=-4),
    ], chain={'eq': {'low_cut_hz': 50}, 'compressor': {'threshold_db': -18, 'ratio': 4, 'attack_ms': 0.5, 'release_ms': 60},
              'saturation': {'drive': 0.35, 'mix': 0.5}},
    variants=4, vary={'pitch_cents': 60, 'time_pct': 6, 'cutoff_cents': 120, 'gain_db': 1.0}, trim_db=-1.5)

hit_taken = sound('hit_taken', 'impact',
    "A blow on the tug (a shot landing on it; on top of a ram that costs something): a dull heavy impact, nothing "
    "ringing. Recorded fist-on-metal-pipe thumps (FSD50K 369119, 369111, one take a variant) played 5 to 7 semitones "
    "down, a thud 104 to 42 Hz, a crunch of noise closing from 900 to 200 Hz, a crack. 0.34 s, shorter than the bump.", [
        crack(0.0, gain=-6, cutoff=1800, length=0.008),
        rec(DEV, PIPE, 0.0, 0.32, cents=-600, gain=-2, env=decay(0.32, 0.002), filt=lp(1800)),
        thump(0.0, 104, 42, 0.32, gain=-1, glide=0.07),
        noise(0.0, 0.26, 'brown', env=decay(0.26, 0.002),
              filt={'type': 'lowpass', 'cutoff': [[0, 900, 'exp'], [0.22, 200]], 'q': 0.9}, gain=2),
        noise(0.0, 0.1, 'pink', env=decay(0.1, 0.001), filt=bp(420, 1.2), gain=4),
        noise(0.0, 0.07, 'pink', env=decay(0.07, 0.001), filt=bp(1100, 1.3), gain=0),
    ], chain=dict({'eq': {'low_cut_hz': 32},
                   'compressor': {'threshold_db': -16, 'ratio': 3, 'attack_ms': 4, 'release_ms': 90},
                   'saturation': {'drive': 0.35, 'mix': 0.5}}, **ROOM_SMALL),
    variants=3, vary={'pitch_cents': 30, 'gain_db': 1.0}, trim_db=-1.5, style=False)

system_damaged = sound('system_damaged', 'scifi',
    "A part lost to a blow (it shared the blow's sound before): the dull blow, then the part failing: a crackle of "
    "sparks (short white-noise bursts, high-passed) and an electric whine that drops 900 to 120 Hz with a 55 Hz "
    "roughness, dying in 0.6 s. Meant to be told from a plain hit; its blow is kept under the hit's, which the "
    "game plays with it when a part breaks.", [
        crack(0.0, gain=-12, cutoff=1800, length=0.008),
        rec(DEV, '369111', 0.0, 0.3, offset=0.194, cents=-700, gain=-9, env=decay(0.3, 0.002), filt=lp(1600)),
        thump(0.0, 96, 40, 0.3, gain=-9, glide=0.07),
        osc(0.06, 0.6, [[0, 900, 'exp'], [0.55, 120]], 'saw', env=arc(0.6, 0.02), gain=-15, filt=lp(2400),
            tremolo={'rate_hz': 55, 'depth': 0.6}),
        noise(0.05, 0.012, 'white', env=decay(0.012, 0.0005), filt=hp(2500), gain=-10),
        noise(0.11, 0.009, 'white', env=decay(0.009, 0.0005), filt=hp(3000), gain=-13),
        noise(0.19, 0.015, 'white', env=decay(0.015, 0.0005), filt=hp(2200), gain=-12),
        noise(0.26, 0.008, 'white', env=decay(0.008, 0.0005), filt=hp(3200), gain=-16),
        noise(0.37, 0.012, 'white', env=decay(0.012, 0.0005), filt=hp(2600), gain=-18),
    ], chain=dict({'eq': {'low_cut_hz': 32}}, **ROOM_SMALL), crackle=True,
    variants=2, vary={'pitch_cents': 30}, style=False)

bump = sound('bump', 'impact',
    "Two hulls touching: a low boom 70 to 38 Hz, a recorded metal-pipe thump 12 semitones down for the plating "
    "(FSD50K 369119/369111), a dull plate (steel modes on a low, wide pattern, damped soon: t_d 18), a rumble. "
    "0.6 s. Weight unpitched; nothing rings.", [
        rec(DEV, PIPE, 0.0, 0.5, cents=-1200, gain=-3, env=decay(0.5, 0.003), filt=lp(1200)),
        thump(0.0, 70, 38, 0.55, gain=0, glide=0.1),
        modal(0.0, 0.45, 96, 18, hardness=0.35, gain=-12, detune=25, ratios=[1, 1.47, 2.09, 2.83, 3.61]),
        rumble(0.005, 300, 0.55, gain=-4),
        noise(0.0, 0.05, 'pink', env=decay(0.05, 0.002), filt=bp(600, 1.0), gain=-2),
        noise(0.0, 0.18, 'pink', env=decay(0.18, 0.003), filt=bp(450, 1.6), gain=2),
    ], chain={'eq': {'low_cut_hz': 28}, 'compressor': {'threshold_db': -16, 'ratio': 3, 'attack_ms': 8, 'release_ms': 140},
              'saturation': {'drive': 0.45, 'mix': 0.6}},
    variants=3, vary={'pitch_cents': 40, 'gain_db': 1.0}, trim_db=-1.0)

bump_heavy = sound('bump_heavy', 'impact',
    "Two massive hulls ramming: two blows 0.11 s apart, a boom 62 to 28 Hz that takes a second to die, the recorded "
    "pipe thump 14 semitones down, a crunch closing from 1.4 kHz to 170 Hz, and the hull groaning under the load: "
    "a recorded door creak (FSD50K 273466) played two octaves down and low-passed, well under the blows. 1.1 s.", [
        rec(DEV, PIPE, 0.0, 0.6, cents=-1400, gain=-2, env=decay(0.6, 0.003), filt=lp(1000)),
        rec(DEV, '369111', 0.11, 0.5, offset=0.194, cents=-1300, gain=-8, env=decay(0.5, 0.003), filt=lp(1000)),
        thump(0.0, 62, 28, 1.0, gain=0, glide=0.14),
        thump(0.11, 58, 30, 0.6, gain=-6, glide=0.1),
        noise(0.0, 0.5, 'brown', env=decay(0.5, 0.002),
              filt={'type': 'lowpass', 'cutoff': [[0, 1400, 'exp'], [0.45, 170]], 'q': 0.9}, gain=3),
        rec(DEV, '273466', 0.18, 0.9, offset=1.25, cents=-2400, gain=-14, env=[[0, 0, 'cos'], [0.15, 1], [0.5, 1, 'cos'], [0.9, 0]],
            filt=lp(700)),
        rumble(0.01, 160, 1.05, gain=-6),
    ], chain={'eq': {'low_cut_hz': 24}, 'compressor': {'threshold_db': -16, 'ratio': 3, 'attack_ms': 10, 'release_ms': 200},
              'saturation': {'drive': 0.35, 'mix': 0.5}},
    variants=3, vary={'pitch_cents': 35, 'gain_db': 1.0}, peak_at=0.02, trim_db=-2.0)

hit_given = sound('hit_given', 'impact',
    "A shot landing on another ship, heard at a distance: a small crack, a short burst of noise about 1.2 kHz, a damped "
    "steel tick and a soft knock, low-passed and with more room than the tug's own hits. 0.25 s.", [
        crack(0.0, gain=-10, cutoff=2500, length=0.005),
        noise(0.0, 0.14, 'pink', env=decay(0.14, 0.001), filt=bp(1200, 1.4), gain=4),
        modal(0.0, 0.2, 640, 30, hardness=0.7, gain=-14, detune=30, ratios=[1, 1.62, 2.41, 3.3]),
        thump(0.0, 150, 70, 0.16, gain=-8, glide=0.05),
    ], chain={'eq': {'low_cut_hz': 80, 'high_cut_hz': 6000}, 'room': {'size': 0.9, 'decay': 0.6, 'mix': 0.18}},
    variants=4, vary={'pitch_cents': 80, 'cutoff_cents': 200, 'gain_db': 1.5}, trim_db=-3.0, style=False)

explosion = sound('explosion', 'scifi',
    "A ship breaking up: a first rupture (a small crack), then 40 ms later the blast: a crack, a burst of noise whose "
    "cut-off falls 5 kHz to 200 Hz, a boom 80 to 28 Hz, a long rumble, and metal tearing and debris: recorded rocks "
    "shaken in a bucket (FSD50K 204110) played 7 semitones down and low-passed, under the boom. The blast comes after "
    "the hit that caused it, so that the two do not peak together. 1.3 s.", [
        crack(0.0, gain=-14, cutoff=1800, length=0.008),
        crack(0.04, gain=-4, cutoff=1800, length=0.012),
        noise(0.04, 1.1, 'pink', env=decay(1.1, 0.002),
              filt={'type': 'lowpass', 'cutoff': [[0, 5000, 'exp'], [1.0, 200]], 'q': 0.8}, gain=2),
        thump(0.04, 80, 28, 1.2, gain=0, glide=0.2),
        rumble(0.02, 180, 1.75, gain=-2, attack=0.05),
        rec(DEV, '204110', 0.08, 0.9, offset=0.55, cents=-700, gain=-9, env=decay(0.9, 0.01), filt=lp(2600)),
        rec(DEV, '204110', 0.45, 0.8, offset=1.45, cents=-900, gain=-14, env=decay(0.8, 0.01), filt=lp(2000)),
    ], chain={'eq': {'low_cut_hz': 24}, 'compressor': {'threshold_db': -18, 'ratio': 3, 'attack_ms': 12, 'release_ms': 250},
              'saturation': {'drive': 0.3, 'mix': 0.4}},
    variants=3, vary={'pitch_cents': 50, 'gain_db': 1.0}, peak_at=0.045)

launch = sound('launch', 'scifi',
    "A craft or a hail buoy leaving its bay: the clamp letting go (a recorded pipe thump, 4 semitones down), a gasp of "
    "gas (a recorded steam hiss, FSD50K 234782, low-passed), then the thruster: noise rising 300 Hz to 2.4 kHz and a "
    "tone climbing 110 to 330 Hz, going away. 0.9 s.", [
        rec(DEV, '369119', 0.0, 0.25, offset=0.096, cents=-400, gain=-6, env=decay(0.25, 0.002), filt=lp(2500)),
        thump(0.0, 120, 50, 0.2, gain=-8),
        rec(DEV, '234782', 0.03, 0.45, offset=0.3, gain=-12, env=arc(0.45, 0.03), filt=lp(5000)),
        noise(0.1, 0.8, 'pink', env=[[0, 0, 'cos'], [0.35, 1, 'db'], [0.8, 0]],
              filt={'type': 'bandpass', 'cutoff': [[0, 300, 'exp'], [0.7, 2400]], 'q': 1.1}, gain=2),
        osc(0.1, 0.8, [[0, 110, 'exp'], [0.7, 330]], 'saw', env=[[0, 0, 'cos'], [0.3, 1, 'db'], [0.8, 0]], gain=-18,
            filt=lp(1400)),
    ], chain=dict({'eq': {'low_cut_hz': 40}}), variants=2, vary={'pitch_cents': 40})

hail = sound('hail', 'ui',
    "The hail's chirp, the radio calling: the three quick notes of before (A5 D6 E6), now a radio's: soft square-ish "
    "notes (FM, ratio 2, low index) band-passed 400 Hz to 3.5 kHz with a breath of static under them. 0.45 s.", [
        fm(0.0, 0.09, A5, ratio=2, index=0.8, env=hold(0.09, 0.003, 0.03), gain=-4),
        fm(0.1, 0.09, D6, ratio=2, index=0.8, env=hold(0.09, 0.003, 0.03), gain=-5),
        fm(0.2, 0.2, E6, ratio=2, index=0.8, env=[[0, 0], [0.003, 1, 'db'], [0.2, 0]], gain=-5),
        noise(0.0, 0.42, 'white', env=hold(0.42, 0.005, 0.1), filt=bp(2000, 0.8), gain=-26),
    ], chain={'eq': {'low_cut_hz': 400, 'high_cut_hz': 3500}, 'saturation': {'drive': 0.2, 'mix': 0.5}},
    variants=1, style=False, trim_db=0.0)

# --- Calls -------------------------------------------------------------------------------------------------------------
# The radio's voice (as the hail's) for what a call says of itself: short and high, to be told from the fight's sounds,
# which are low and long.

def radio(notes, static=None):
    """Radio notes, each (start, length, pitch, gain), with a breath of static `static` seconds long under them."""
    layers = [fm(start, length, pitch, ratio=2, index=0.8, env=hold(length, 0.003, min(0.03, length / 2)), gain=gain)
              for start, length, pitch, gain in notes]
    if static:
        layers.append(noise(0.0, static, 'white', env=hold(static, 0.005, static / 3), filt=bp(2000, 0.8), gain=-26))
    return layers


RADIO = {'eq': {'low_cut_hz': 400, 'high_cut_hz': 3500}, 'saturation': {'drive': 0.2, 'mix': 0.5}}

call_ringing = sound('call_ringing', 'ui',
    "A call coming in: the radio rings twice, A5 D6 A5 D6, the two pairs apart, over static. 0.75 s.",
    radio([(0.0, 0.09, A5, -4), (0.1, 0.11, D6, -5), (0.42, 0.09, A5, -4), (0.52, 0.18, D6, -5)], static=0.7),
    chain=RADIO, variants=1, style=False, trim_db=0.0)

call_waiting = sound('call_waiting', 'ui',
    "A caller waits for an answer: two short notes, G5 G5. 0.28 s.",
    radio([(0.0, 0.08, G4 * 2, -5), (0.16, 0.1, G4 * 2, -5)], static=0.25),
    chain=RADIO, variants=1, style=False, trim_db=-3.0)

call_urgent = sound('call_urgent', 'ui',
    "The caller is about to drop: the same two notes higher, D6 D6, and closer. 0.24 s.",
    radio([(0.0, 0.07, D6, -4), (0.11, 0.11, D6, -4)], static=0.22),
    chain=RADIO, variants=1, style=False, trim_db=-1.0)

call_live = sound('call_live', 'ui',
    "A call that goes on: one small blip of the carrier, a crackle and a faint E5. 0.1 s, far under the set.",
    radio([(0.0, 0.05, E5, -12)], static=0.09),
    chain=RADIO, variants=1, style=False, trim_db=-6.0)

call_hung_up = sound('call_hung_up', 'ui',
    "Hung up or dropped: two falling notes, A5 to D5, then nothing. 0.34 s.",
    radio([(0.0, 0.12, A5, -4), (0.14, 0.19, D5, -4)], static=0.3),
    chain=RADIO, variants=1, style=False, trim_db=-1.0)

call_ended = sound('call_ended', 'ui',
    "A call talked to its end: one soft click, the relay letting go. 0.05 s.", [
        noise(0.0, 0.004, 'white', env=decay(0.004, 0.0003), filt=bp(2200, 1.0), gain=-8),
        modal(0.0, 0.05, 1100, 18, hardness=0.4, gain=-6, detune=15, ratios=[1, 2.1]),
        thump(0.0, 300, 160, 0.03, gain=-12, glide=0.01),
    ], chain={'saturation': {'drive': 0.3, 'mix': 0.5}}, variants=1, style=False, trim_db=-5.0)

klaxon = sound('klaxon', 'scifi',
    "The alarm of a fleet near in the drive, sounded once a second over the hum: one low buzzing voice that whoops up "
    "F2 to A2 in 0.2 s and holds (a pulse wave, three tenths high, with a second an octave up), band-passed at 1.4 kHz "
    "so it sits over the hum, with a 60 Hz roughness (alarms use it); hard on, hard off. 0.6 s.", [
        osc(0.0, 0.58, [[0, F2, 'exp'], [0.2, A2], [0.58, A2]], 'pulse', duty=0.3, env=hold(0.58, 0.004, 0.02), gain=-2),
        osc(0.0, 0.58, [[0, 2 * F2, 'exp'], [0.2, 2 * A2], [0.58, 2 * A2]], 'pulse', duty=0.25, env=hold(0.58, 0.004, 0.02),
            gain=-8, tremolo={'rate_hz': 60, 'depth': 0.35}),
    ], chain={'eq': {'low_cut_hz': 160, 'peak': {'hz': 1400, 'gain_db': 6, 'q': 0.8}, 'high_cut_hz': 5000},
              'saturation': {'drive': 0.3, 'mix': 0.5}},
    variants=1, style=False, trim_db=-1.0)

# --- The interface -----------------------------------------------------------------------------------------------------

menu_move = sound('menu_move', 'ui',
    "Moving along a menu: a small dry detent, a switch on an old console: a damped steel tick about 1.6 kHz and a 2 ms "
    "click of noise. 0.06 s.", [
        noise(0.0, 0.004, 'white', env=decay(0.004, 0.0003), filt=bp(3000, 1.0), gain=-8),
        modal(0.0, 0.07, 1600, 22, hardness=0.5, gain=-2, detune=20, ratios=[1, 1.9, 2.7]),
        thump(0.0, 400, 220, 0.04, gain=-10, glide=0.01),
        noise(0.0, 0.05, 'pink', env=decay(0.05, 0.002), filt=bp(1600, 2.0), gain=-6),
    ], chain={'saturation': {'drive': 0.4, 'mix': 0.6}},
    variants=3, vary={'pitch_cents': 50, 'gain_db': 1.0}, style=False, trim_db=-4.0)

menu_confirm = sound('menu_confirm', 'ui',
    "Choosing: the detent pressed home (a heavier click) and two soft notes, D5 then A5, rising: dark, short, a little "
    "FM. 0.28 s.", [
        noise(0.0, 0.005, 'white', env=decay(0.005, 0.0003), filt=bp(2400, 1.0), gain=-8),
        thump(0.0, 300, 140, 0.05, gain=-10, glide=0.02),
        fm(0.0, 0.1, D5, ratio=1, index=0.6, env=[[0, 0], [0.003, 1, 'db'], [0.1, 0]], gain=-4),
        fm(0.08, 0.2, A5, ratio=1, index=0.5, env=[[0, 0], [0.003, 1, 'db'], [0.2, 0]], gain=-5),
    ], chain={'eq': {'high_cut_hz': 6000}}, variants=1, style=False, trim_db=-2.0)

ui_refused = sound('ui_refused', 'ui',
    "A refusal (the engine room will not take a part; nothing to do): a dull double knock and a low buzz falling E3 "
    "to D3, short and flat, under the menu sounds' brightness. 0.26 s.", [
        noise(0.0, 0.004, 'white', env=decay(0.004, 0.0003), filt=bp(1800, 1.0), gain=-10),
        thump(0.0, 260, 120, 0.06, gain=-6, glide=0.02),
        thump(0.09, 240, 110, 0.06, gain=-8, glide=0.02),
        osc(0.0, 0.24, [[0, E3, 'exp'], [0.2, D3]], 'pulse', duty=0.3, env=hold(0.24, 0.004, 0.06), gain=-12,
            filt=lp(1400)),
    ], variants=1, style=False, trim_db=-2.0)

deal = sound('deal', 'ui',
    "A deal struck: four struck notes in turn, D4 F4 A4 D5, an octave lower than before, on heavy damped bars (FM, "
    "ratio 3.5, index falling) over a soft thump on the first: a handshake on a workbench, not a chime. 1.1 s.", [
        thump(0.0, 160, 70, 0.2, gain=-8),
        fm(0.0, 0.7, D4, ratio=3.5, index=[[0, 1.6], [0.4, 0.1]], env=decay(0.7, 0.002), gain=-4),
        fm(0.09, 0.7, F4, ratio=3.5, index=[[0, 1.5], [0.4, 0.1]], env=decay(0.7, 0.002), gain=-5),
        fm(0.18, 0.7, A4, ratio=3.5, index=[[0, 1.4], [0.4, 0.1]], env=decay(0.7, 0.002), gain=-5),
        fm(0.27, 0.85, D5, ratio=3.5, index=[[0, 1.3], [0.5, 0.1]], env=decay(0.85, 0.002), gain=-5),
    ], chain=dict({'eq': {'low_cut_hz': 60, 'high_cut_hz': 7000}}, **ROOM_SMALL), variants=1, style=False, trim_db=-1.0)

menu_departure = sound('menu_departure', 'scifi',
    "A game started from the first menu: setting out. A hatch clunk (recorded metal door slam, FSD50K 48980, 3 "
    "semitones down), then a low swell climbing D2 to A2 with a breath of rising noise, fading as it goes. 1.6 s.", [
        rec(DEV, '48980', 0.0, 0.45, offset=0.042, cents=-300, gain=-6, env=decay(0.45, 0.002), filt=lp(3000)),
        thump(0.0, 110, 45, 0.3, gain=-8),
        osc(0.15, 1.4, [[0, D2, 'exp'], [1.2, A2]], 'saw', env=[[0, 0, 'cos'], [0.7, 1, 'db'], [1.4, 0]], gain=-14,
            filt=lp(700)),
        osc(0.15, 1.4, [[0, D3, 'exp'], [1.2, 2 * A2]], 'triangle', env=[[0, 0, 'cos'], [0.8, 1, 'db'], [1.4, 0]], gain=-16),
        noise(0.15, 1.4, 'pink', env=[[0, 0, 'cos'], [0.8, 1, 'db'], [1.4, 0]],
              filt={'type': 'bandpass', 'cutoff': [[0, 300, 'exp'], [1.2, 1800]], 'q': 1.0}, gain=-2),
    ], variants=1)

# --- The cockpit -------------------------------------------------------------------------------------------------------

gun_ready = sound('gun_ready', 'ui',
    "The lance is ready again: a pawl dropping home (a recorded ratchet click, FSD50K 386203) and a short low tick on "
    "D5, quiet: heard often in a fight. 0.18 s.", [
        rec(DEV, '386203', 0.0, 0.05, offset=0.0, cents=-500, gain=-4, env=decay(0.05, 0.001), filt=hp(400)),
        rec(DEV, '386203', 0.045, 0.05, offset=0.038, cents=-700, gain=-6, env=decay(0.05, 0.001), filt=hp(400)),
        fm(0.05, 0.12, D5, ratio=2, index=0.4, env=[[0, 0], [0.003, 1, 'db'], [0.12, 0]], gain=-10),
    ], variants=1, style=False, trim_db=-4.0)

ship_engines_start = sound('ship_engines_start', 'scifi',
    "The tug's engines lighting: a starter's whine rising 200 to 600 Hz, three heavy chugs (thumps 0.25 s apart, the "
    "last firing), then the low roar (a saw on A1 under a low-pass, brown noise) settling and fading as the engines "
    "take. 1.9 s. A one-shot: the cockpit cannot yet stop a held hum (see the notes).", [
        osc(0.0, 0.8, [[0, 200, 'exp'], [0.75, 600]], 'saw', env=[[0, 0, 'cos'], [0.5, 1], [0.8, 0]], gain=-22,
            filt=lp(1800)),
        thump(0.15, 90, 40, 0.25, gain=-4),
        thump(0.40, 95, 40, 0.25, gain=-3),
        thump(0.65, 100, 38, 0.45, gain=0),
        noise(0.65, 0.05, 'pink', env=decay(0.05, 0.001), filt=bp(700, 1.0), gain=-4),
        osc(0.65, 1.25, 55.0, 'saw', env=[[0, 0], [0.05, 1, 'cos'], [0.6, 0.6, 'cos'], [1.25, 0]], gain=-10,
            filt=lp(320), tremolo={'rate_hz': 7, 'depth': 0.25}),
        noise(0.65, 1.25, 'brown', env=[[0, 0], [0.05, 1, 'cos'], [0.6, 0.6, 'cos'], [1.25, 0]], filt=lp(260), gain=-4),
    ], chain=ROOM_SMALL | {'eq': {'low_cut_hz': 28}, 'saturation': {'drive': 0.3, 'mix': 0.5}}, variants=1, style=False)

ship_hum = sound('ship_hum', 'scifi',
    "The tug's engines' note as the view changes to a moving tug: the low roar (saw on A1 low-passed, its octave, brown "
    "noise, a slow 7 Hz throb) swelling in and fading out. 2.0 s, one-shot (see ship_hum_loop for a held hum).", [
        osc(0.0, 2.0, 55.0, 'saw', env=[[0, 0, 'cos'], [0.3, 1], [1.2, 1, 'cos'], [2.0, 0]], gain=-8, filt=lp(320),
            tremolo={'rate_hz': 7, 'depth': 0.25}),
        osc(0.0, 2.0, 110.0, 'triangle', env=[[0, 0, 'cos'], [0.3, 1], [1.2, 1, 'cos'], [2.0, 0]], gain=-16),
        noise(0.0, 2.0, 'brown', env=[[0, 0, 'cos'], [0.3, 1], [1.2, 1, 'cos'], [2.0, 0]], filt=lp(260), gain=-2),
    ], chain={'eq': {'low_cut_hz': 28}, 'saturation': {'drive': 0.35, 'mix': 0.6}}, variants=1, style=False, trim_db=-3.0)

craft_engines_start = sound('craft_engines_start', 'scifi',
    "A drone's (hornet, maul) engine lighting: a small turbine spooling 400 to 1.2 kHz, a puff of gas and a light pulse "
    "hum on A2 coming in and fading. 1.3 s.", [
        osc(0.0, 1.2, [[0, 400, 'exp'], [0.9, 1200]], 'sine', env=[[0, 0, 'cos'], [0.6, 1], [1.2, 0, 'cos']], gain=-16),
        osc(0.0, 1.2, [[0, 800, 'exp'], [0.9, 2400]], 'sine', env=[[0, 0, 'cos'], [0.6, 1], [1.2, 0, 'cos']], gain=-24),
        noise(0.05, 0.3, 'pink', env=decay(0.3, 0.005), filt=bp(1500, 1.0), gain=-6),
        osc(0.2, 1.1, A2, 'pulse', duty=0.3, env=[[0, 0, 'cos'], [0.3, 1], [1.1, 0, 'cos']], gain=-12, filt=lp(900)),
    ], chain={'eq': {'low_cut_hz': 60}}, variants=1, style=False, trim_db=-1.0)

craft_hum = sound('craft_hum', 'scifi',
    "A drone's engine note as the view changes to it: a light pulse hum on A2 with a turbine whine about 1.1 kHz, "
    "swelling in and out. 1.6 s, one-shot (see craft_hum_loop for a held hum).", [
        osc(0.0, 1.6, A2, 'pulse', duty=0.3, env=[[0, 0, 'cos'], [0.25, 1], [1.0, 1, 'cos'], [1.6, 0]], gain=-10,
            filt=lp(900)),
        osc(0.0, 1.6, 1100.0, 'sine', env=[[0, 0, 'cos'], [0.25, 1], [1.0, 1, 'cos'], [1.6, 0]], gain=-22,
            vibrato={'rate_hz': 5, 'depth_cents': 8}),
        noise(0.0, 1.6, 'pink', env=[[0, 0, 'cos'], [0.25, 1], [1.0, 1, 'cos'], [1.6, 0]], filt=bp(800, 0.8), gain=-12),
    ], chain={'eq': {'low_cut_hz': 60}}, variants=1, style=False, trim_db=-1.0)

drive_slowing = sound('drive_slowing', 'scifi',
    "Coming out of the drive (asked for with the drive's spin-down, so it carries no tone of its own): a long rush of "
    "noise falling 3 kHz to 150 Hz and a soft low thud of ordinary space at the end. 1.4 s.", [
        noise(0.0, 1.3, 'pink', env=[[0, 0, 'cos'], [0.08, 1, 'db'], [1.3, 0]],
              filt={'type': 'bandpass', 'cutoff': [[0, 3000, 'exp'], [1.2, 150]], 'q': 1.0}, gain=0),
        thump(0.9, 70, 36, 0.45, gain=-10),
    ], variants=1, trim_db=-4.0)

pass_by = sound('pass_by', 'scifi',
    "A place passed by on the way (the cockpit names it in passing): a body of air going by, noise rising to 1.6 kHz and "
    "back down, with a low tone gliding 180 to 110 Hz across it as a Doppler shift would. 1.6 s.", [
        whoosh(0.0, 1.6, 180, 1600, gain=0, q=1.3, peak=0.45),
        osc(0.0, 1.6, [[0, 180, 'cos'], [0.65, 165], [0.9, 120], [1.6, 110]], 'triangle',
            env=[[0, 0, 'cos'], [0.7, 1, 'db'], [1.6, 0]], gain=-14),
    ], variants=1, trim_db=-1.0)

pod_rush = sound('pod_rush', 'scifi',
    "The escape pod blown free: explosive bolts (crack, thump 110 to 35 Hz), a blast of gas (recorded steam hiss, "
    "FSD50K 234782) and the pod's rush away, noise rising to 3 kHz and falling. 1.8 s.", [
        crack(0.0, gain=-4, cutoff=1500, length=0.01),
        thump(0.0, 110, 35, 0.5, gain=0, glide=0.1),
        rec(DEV, '234782', 0.01, 0.9, offset=0.28, cents=-300, gain=-4, env=arc(0.9, 0.03), filt=lp(6000)),
        whoosh(0.15, 1.6, 250, 3000, gain=0, q=1.1, peak=0.3),
        rumble(0.0, 200, 1.2, gain=-6),
    ], chain={'eq': {'low_cut_hz': 30}, 'compressor': {'threshold_db': -16, 'ratio': 3, 'attack_ms': 8, 'release_ms': 150}},
    variants=1, peak_at=0.01)


# --- The engine room, the chart, the bay -------------------------------------------------------------------------------

engine_room_open = sound('engine_room_open', 'foley',
    "The engine room opened: a hatch's latch and its heavy clunk (recorded metal door slam, FSD50K 48980, its first "
    "strike, 3 semitones down), a thump, and the vent fans' air swelling a moment (recorded extractor fan, FSD50K 219488). "
    "0.9 s.", [
        rec(DEV, '386203', 0.0, 0.05, offset=0.0, cents=-800, gain=-10, env=decay(0.05, 0.001), filt=hp(300)),
        rec(DEV, '48980', 0.05, 0.5, offset=0.042, cents=-300, gain=-3, env=decay(0.5, 0.002), filt=lp(3500)),
        thump(0.07, 100, 45, 0.3, gain=-8),
        rec(DEV, '219488', 0.1, 0.8, offset=3.0, gain=-14, env=arc(0.8, 0.25), filt=lp(2500)),
    ], chain=ROOM_SMALL, variants=1, style=False, trim_db=-2.0)

chart_mine = sound('chart_mine', 'foley',
    "A deposit taken with a scoop pod: a grind of rock and ice into the pod (recorded rocks in a bucket, FSD50K "
    "204110, 5 semitones down) and the pod's lid clunking shut (pipe thump and low knock). 0.9 s.", [
        rec(DEV, '204110', 0.0, 0.55, offset=0.55, cents=-500, gain=-4, env=decay(0.55, 0.005), filt=lp(3000)),
        rec(DEV, '369119', 0.55, 0.3, offset=0.096, cents=-500, gain=-4, env=decay(0.3, 0.002), filt=lp(2000)),
        thump(0.55, 110, 45, 0.3, gain=-6),
    ], chain=ROOM_SMALL, variants=1, style=False, trim_db=-2.0, peak_at=0.56)

bay_arrival = sound('bay_arrival', 'foley',
    "Arriving in the home bay: a deep boom of the ship settling into its cradle, the clamps closing (two recorded "
    "metal thumps), and a long low rumble in a big metal hall. 1.8 s.", [
        thump(0.0, 70, 30, 1.0, gain=0, glide=0.2),
        rumble(0.0, 200, 1.7, gain=-4, attack=0.08),
        rec(DEV, '369119', 0.35, 0.4, offset=0.096, cents=-700, gain=-6, env=decay(0.4, 0.002), filt=lp(2000)),
        rec(DEV, '369111', 0.55, 0.4, offset=0.194, cents=-800, gain=-8, env=decay(0.4, 0.002), filt=lp(2000)),
        noise(0.0, 0.3, 'pink', env=decay(0.3, 0.005), filt=bp(500, 1.2), gain=-4),
    ], chain={'eq': {'low_cut_hz': 26}, 'saturation': {'drive': 0.35, 'mix': 0.5},
              'room': {'size': 1.6, 'decay': 1.4, 'mix': 0.2}}, variants=1, style=False)

bay_doors = sound('bay_doors', 'foley',
    "The bay's doors closing: a heavy metal door sliding (recorded sliding metal door, FSD50K 208718, 4 semitones down, "
    "so slower and larger) and striking shut (recorded big metal door slam, FSD50K 406197) over a thump and a rumble, "
    "in the big hall. 3.1 s; the slam leads.", [
        rec(EVAL, '208718', 0.0, 2.4, offset=2.0, cents=-400, gain=-4,
            env=[[0, 0, 'cos'], [0.3, 1], [2.1, 1, 'cos'], [2.4, 0]], filt=hp(80)),
        rec(DEV, '406197', 2.2, 0.85, offset=0.305, cents=-200, gain=0, env=decay(0.85, 0.002), filt=hp(40)),
        thump(2.22, 65, 30, 0.7, gain=-2, glide=0.12),
        rumble(2.22, 180, 0.85, gain=-6),
    ], chain={'eq': {'low_cut_hz': 26}, 'room': {'size': 1.6, 'decay': 1.4, 'mix': 0.18},
              'fade': {'in': 0.0, 'out': 0.2}}, variants=1, style=False, peak_at=2.24)

bay_doors_open = sound('bay_doors_open', 'foley',
    "The bay's doors opening: the seal letting go (a recorded hiss of gas, FSD50K 327534, low-passed), a motor's whine "
    "rising 90 to 180 Hz and the doors grinding open (the recorded sliding door, 5 semitones down). 2.6 s.", [
        rec(DEV, '327534', 0.0, 1.0, offset=3.0, gain=-10, env=arc(1.0, 0.04), filt=lp(3500)),
        osc(0.2, 2.3, [[0, 90, 'exp'], [1.0, 180], [2.3, 180]], 'saw', env=[[0, 0, 'cos'], [0.4, 1], [1.9, 1, 'cos'], [2.3, 0]],
            gain=-16, filt=lp(800)),
        rec(EVAL, '208718', 0.4, 2.1, offset=1.6, cents=-500, gain=-6,
            env=[[0, 0, 'cos'], [0.4, 1], [1.7, 1, 'cos'], [2.1, 0]], filt=hp(80)),
        rumble(0.3, 150, 2.2, gain=-8, attack=0.3),
    ], chain={'eq': {'low_cut_hz': 26}, 'room': {'size': 1.6, 'decay': 1.4, 'mix': 0.18}}, variants=1, style=False)

bay_turn = sound('bay_turn', 'foley',
    "The ship turned on the bay's turntable: an old metal crank's squeak (recorded, FSD50K 395041, 7 semitones down), a "
    "gear's ratchet and a heavy clunk as it stops. 1.0 s.", [
        rec(DEV, '395041', 0.0, 0.75, offset=0.15, cents=-700, gain=-6, env=[[0, 0, 'cos'], [0.05, 1], [0.6, 1, 'cos'],
                                                                         [0.75, 0]], filt=hp(150)),
        rec(DEV, '386203', 0.2, 0.3, offset=0.0, cents=-1000, gain=-10, env=decay(0.3, 0.001)),
        rec(DEV, '369119', 0.72, 0.3, offset=0.096, cents=-800, gain=-4, env=decay(0.3, 0.002), filt=lp(1800)),
        thump(0.72, 80, 36, 0.3, gain=-6),
    ], chain={'eq': {'low_cut_hz': 30}, 'room': {'size': 1.6, 'decay': 1.2, 'mix': 0.16}}, variants=1, style=False,
    trim_db=-3.0)

# --- The spindrive -----------------------------------------------------------------------------------------------------
# One voice for all its sounds: a heavy spinning mass. The note is 147 Hz (D3 is 146.83): a whole number of cycles in the
# 2.0 s loop. Partials: the note (saw, low-passed), its octave below (sine), a beating second voice 0.5 Hz sharp (a whole
# number of beats in the loop), a 4 Hz throb (8 to the loop) and a band of noise at 700 Hz. The spin-up ends on the steady
# note and the spin-down starts on it, so the pack's files are joined from these renders by ship.py (cross-fades of 60 ms
# into and out of the loop).

DRIVE = 147.0
LOOP_S = 2.0


def drive_layers(start, length, pitch, env, beat=True, throb=0.25):
    def sub(curve):
        return [[p[0], p[1] / 2] + p[2:] for p in curve] if isinstance(curve, list) else curve / 2

    def plus(curve, hz):
        return [[p[0], p[1] + hz * p[1] / DRIVE] + p[2:] for p in curve] if isinstance(curve, list) else curve + hz

    layers = [
        osc(start, length, pitch, 'saw', env=env, gain=-10, filt=lp(900), tremolo={'rate_hz': 4, 'depth': throb}),
        osc(start, length, sub(pitch), 'sine', env=env, gain=-6),
        noise(start, length, 'pink', env=env, filt=bp(700, 1.2), gain=-8),
    ]
    if beat:
        layers.append(osc(start, length, plus(pitch, 0.5), 'triangle', env=env, gain=-14))
    return layers


drive_loop = sound('drive_loop', 'scifi',
    "The spindrive running: a heavy mass spinning, its note on 147 Hz (D3) with the octave below, a second voice 0.5 Hz "
    "sharp that makes it swell once a second, a 4 Hz throb and a band of noise. A 2.0 s loop; mono (the drive is the "
    "tug's own).", [bed(l) for l in drive_layers(0.0, LOOP_S, DRIVE, None)],
    chain={'eq': {'low_cut_hz': 30}, 'saturation': {'drive': 0.2, 'mix': 0.4}},
    use='loop', loop={'seconds': LOOP_S}, variants=1, style=False, trim_db=-3.0)

UP_S = 3.0
UP_PITCH = [[0, 49.0, 'exp'], [0.9, 98.0, 'exp'], [2.55, DRIVE], [UP_S, DRIVE]]
drive_spin_up = sound('drive_spin_up', 'scifi',
    "The spindrive spinning up: a clank of the coils engaging, then the note climbing 49 to 147 Hz in 2.55 s, fast at "
    "first, the throb coming in; the last 0.45 s is the steady note, so it runs into the loop. 3.0 s.",
    [rec(DEV, '369119', 0.0, 0.4, offset=0.096, cents=-900, gain=-8, env=decay(0.4, 0.002), filt=lp(1500))]
    + drive_layers(0.0, UP_S, UP_PITCH, [[0, 0, 'cos'], [0.25, 0.5], [2.4, 1.0, 'cos'], [UP_S, 1.0]]),
    chain={'eq': {'low_cut_hz': 30}, 'saturation': {'drive': 0.2, 'mix': 0.4}}, variants=1, style=False, trim_db=-3.0)

DOWN_S = 1.8
drive_spin_down = sound('drive_spin_down', 'scifi',
    "The spindrive running down: from the steady note, the pitch falls to 56 Hz, slowly at first, and the loudness to "
    "nothing. 1.8 s.",
    drive_layers(0.0, DOWN_S, [[0, DRIVE, 'exp'], [0.5, 130.0, 'exp'], [DOWN_S, 56.0]],
                 [[0, 1.0], [0.4, 0.85, 'cos'], [DOWN_S, 0]]),
    chain={'eq': {'low_cut_hz': 30}, 'saturation': {'drive': 0.2, 'mix': 0.4}}, variants=1, style=False, trim_db=-3.0)

JOURNEY_S = 3.0 + 2 * LOOP_S + 1.8
drive_journey = sound('drive_journey', 'scifi',
    "For listening only (not shipped): a whole journey as the cockpit plays it, the spin-up, two turns of the steady "
    "note and the spin-down, drawn as one sound from the same voice.",
    [rec(DEV, '369119', 0.0, 0.4, offset=0.096, cents=-900, gain=-8, env=decay(0.4, 0.002), filt=lp(1500))]
    + drive_layers(0.0, JOURNEY_S, [[0, 49.0, 'exp'], [0.9, 98.0, 'exp'], [2.55, DRIVE], [7.0, DRIVE, 'exp'],
                                     [7.5, 130.0, 'exp'], [JOURNEY_S, 56.0]],
                   [[0, 0, 'cos'], [0.25, 0.5], [2.4, 1.0, 'cos'], [7.0, 1.0], [7.4, 0.85, 'cos'], [JOURNEY_S, 0]]),
    chain={'eq': {'low_cut_hz': 30}, 'saturation': {'drive': 0.2, 'mix': 0.4}}, variants=1, style=False, trim_db=-3.0)

# --- Held hums and ambience (loops) ------------------------------------------------------------------------------------

ship_hum_loop = sound('ship_hum_loop', 'scifi',
    "The tug's engines held (for a cockpit that starts and stops the hum as a voice, as it does the drive's): the low "
    "roar of ship_hum as a 6 s loop.", [
        bed(osc(0.0, 6.0, 55.0, 'saw', gain=-8, filt=lp(320), tremolo={'rate_hz': 7, 'depth': 0.25})),
        bed(osc(0.0, 6.0, 110.0, 'triangle', gain=-16)),
        bed(noise(0.0, 6.0, 'brown', filt=lp(260), gain=-2)),
    ], chain={'eq': {'low_cut_hz': 28}, 'saturation': {'drive': 0.35, 'mix': 0.6}},
    use='loop', loop={'seconds': 6.0}, variants=1, style=False, trim_db=-6.0)

craft_hum_loop = sound('craft_hum_loop', 'scifi',
    "A drone's engine held (for a cockpit that can start and stop it): craft_hum as a 4 s loop.", [
        bed(osc(0.0, 4.0, A2, 'pulse', duty=0.3, gain=-10, filt=lp(900))),
        bed(osc(0.0, 4.0, 1100.0, 'sine', gain=-22, vibrato={'rate_hz': 5, 'depth_cents': 8})),
        bed(noise(0.0, 4.0, 'pink', filt=bp(800, 0.8), gain=-12)),
    ], chain={'eq': {'low_cut_hz': 60}}, use='loop', loop={'seconds': 4.0}, variants=1, style=False, trim_db=-7.0)

# Hull creaks and ticks for the beds: the recorded big door creak (FSD50K 273466) an octave or so down, and a ratchet click.
def creak(start, cents, gain, offset=3.3, length=1.2, pan=None):
    return rec(DEV, '273466', start, length, offset=offset, cents=cents, gain=gain,
               env=[[0, 0, 'cos'], [0.2, 1], [length - 0.4, 1, 'cos'], [length, 0]],
               filt={'type': 'bandpass', 'cutoff': 450, 'q': 0.6}, pan=pan)


amb_engine_room = sound('amb_engine_room', 'ambience',
    "The engine room's air (no cue yet; see the notes): the three vent fans (a recorded extractor fan, FSD50K 219488, "
    "two crossfaded pairs panned apart, one a tone lower), the drive's frame humming on D (49 and 98 Hz) under them, "
    "and the hull creaking now and then. A 12 s stereo loop, quiet under the music.",
    looped(DEV, '219488', 12.0, 1.0, (2.6, 4.6), gain=-4, filt=lp(3000), pan=-0.5)
    + looped(DEV, '219488', 12.0, 1.0, (3.1, 5.2), cents=-200, gain=-5, filt=lp(2600), pan=0.5)
    + [bed(osc(0.0, 12.0, 49.0, 'sine', gain=-14)), bed(osc(0.0, 12.0, 98.0, 'triangle', gain=-22)),
       creak(2.5, -1200, 6, pan=-0.3), creak(8.2, -1000, 4, offset=3.5, pan=0.4)],
    chain={'eq': {'low_cut_hz': 30}}, use='loop', loop={'seconds': 12.0}, channels=2, variants=1, style=False,
    trim_db=-14.0, vary={'scatter_s': 1.0})

amb_bay = sound('amb_bay', 'ambience',
    "The home bay (no cue yet): a big cold hall, low air moving (wind from 120 Hz, slow gusts, two independent sides), a "
    "deep rumble, and far metal settling: hull creaks and a far clank in a long room. A 16 s stereo loop.", [
        bed(noise(0.0, 16.0, 'brown', filt=lp(180), gain=-6, spread=0.8)),
        {'source': {'type': 'wind', 'band_hz': 120, 'turbulence': 0.25, 'gust_hz': 0.15}, 'start': 0, 'length': 16.0,
         'filter': lp(1200), 'gain_db': -10, 'spread': 1.0},
        creak(3.0, -1200, 8, pan=-0.6),
        creak(11.0, -1400, 6, offset=3.5, pan=0.5),
        rec(DEV, '369119', 7.5, 0.5, offset=0.096, cents=-900, gain=-2, env=decay(0.5, 0.002), filt=lp(1200), pan=0.2),
    ], chain={'eq': {'low_cut_hz': 25}, 'room': {'size': 2.2, 'decay': 2.2, 'mix': 0.3}}, use='loop', loop={'seconds': 16.0},
    channels=2, variants=1, style=False, trim_db=-15.0, vary={'scatter_s': 1.5})

amb_cockpit = sound('amb_cockpit', 'ambience',
    "The tug's cabin in flight (no cue yet): air through the cabin (pink noise under 1.2 kHz, two sides), the life "
    "support's faint hum on A1 and A2 with a slow swell, and the hull ticking in the cold now and then. A 16 s stereo "
    "loop, the quietest bed.", [
        bed(noise(0.0, 16.0, 'pink', filt=lp(1200), gain=-10, spread=1.0)),
        bed(osc(0.0, 16.0, 55.0, 'sine', gain=-16, tremolo={'rate_hz': 0.25, 'depth': 0.3})),
        bed(osc(0.0, 16.0, 110.0, 'triangle', gain=-26)),
        rec(DEV, '386203', 4.2, 0.08, offset=0.0, cents=-1200, gain=8, env=decay(0.08, 0.001), filt=hp(600), pan=-0.4),
        rec(DEV, '386203', 10.6, 0.08, offset=0.038, cents=-1400, gain=6, env=decay(0.08, 0.001), filt=hp(600),
            pan=0.5),
        creak(13.0, -1500, 4, pan=0.1),
    ], chain={'eq': {'low_cut_hz': 30}}, use='loop', loop={'seconds': 16.0}, channels=2, variants=1, style=False,
    trim_db=-16.0, vary={'scatter_s': 1.0})

SOUNDS = [lance, blaster, hit_taken, system_damaged, bump, bump_heavy, hit_given, explosion, launch, hail, klaxon,
          menu_move, menu_confirm, ui_refused, deal, menu_departure, gun_ready, ship_engines_start, ship_hum,
          craft_engines_start, craft_hum, drive_slowing, pass_by, pod_rush, engine_room_open, chart_mine, bay_arrival,
          bay_doors, bay_doors_open, bay_turn, drive_spin_up, drive_loop, drive_spin_down, drive_journey, ship_hum_loop,
          craft_hum_loop, amb_engine_room, amb_bay, amb_cockpit,
          call_ringing, call_waiting, call_urgent, call_live, call_hung_up, call_ended]

FLOWS = [
    {'name': 'a fight', 'sounds': ['lance', 'hit_given', 'blaster', 'blaster', 'hit_taken', 'gun_ready', 'lance',
                                    'hit_given', 'explosion'], 'gap': 0.15},
    {'name': 'a ram', 'sounds': ['bump', 'bump_heavy', 'hit_taken', 'system_damaged'], 'gap': 0.3},
    {'name': 'menus', 'sounds': ['menu_move', 'menu_move', 'menu_move', 'menu_confirm', 'ui_refused'], 'gap': 0.12},
    {'name': 'engines', 'sounds': ['ship_engines_start', 'ship_hum', 'launch', 'craft_engines_start', 'craft_hum'],
     'gap': 0.1},
    {'name': 'trade', 'sounds': ['hail', 'menu_confirm', 'deal'], 'gap': 0.3},
    {'name': 'a call', 'sounds': ['call_ringing', 'hail', 'call_live', 'call_waiting', 'call_urgent', 'call_hung_up',
                                  'call_ended'], 'gap': 0.5},
    {'name': 'home', 'sounds': ['bay_arrival', 'bay_turn', 'bay_doors', 'bay_doors_open'], 'gap': 0.3},
]

PROJECT_NOTES = (
    "The Long Ebb (a Starspeed game): its effects redesigned and its missing cockpit, bay, chart and menu sounds added, "
    "2026-12-12. A worn salvage tug in a cold, thin, patched-together world: heavy, mechanical, dull metal; weight "
    "unpitched; metal damped soon; nothing bell-like but the radio. Recordings are FSD50K's CC0 field recordings only, "
    "layered under synthesis. The game's mixer resamples every recording to its output rate (44.1 kHz by default) by "
    "straight lines, keeps 16 bits and plays a mono file on both sides with no position; it has no random choice among "
    "variants, so one variant ships. Loudness: one set at -16 LUFS (loudest 200 ms) with trims; the cue volumes of the "
    "game's cues.json set the in-game balance on top.")


def current():
    """The earlier set as references: each earlier file played whole under the new set's id (the page then plays the
    earlier one beside the new one). drive_run, the earlier spin-up and loop in one file, stands under drive_journey;
    the earlier blow on the tug, which also served for a part lost, under system_damaged too."""
    files = {'lance': 0.5, 'blaster': 0.26, 'hit_taken': 0.32, 'bump': 0.6, 'bump_heavy': 1.05, 'hit_given': 0.22,
             'explosion': 1.6, 'launch': 0.8, 'hail': 0.42, 'klaxon': 0.62, 'menu_move': 0.07, 'menu_confirm': 0.22,
             'deal': 1.0, 'drive_spin_up': 3.0, 'drive_spin_down': 1.8}
    out = []
    by_id = {s['id']: s for s in SOUNDS}
    for sid, length in files.items():
        new = by_id[sid]
        out.append(sound(sid, new['category'], 'The earlier sound (22,050 Hz, generated by tools/sfx.py), as it was.',
                         [rec(CUR, sid, 0.0, length, env=[[0, 1], [length, 1]])],
                         variants=1, style=False, trim_db=new.get('trim_db', 0.0)))
    out.append(sound('system_damaged', 'scifi', 'The earlier sound: the blow on the tug (hit_taken.wav) served here too.',
                     [rec(CUR, 'hit_taken', 0.0, 0.32, env=[[0, 1], [0.32, 1]])], variants=1, style=False))
    out.append(sound('drive_journey', 'scifi', 'The earlier drive_run.wav: the spin-up and one turn of the loop.',
                     [rec(CUR, 'drive_run', 0.0, 4.633, env=[[0, 1], [4.633, 1]])], variants=1, style=False,
                     trim_db=-3.0))
    loop_s = 36000 / 22050
    out.append(sound('drive_loop', 'scifi', 'The earlier drive_loop.wav (1.633 s at 22,050 Hz, played as a loop).',
                     [rec(CUR, 'drive_loop', 0.0001, loop_s, env=[[0, 1], [loop_s, 1]])], use='loop',
                     loop={'seconds': round(loop_s, 4)}, variants=1, style=False, trim_db=-3.0))
    return out


if __name__ == '__main__':
    common = dict(variants=3, seed=1207, style={'space': {'size': 0.5, 'decay': 0.45, 'mix': 0.1}, 'tilt_db': -2.0},
                  level={'mode': 'match', 'ceiling_dbtp': -1, 'limit_db': 6, 'target_lufs': -18})
    save('project.json', 'The Long Ebb: sound effects', SOUNDS, flows=FLOWS, notes=PROJECT_NOTES, **common)
    save('current.json', 'The Long Ebb: the earlier sounds', current(),
         notes='The earlier set, for comparison: each file as the game had it, levelled as the new set is.', **common)
    print('wrote project.json and current.json')
