<h1 align="center">Minecraft PE 0.6.1 Windows Universal</h1>

<div align="center"><a href="README_zh-CN.md">简体中文</a></div>

This project is a Windows-focused continuation of the leaked Minecraft Pocket Edition 0.6.1 source code. It modernizes and maintains the game for Windows x86, x64 and ARM64, while adding input, rendering, world-generation and user-interface improvements. Unlike many MCPE 0.6.1 modifications that bring features from newer Minecraft versions, this project takes a different approach: exploring Minecraft's earlier history by recreating legacy Java Edition world generation, without introducing any new blocks.

If you are interested in the UWP build, please visit [Minecraft PE 0.6.1 UWP](https://github.com/CanghaiDragon/Minecraft-PE-0.6.1-UWP).

This project is intended for educational and preservation purposes only. Feel free to fork this project, but **DO NOT** use it for commercial purposes.

---

<h2 align="center">Gallery</h2>

![Gallery 1](docs/gallery1.png)

![Gallery 2](docs/gallery2.png)

![Gallery 3](docs/gallery3.png)

![Gallery 4](docs/gallery4.png)

---

<h2 align="center">Project status</h2>

| Target        | Status                              | Build system  |
| ------------- | ----------------------------------- | ------------- |
| Windows x86   | Supported                           | Visual Studio |
| Windows x64   | Supported                           | Visual Studio |
| Windows ARM64 | Supported                           | Visual Studio |
| Windows ARM32 | Experimental; No longer maintaining | Visual Studio |

</div>

The project is primarily developed and tested on Windows. Other platforms from the upstream projects are not official targets of this repository.

---

<h2 align="center">Features</h2>

### Original MCPE features

- Old finite-world generation
- Mobs, lighting, sky rendering and the Nether Reactor
- Touchscreen controls

![Nether Reactor](docs/nether_reactor.png)

<div align="center">The terminated Nether Reactor Towel</div>

### Additional gaming features

The additional features below can be experienced after opening the corresponding settings in Options → Additional. If you wish to have an experience close to the original MCPE 0.6.1, you can leave those settings off.

* Additional world type (Infinite, Sky, Alpha and Indev)

* Java Edition Beta visual effects

* Skin settings and skin import support

* Touch sneak option

* Debug Function

* Java Edition style UI

* Achievements

The Debug function includes four features: a Java Edition-style debug screen (toggled with F3), Spectator mode, screenshots, and chat, which are not available in the original MCPE 0.6.1. Their corresponding controls are shown below.

![F3 debug screen](docs/F3.png)

![Debug](docs/debug.png)

![Debug game](docs/debug_game.png)

<div align="center">Debug Function</div>

Details of the world types are shown below.

### Improvements

- Keyboard and mouse controls, including mouse capture and crosshair-centered mouse look
- Selectable touch or keyboard/mouse input mode
- Creative-mode running and "Spectator mode"
- Improved block interaction and touchscreen controls
- Render-distance and smooth-lighting options
- The ability to join servers

![Touch gameplay](docs/touch_game.png)

![Keyboard and mouse gameplay](docs/keyboard_game.png)

<div align="center">Different gaming screenshots under different input mode</div>

### Interface and customization

- Welcome screen for choosing language, input mode, performance setting and GUI scale
- Adjustable GUI and D-pad sizes
- Multilingual framework with Simplified Chinese already supported. (If you want your mother language to be supported, feel free to contact me via issue/discussion)

---

<h2 align="center">World types</h2>

### Compatibility

Infinite, Sky and Alpha world have a level saving format different from both the original MCPE 0.6.1 and later MCPE infinite versions like 0.9. The UWP build adds the function of convert to PE 0.9+. If you want to open them in later MCPE/BE versions, please use UWP version to convert your worlds to a original PE format. I **STRONGLY RECOMMEND** first open the converted world in a middle version (1.18 is tested and works well), as directly open it in Bedrock 1.26.x may cause compatibility issues.

This project remains based on MCPE 0.6.1, Saves from origin PE 0.1-0.6 can all be opened normally. Meanwhile, selected features from MCPE 0.7.x and 0.8.x are implemented primarily since v1.2, which means new blocks in PE 0.7-0.8 should also be supported.

It should be noted that selected features from MCPE 0.7.x and 0.8.x are implemented primarily to improve compatibility with older multiplayer servers and imported worlds, rather than to expand the original single-player gameplay. This is a basic compatibility layer, **not a complete implementation of MCPE 0.8.x**. Some features, such as animal breeding, are intentionally not implemented. **Missing features from later versions should not be considered bugs.** Reporting or requesting such features does not imply that they will be implemented in future updates. Full MCPE 0.8.x compatibility is not a development goal of this project.

### Old (finite) world

The original world type uses the same generator as the original MCPE 0.6.1. Players can play in a world with a boundary of 256×256, and the outer space is filled with invisible bedrock. Cave is unabled in the origin 0.6.1, and this version inherits this feature. Note that due to random-number variation, the spawn point in Creative mode and Survival mode is different in the original MCPE 0.6.1. This project inherits this feature.

### Infinite world

Infinite worlds use multi-region chunk storage and support exploration beyond the original 256×256 world boundary. The generator is adapted from the finite generator, which means you can find the exact same terrain as the finite world at coordinates within the finite-world boundary when using the same seed. The feature of different spawn points in Survival and Creative modes is also inherited. Cave is enabled.

### Sky world

Sky world is a floating-island world type based on the unused Sky dimension logic in Java Edition Beta 1.6 - 1.8. It uses a fixed Sky biome and separate terrain generation rules. Clouds are below the floating island. The sky color is light purple (only when Java Beta Visual is enabled). Cave is enabled. Several changes have been made to ensure playability in Survival mode:

* 4 types of animals can all spawn instead of only chickens. Chickens still have a higher spawn rate than the other three types of animals.

* Day-night cycle is kept in survival mode.

* The lowest block of the floating island is around Y = 18, so in Java Edition, diamonds cannot spawn in Sky. Here, ores generate in the height range where blocks generate, so diamonds can be found.

* To balance the difficulty, mobs only spawn when the light level is low enough and there is at least one block above along the Y axis, which means mobs do not spawn at night in open areas.

![Sky world with Java Beta visuals](docs/beta_sky.png)

![Sky world with original PE visuals](docs/pe_sky.png)

<div align="center">Difference view of Sky world under Java Beta and PE visual</div>

### Alpha World

This world type is based on Java Edition Alpha v1.1.2_01. Each Alpha world uses a single biome, either Alpha or Winter, recreating the appearance of early Java Edition. Trees and grass blocks have a light green color, distinct from later Minecraft versions. Cave generation is enabled. When creating an Alpha world, there is a 25% chance of generating the special Winter variant.

![Alpha](docs/alpha.png)

![Alpha winter](docs/alpha_winter.png)

<div align="center">Normal Alpha world and the special "Winter" Alpha world</div>

### Indev world

The Indev world recreates features from early Minecraft Java Edition Indev-20100223. It has four subtypes: island, floating, flat, and inland. Indev worlds use a 256×256 finite-world format, with terrain generation and the surrounding environment adapted from the original Java Edition Indev. The player spawns in a starting house made of wooden planks and stone. The Indev biome is used here, characterized by generating more sand instead of gravel. Like the Alpha world, it reproduces the light green appearance of trees and grass.

As a hidden feature, there is a 25% chance of generating a world based on Java Edition Infdev 20100227 when creating an Indev world. This variant includes distinctive features such as obsidian walls and brick pyramids.

![Indev](docs/indev.png)

![Infdev](docs/infdev.png)

---

<h2 align="center">Core technical implementation</h2>

- Native WGL-based desktop OpenGL rendering, replacing the earlier PowerVR OpenGL ES emulation path.
- Windows x86, x64 and ARM64 builds, with an experimental ARM32 configuration.
- Keyboard, mouse and touchscreen input handling, including block targeting and interaction improvements.
- Multi-region chunk storage and extended-world generation for Infinite, Sky and Alpha worlds.
- Chunk-boundary rendering, lighting and spawn-handling improvements for extended worlds.
- Original finite-world save format retained for compatibility with classic MCPE worlds.

For historical fixes and version-specific changes, see the [Update log](docs/Update_log.md).

---

<h2 align="center">Building</h2>

Open the corresponding Visual Studio solution:

| Target        | Solution                                       |
| ------------- | ---------------------------------------------- |
| Windows x86   | `handheld/project/x86/MinecraftWin32.sln`      |
| Windows x64   | `handheld/project/x64/MinecraftWin64.sln`      |
| Windows ARM64 | `handheld/project/arm64/MinecraftWinARM64.sln` |
| Windows ARM32 | `handheld/project/arm/MinecraftWinARM.sln`     |

Select the desired architecture and configuration in Visual Studio. Release builds are recommended for normal performance testing. Debug builds are intended for debugging and may run substantially slower.

The required native libraries and runtime files are available in the project’s platform-specific library and game directories. The exact dependency layout is kept with the Visual Studio projects. After compiling the game, you need to copy `MCPE0.6.1Universal\handheld\data` and 4 dependencies in different architecture folders inside `MCPE0.6.1Universal\handheld\lib\bin` to run the game.

Currently, the ARM32 build is able to launch and run on my Windows on ARM device. As WOA do not support VBO for WGL on ARM32, the ARM32 game can only render with OpenGL 1.1, and even with the lowest graphics settings, it only achieves around 10 FPS. Due to these severe performance and rendering issues, ARM32 binaries will not be included in GitHub Releases, although the source code and build configuration will remain available.

As UWP version with ARM32 support is implemented, this unfinished ARM32 win32 build may not be furtherly developed. If your Windows RT device is in Windows 10 desktop ARM32, you can try [my UWP version](https://github.com/CanghaiDragon/Minecraft-PE-0.6.1-UWP). If your RT device is still in Windows 8, you may try [MCPE-0.6.1-WindowsRT](https://github.com/SamuraiArtem/MCPE-0.6.1-WindowsRT) (I am not the author of this WindowsRT repository).

---

<h2 align="center">Keyboard Controls</h2>

| Key / Action | Function                    |
| ------------ | --------------------------- |
| W A S D      | Move                        |
| Space        | Jump                        |
| Left Shift   | Sneak                       |
| Left click   | Mine / Attack               |
| Right click  | Place block / Interact      |
| 1 - 9        | Select hotbar slot          |
| Scroll wheel | Scroll hotbar               |
| E            | Open inventory              |
| Ctrl         | Toggle run (Creative)       |
| F            | Toggle Spectator (Creative) |
| T            | Chat                        |
| Q            | Drop item                   |
| R            | Crafting (Survival)         |
| F1           | Toggle hide HUD             |
| F2           | Screenshot                  |
| F3           | Toggle Debug Screen         |
| F5           | Toggle third-person view    |
| Escape       | Pause / back                |

</div>

---

<h2 align="center">Known limitations</h2>

- Vibrate on Destroy is not implemented on Windows win32.
- Skin changes may require restarting the game.
- ARM32 remains experimental and have performance and rendering compatibility issues.

---

<h2 align="center">Upstream projects and references</h2>

In early 2026, the source code of Minecraft Pocket Edition v0.6.1 was leaked on the Internet. You can find it at [Minecraft PE Source Code](https://archive.org/details/Minecraftpesorucecode). This is the reason why several revisions of MCPE0.6.1 appear on GitHub and other sites. This project is also a revision of the original source code. **None** of the revisions is directly authorized by Mojang.

This project originally forked from [programmer1o1/MinecraftPE-v0.6.1](https://github.com/programmer1o1/MinecraftPE-v0.6.1), also referred as **Project B**. Project B provides the main modernized source base and multi-platform porting work.

Some Java Beta visual ideas and related implementation details were studied from [minecraft-pe-0.6.1-on-all](https://github.com/Minecraft-PE-0-6-1/minecraft-pe-0.6.1-on-all), also referred as **Project A**.

The Sky world and several visual behaviors were implemented with reference to Minecraft Java Edition Beta 1.7.3 source code using Mod Coder Pack 4.3. Alpha world is referenced to Java Edition Alpha 1.1.2_01 using Mod Coder Pack 1.6. The Indev and Infdev world generators are based on references from [RetroMCP-Java](https://github.com/MCPHackers/RetroMCP-Java). These references do not imply official affiliation or authorization by Mojang.

Compatibility for PE 0.8 is referred to the decompiled code repository [MCPE-0.8.1](https://github.com/oldminecraftcommunity/MCPE-0.8.1).

The main work of this project is assisted with the help of Codex.

---

<h2 align="center">Attribution</h2>

This repository is an independent continuation based on leaked Minecraft Pocket Edition 0.6.1 source code and related community projects. Please retain the upstream references when redistributing source code or derivative work.

The project is not affiliated with or endorsed by Mojang Studios or Microsoft.
