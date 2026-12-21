# Mesh: a 68040/060 + RTG demo

**Why:** show what the Picasso96 display plus the fast CPU of the OpenAARS
Minimig can do, in about three minutes.

**Look:** black background, wireframe in white and grey, 3D camera moves.
Colour is saved for emotion and focus: the hero node is amber, each friend
brings its own colour, confusion drains it to grey and red.

**Story:** one mesh node in the dunes of The Hague is alone and pings. It finds
a first friend, then the west of the Netherlands, the whole country and Europe,
loses everyone, finds them again, and says hello to the world. The credits
close the demo.

| Pattern | Time | Stage |
|---|---|---|
| 0-1 | 0:00 | opening: sea, dunes, a ping without an answer |
| 2-4 | 0:15 | early days: polder, windmill, first friend |
| 5-7 | 0:38 | growth: the map, cities, links on the beat |
| 8-9 | 1:01 | the whole country |
| 10-11 | 1:17 | Europe |
| 12 | 1:32 | confusion: loops, broken links |
| 13-14 | 1:40 | alone: the heartbeat stops, 2.7 s of silence, a tear; then a ping |
| 15 | 1:55 | "you are not alone": the jump for joy |
| 16-17 | 2:03 | regaining joy: the links return in rings, up to all of Europe |
| 18-20 | 2:18 | the world: the globe turns, every continent joins |
| 21 | 2:41 | happy ending: the friends form a beating heart around the Earth |
| 22-24 | 2:49 | back on the beach: credits, shout outs with their logos |

**Music:** an original 4 channel ProTracker module, 125 BPM, speed 6, 25
patterns = 192 s. Every sample is synthesised by `music/mkmod.py`.

## Approaches

- **C with an own line drawer (chosen):** anti-aliased lines in fast RAM, only
  the touched 16 byte cells copied to the card; the card clears by hardware.
- Hardware lines only: faster, but hard edges, no glow, no depth fading.
- All assembler: fastest, slow to change. Only for inner loops if needed.

## How it fits together

- The Earth is a real sphere under a flat patch around The Hague, so the map
  bends into a globe by itself while the camera climbs. The map is stylistic:
  `tools/mkmap.py` reduces Natural Earth coastlines to about 700 points.
- Every circle of friends (west, country, Europe, world) is drawn only from the
  heights where it can be told apart; from higher up it is a light with links.
- Three clocks: `M` is the position in the music. `R` is `M` without the two
  patterns in which the hero is alone. `P` runs the scenes near The Hague and
  stands still while the camera is out in the world.
- `pen` is a line width in pixels, `penw` one in kilometres: near is thick.

- `src/scene.c`: story, camera, 3D, lines. No OS calls; time in, pixels out.
- `src/player.c`: the MOD player's logic. No OS calls; tick in, Paula values out.
- `src/amiga.c`: screen, palette, CIA timer, Paula, keyboard.
- `src/host.c`: the same scene and player on the PC, for the preview and tests.

The picture is a function of the music position. A slow frame drops, it never
breaks the sync. Default 640x480 in 8 bit, `HIRES` = 1280x720. The palette is
16 hues x 16 levels, so pulses and fades are palette writes.

Multitasking stays on. ESC, a mouse button or CTRL-C ends the demo.

**Left out:** AHI, non-Picasso96 screens, 68020/030 support.
