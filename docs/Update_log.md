# Update Log/更新日志

This changelog covers the Win32 project. It is separate from the UWP changelog.

## 1.2

New features:

* Achievements: a new additional feature, with 15 specific achievements, avaliable in survival mode.

* Multiple Language (Only Chinese at the moment)

* Adding "Indev" world type, with 4 new subtypes: Island, Floating, Flat and Inland.
  
  * Hidden world: Infdev 20100227.

* Screenshots (Part of Debug Function, with key F2).

* Chatting (Part of Debug Function, with key T).

* Extended Multiplayer Mode (with optimized skin and more world types avaliable).

* Server avaliable. Now the game is able to join server in MCPE 0.1-0.8.

Bug fix:

* Spectator mode with touch input can fly up and down.

* Fixed cobblestone's rendering issue in Indev and Alpha world at chest page.

* Y=0 no longer have stones in Alpha world.

* Solving yellow wool, brown wool, lapis ore's icon error.

* Deciding whether a Indev/Alpha world is a hidden world no longer depends on seed.

Improvements:

* Lakes can spawn in infinite, sky and alpha worlds.

* Sky, Indev and Alpha worlds (don't naturally spawn spruce and birch) now generates a chest with those trees' saplings.

* Less caves will spawn to improve performance on old devices.

* Bedrock is added to creative player's inventory.

* Items on hand now shows their name in Keyboard input.

* Slightly expand the reginal determination for activating nethor reactor.

* Blocks and items from PE 0.7 and 0.8 are compatible. Their crafting recipies can also be shown in server. Meanwhile, their full functions are not planed to be added.

* Ores' generation chance adjustment for Sky and Indev world. Now find enough diamonds in Indev-Floating and Sky worlds are easier.

* A few text adjustments.

* Saves will show last open time based on local time.

## 1.1.1

New features:

- A new world edit page, including:
  
  - Allow v1.0 saves to be converted to new version's formate and opened.
  
  - Old (Finite) world can be converted to infinite world.
  
  - World name revision
  
  - Function of converting to 0.9+ PE is not included. Please use the UWP version to convert your worlds.

Bug fix:

* Pressing Esc when sleeping can correctly leave bed instead of entering pause interface

Improvements:

- Blocks can be highlight by crosshair.

## 1.1

New features:

- Added the Alpha world type, including Alpha and Winter variants.
- Added spectator-mode X-ray viewing inside blocks (toggle with F in Creative mode).
- Enabled cave generation for the non-finite world types.
- Made Java-style and original-style UI selectable independently of the input mode.

Bug fix:

- Fixed sign-related save/reload crashes in Infinite and Sky worlds.
- Fixed snow and trees at chunk boundaries being lost after saving and reloading.
- Improved lighting under cliffs and trees in extended worlds, including saved lighting under trees.
- Increased gold-ore generation in Sky worlds for newly generated chunks.

Improvements:

* Improved touch D-pad behavior, including jumping while moving forward.
* Restore the ability to swim when using original D-Pad;
* Improved rendering and visual behavior, including translucent ice under Fancy graphics with Java Beta visuals.
* Added flowing water, flowing lava, ice and snow layers to the Creative inventory.
* Improved options and input handling.

## Earlier Win32 development (through 1.0)

### Platform and input

- Restored sound output.
- Replaced PowerVR OpenGL ES emulation with native WGL-based desktop OpenGL.
- Restored text input for world names, seeds and player names.
- Fixed eating food in keyboard mode.
- Improved mouse targeting, block breaking and placement, and screen-button hover feedback.
- Added keyboard shortcuts including F1, F5 and Q, and F3 debugging support.

### World generation, rendering and gameplay fixes

- Corrected infinite-world coordinates and spawn handling inherited from finite-world assumptions (from Project B).
- Introduced multi-region storage for infinite worlds (from Project B).
- Fixed missing chunk-boundary faces after adjacent chunks loaded (from Project B).
- Fixed crashes when loading existing Infinite worlds with Java Beta visuals enabled.
- Fixed snow and tree features disappearing after save/reload.
- Fixed mob spawning in Infinite and Sky worlds and unsafe Sky spawn positions.
- Corrected sun movement relative to the F3 compass and Java Beta behavior.
- Added biome-dependent grass and oak/birch leaf coloring for Java Beta visuals.
- Fixed Nether Reactor crashes and non-responsiveness, including in Infinite and Sky worlds.
