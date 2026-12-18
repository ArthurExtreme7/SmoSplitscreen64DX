# SmoSplitscreen64DX
Local 2p multiplayer for **Super Mario Odyssey 1.0.0**: each with their own character, camera and Cappy.
Framework for custom character models without sacrificing on mario's costumes
Mario 64 from libsm64 cause why not

has very heavy use of claude

A [Hakkun](https://github.com/fruityloops1/LibHakkun) module, built from
[Hakkun-Example](https://github.com/fruityloops1/Hakkun-Example).

## What it does

- A second real Mario on controller 2, switched on with Odyssey's own 2-player mode (pause menu)
- Whoever dies turns into a bubble: fly it (joystick, A up, B down, or hold X or Y to fly fast and straight to the other player)
- **Proper** splitscreen (vertical/horizontal) and Sharedscreen
- The players can pick each other up (X or Y; whoever is carried breaks free with A)
- Characters: Mario, Mario 64, and one for each folder in `romfs/Characters`, Comes with an 3d world character pack made by **GavinGamers** and an luigi model by **WexosMK** and **Atlas**
  [HOW TO ADD A CHARACTER](characters/romfs/Characters/HOW%20TO%20ADD%20A%20CHARACTER.txt).
- **Mario 64**: SM64's own Mario (libsm64) with his moves, sounds, health and look, as in the SM64-Odyssey mod this comes from. A jumps, Y punches, ZL/ZR crouches, X throws Cappy; D-pad Left, Right and
  Down are the wing, metal and vanish caps. He needs the SM64 US ROM on the SD card, `sd:/sm64.z64`; without it he doesn't work
- R takes you to the other player and clones his capture
- D-pad Up opens the config menu. Settings are kept in `sd:/TwoPlayerOdyssey.ini`.
- In cutscenes with player 1 in them (moons, the Odyssey, flights to other kingdoms), player 2 stands next to him and does the same (looks a little bad but whatever)
- Splitscreen speed: "Fast mode" draws the two halves in turns (each half every other frame), also lets far things fade out, ends shadows at the game's usual distance from the nearer player, and leaves out sun rays and lens flares. basically turns the game from 60fps to 30fps so it can run without too much stress on the gpu. still lags a little in metro kingdom though. reccomended on native hardware, tanky pc doesn't need it

## Building

The characters, their voices and Mario 64's textures are in this repository. The game is not, nor Mario 64's model.

1. `git submodule update --init --recursive`, and the standard library in `lib/std` as in Hakkun-Example.
2. The characters' models are in `characters/local/<character>/<outfits>/`, their `character.ini` and voices in `characters/romfs/Characters`.
   `cmake -DBUNDLE_MODELS=OFF` makes a build without both. `tools/voices.py` makes a voice mod small enough for a character's folder (needs the game's files in `../romfs`).
3. For Mario 64: get his model with `python3 import-mario-geo.py` in `libsm64` (downloads it from the SM64 decompilation). Only to change the rest: his materials (`libsm64/switch/material/mkmat2.py`) and
   his power meter (`libsm64/switch/material/mkhud.py`, from the game's files) are generated, and so are his
   colours: `pip install pillow texture2ddecoder`, then `python3 tools/mario64_colors.py` (the list is in `src/mario64_colors.h`;
   after changing it, run `mkmat2.py` again too).
4. `mkdir build && cd build && cmake .. -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja`

The mod is in `build/sd/atmosphere/contents/0100000000010000/`.
