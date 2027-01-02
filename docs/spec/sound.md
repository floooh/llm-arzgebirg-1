# Sound

This is an experiment in the branch `sound-experiment`. One hears the landscape around the camera: wind, water,
grasshoppers and birds. Everything is computed while the program runs, there are no recordings. Noises of people, mills
and farm animals are still missing.

## How it works

`src/sound/` has two public parts. `soundscape.h` computes the samples and knows nothing about sound devices, so the
tool `sounddump` can use it too. `sound.h` plays them with `sokol_audio.h`.

The samples are computed in the main loop, because the web version has no threads (D5 in
[requirements.md](requirements.md)). The buffer is a quarter of a second long, so a slow frame doesn't cause a gap. This
also means that a sound comes up to a quarter of a second late, which doesn't matter for a landscape.

The sound fades together with the picture. A jump to another place creates everything in a single frame, which takes
much longer than the buffer lasts, and a browser then repeats the last samples over and over. That's why a jump only
starts when nothing but silence is left in the buffer, see "Teleporting" in [frame.md](frame.md).

On an M1 Pro, this takes 0.07 ms per frame at the start and 0.2 to 0.3 ms while running along the Schwarzwasser.

## Wind (`wind.c`)

Moving air is only loud where it hits something, so one hears the plants rather than the wind itself. Needles sigh with
a soft noise whose pitch rises with the speed of the air. Leaves and grass rustle. This is made of more than a thousand
short noises per second, one for each leaf that hits another, so that the sum is only slightly rough. With fewer and
harder ones, it sounded like rain. In the open, strong gusts add a quiet whoosh around the ears.

The surroundings are divided into eight patches, near and far ones in turns. Four times a second, the program looks at
three points in each of them to find out what grows there. Every patch has its own gusts, and the gusts travel with the
wind: one can hear them coming through the forest, passing by and leaving again. Between them it's almost silent. The
strength depends on the weather, and the waves that move the plants in the picture also have a small influence.

The wind is meant to stay in the background. An earlier version with one steady noise for each ear was louder than the
birds and the grasshoppers, and sounded like surf.

## Water (`brook.c`)

Most of the sound of a small stream is a murmur: seven bands of noise, each of which gets louder and softer on its own
several times a second. On top of it are single bubbles. Each bubble rings at a pitch that depends on its size, and they
are short and come in random order. Once or twice a second there's a large one whose pitch rises, which goes "gluck". A
river has so many bubbles that only an even rushing noise is left. Streams below a width of about 2 m only murmur and
gurgle, the Schwarzwasser with its 11 m only rushes, and everything in between is a mixture.

The loudness follows from the power of the falling water: how much of it there is, and how steeply it falls. Steep
stretches are therefore louder, and weirs are the loudest of all without being a special case. The rushing of a river is
made quieter than that, because it would drown out everything else. Steep and fast water also has more bubbles, changes
faster and sounds brighter than calm water.

Grass and bushes on the way swallow part of the sound, and a small stream also flows in a ditch. So a small stream can
only be heard nearby: it's about 20 dB quieter at a distance of 20 m, and silent at 40 m. Its bubbles disappear first
and leave a soft noise. The Schwarzwasser can be heard across its valley.

## Animals (`animals.c`, `calls.c`)

`calls.c` describes what an animal sounds like, as a list of syllables with a pitch curve, overtones and noise. Each
call is a little different. `animals.c` decides where the animals live and when they sing. Each species has a grid whose
cells are as large as the territory of one animal, and everything about the animal follows from the hash of its cell. So
nothing has to be stored, and a bird still sits in the same tree when the player comes back.

The game is set at the end of August, when most birds have stopped singing. Only species which can still be heard at
that time were chosen. That's why the chaffinch only calls, and why there's no cuckoo, no blackbird song and no drumming
woodpecker.

| Where | Who |
| --- | --- |
| spruce forest, mainly its edge | coal tit |
| beech forest | nuthatch, mainly at the edge, and jay |
| inside any forest | black woodpecker, raven, a few robins and chaffinches |
| edge of any forest | robin, chaffinch (only its call), wood pigeon |
| edge of a forest with broad-leaved trees, and hedges | chiffchaff, great tit, a few wrens |
| hedges | yellowhammer, robin, chaffinch |
| open fields, meadows and pastures | a few skylarks, 45 m up in the air |
| streams | wren in the forest, grey wagtail in the open |
| villages | sparrow, great tit in the gardens |
| in the sky, close to a forest | buzzard |
| beech forest at night | tawny owl |
| dry pastures and fallow fields | bow-winged grasshopper |
| meadows and pastures | meadow grasshopper, above 500 m also the common green grasshopper |
| grain, hedges and high herbs, in the evening and at night | upland green bush-cricket |

Most birds live where trees or bushes are next to open land, so the richest sounds are at the edges of forests and along
hedges. Far away from trees there are only a few birds. These are the calls per minute which can be heard clearly, as
the median of 40 random places:

| Place | At midday | Early in the morning |
| --- | --- | --- |
| edge of a forest | 39 | 71 |
| along a hedge | 28 | 44 |
| inside a forest | 21 | 38 |
| open land without trees and hedges | 9 | 14 |

Many species also live only in some parts of the land, each a few hundred meters wide, so that two forests don't sound
the same. At an average place, one can hear 3 to 8 species. In the first version it was 12 in every forest, and it
sounded as if every bird lived everywhere. How often they sing is the parameter "bird calls" in the debug UI. Birds are
also 6 dB louder than in nature (`BIRDS_LOUDER` in `animals.c`), because otherwise they are lost next to wind and water.

Most birds sing in the morning, and the robin once more in the evening. Grasshoppers need the sun: they are quiet at
night, in fog and below heavy clouds. All animals fall silent when somebody comes too close.

Every animal has a position in the world, and its direction and distance follow from it. Distant ones are softer and
duller, and an echo from the trees and slopes is added (`echo.c`). Insects have no echo, because they are too soft for
it. It's normal stereo sound, so one can't hear if a bird is above or below.

Now and then a bumblebee or a fly passes by on a warm day, or goes from flower to flower next to the player (`hum.c`).
They have no territory, because one can only hear them within a few meters.

## Switching it off

The button with the loudspeaker on the map screen and the one on the web page switch the sound on and off. The slider
next to the button on the map changes the volume. `sound=0` starts the program without sound, and the device is only
opened when it's switched on.

## Checking the sounds

`sounddump` writes a WAV file without playing anything, and `tools/spectrogram.py` turns one or more files into a
picture. Its comment says what it needs.

```
.fibs/dist/macos-ninja-release/sounddump robin.wav animal=robin
.fibs/dist/macos-ninja-release/sounddump field.wav x=-2486 z=-3626 hour=14 weather=0.1 seconds=40
.fibs/dist/macos-ninja-release/sounddump river.wav x=-2130 z=50 only=water
venv/bin/python tools/spectrogram.py sheet.png recording.wav robin.wav
```

The birds were compared with recordings from xeno-canto on Wikimedia Commons, which aren't part of this repository:

| Species | Compared with |
| --- | --- |
| robin, wren, chiffchaff, coal tit, yellowhammer, skylark, buzzard, black woodpecker, nuthatch, wood pigeon, grey wagtail | a clear recording, shape and pitch match |
| raven, jay, sparrow, tawny owl | a recording with a lot of noise, only the pitch and the rhythm could be checked |
| great tit, chaffinch | no usable recording yet |
| grasshoppers, bush-cricket, bumblebees and flies | no recording yet |

The wind was compared with recordings from a spruce and a pine forest, and the water with three small streams and two
rivers, also from Wikimedia Commons. For the streams, the loudness of each part of the spectrum and how much it changes
within fractions of a second were measured and copied. The first version, made only from a formula for bubbles, had runs
of bubbles like a scale and hardly any low tones.

## Open

- The web version wasn't tested. Browsers only play sound after a click, a tap or a key.
- The position of the trees isn't used: a bird sits in the forest, but not in a certain tree.
