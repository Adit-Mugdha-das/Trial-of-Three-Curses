<div align="center">

# 𓂀 The Trial of Three Curses 𓂀

### *An interactive 3D adventure through Egyptian myth, built from scratch in C++ and OpenGL*

<br>

![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![OpenGL 3.3](https://img.shields.io/badge/OpenGL-3.3%20Core-5586A4?style=for-the-badge&logo=opengl&logoColor=white)
![GLSL](https://img.shields.io/badge/GLSL-Shaders-8A2BE2?style=for-the-badge)
![Windows](https://img.shields.io/badge/Platform-Windows-0078D6?style=for-the-badge&logo=windows&logoColor=white)

<br>

<img src="figures/initial_scene.png" width="90%" alt="The chamber of Anubis">

<br>

*Weigh your heart. Outrun Medusa. Wake the garden. Rise with the sun.*

</div>

---

## 📜 Table of Contents

- [The Story](#-the-story)
- [Graphics Showcase](#-graphics-showcase)
- [Hand-Built Models](#-hand-built-models)
- [Controls](#-controls)
- [Build & Run](#-build--run)
- [Project Structure](#-project-structure)
- [By the Numbers](#-by-the-numbers)
- [Credits](#-credits)

---

## 🌙 The Story

> A lone traveller wakes in a forgotten tomb. To leave, they must survive three curses:
> **judgement**, **the gaze**, and **the gate**.

<br>

### Chapter I — The Weighing of the Heart ⚖️

<img src="figures/initial_scene.png" width="100%" alt="Anubis chamber">

The traveller enters the chamber of **Anubis**. In the centre stands a golden scale.
The traveller places their glowing heart on it. If the heart is **balanced**, the journey continues.
If it is **heavy with curses**, the traveller slowly turns to stone.

<br>

### Chapter II — The Djinn of the Lamp 🪔

<img src="figures/trial_djinn.png" width="100%" alt="The Djinn rises from the lamp">

The judgement passes. A dusty lamp opens by itself and a **Djinn made of light** rises from it.
The Djinn reveals a hidden treasure and gives the traveller a small **cyan charm**:
*"Keep this. You will need it."*

<br>

### Chapter III — The Collapse & Medusa's Hunt 🐍

<img src="figures/escape_medusa.png" width="100%" alt="Medusa chases through the collapsing chamber">

The moment the treasure is taken, the tomb **starts to fall apart**. Pillars crack, stones crash down,
and red warning marks flash where they will land.

Then **Medusa** wakes and starts the chase. When her eyes glow, **hide behind a pillar**.
If she sees you for too long, your body turns to stone.

<p align="center">
  <img src="figures/petrification.png" width="80%" alt="Turning to stone">
  <br><sub><i>Caught in the gaze: the world drains of colour as the traveller turns to stone.</i></sub>
</p>

<br>

### Chapter IV — The Constellation Gate 🌀

<img src="figures/sanctuary_gate.png" width="100%" alt="The sanctuary and the ring gate">

At the end of the corridor stands a sealed gate. The Djinn's charm raises a **glowing shield**
that keeps Medusa out, but only for a short time.

The gate has **three stone rings**. Fireflies gather into a small star pattern to show the answer.
Turn the rings to match it and the gate sinks into the floor.

<br>

### Chapter V — The Garden of Lost Souls 🌿

<img src="figures/garden_dawn.png" width="100%" alt="The restored garden at dawn">

Behind the gate lies a **dead garden**: dry grass, bare palms, and **seven stone statues**,
travellers Medusa caught long ago.

The traveller places the treasure on the **Ankh altar**. A golden wave of life spreads out.
Grass turns green, flowers open, the pool fills with light, and each statue cracks open
to free a **glowing soul**. Night slowly turns to **dawn**.

<br>

### Chapter VI — Ascension ☀️

<img src="figures/ascension_boat.png" width="100%" alt="Ra's sun boat above the clouds">

The rising sun reflects off the pool and strikes the traveller's chest.
And the truth comes out: **the traveller was a soul all along.**

They rise above the temple and through the clouds, and join a river of 150 souls
sailing toward **Ra's golden sun boat**, guarded by flying **Ba birds**.

<br>

### Epilogue — Written in the Stars ✨

<img src="figures/final_constellation.png" width="100%" alt="The final constellation">

The sky turns to night. The whole journey appears in the stars: **the scale, the lamp,
the gate rings and Medusa's closed eye**. In the middle, the traveller takes their place
as the bright **heart star**.

<div align="center"><b><i>The End.</i></b></div>

---

## 🎨 Graphics Showcase

Every effect can be switched on and off in-game, so you can see exactly what each one adds.

<table>
  <tr>
    <th width="50%">❌ Off</th>
    <th width="50%">✅ On</th>
  </tr>
  <tr><td colspan="2" align="center"><b>Ray-traced pool reflection</b> <code>Z</code></td></tr>
  <tr>
    <td><img src="figures/raytracing_off.png" alt="Ray tracing off"></td>
    <td><img src="figures/raytracing_on.png" alt="Ray tracing on"></td>
  </tr>
  <tr><td colspan="2" align="center"><b>Shadow mapping (PCF)</b> <code>G</code></td></tr>
  <tr>
    <td><img src="figures/without_shadow.png" alt="Shadows off"></td>
    <td><img src="figures/with_shadow.png" alt="Shadows on"></td>
  </tr>
  <tr><td colspan="2" align="center"><b>Tangent-space normal mapping</b> <code>V</code></td></tr>
  <tr>
    <td><img src="figures/normalmap_off.png" alt="Normal map off"></td>
    <td><img src="figures/normalmap_on.png" alt="Normal map on"></td>
  </tr>
  <tr><td colspan="2" align="center"><b>Petrification post-processing</b> <code>U</code></td></tr>
  <tr>
    <td><img src="figures/post_off.png" alt="Post-processing off"></td>
    <td><img src="figures/post_on.png" alt="Post-processing on"></td>
  </tr>
  <tr><td colspan="2" align="center"><b>Textures</b> <code>Y</code></td></tr>
  <tr>
    <td><img src="figures/without_texture.png" alt="Textures off"></td>
    <td><img src="figures/with_texture.png" alt="Textures on"></td>
  </tr>
</table>

<table>
  <tr>
    <th width="50%">Gouraud (per-vertex) <code>F4</code></th>
    <th width="50%">Blinn–Phong (per-pixel)</th>
  </tr>
  <tr>
    <td><img src="figures/gouraud_shading.png" alt="Gouraud shading"></td>
    <td><img src="figures/blinn_phong_shading.png" alt="Blinn-Phong shading"></td>
  </tr>
  <tr>
    <th>Wireframe <code>T</code></th>
    <th>Surface normals <code>N</code></th>
  </tr>
  <tr>
    <td><img src="figures/wireframe_view.png" alt="Wireframe"></td>
    <td><img src="figures/normal_debug_on.png" alt="Normals debug"></td>
  </tr>
</table>

### ✨ What's inside

| | Technique | Where you see it |
|:-:|---|---|
| 🌳 | **Scene graph & hierarchical transforms** | Scale, lamp lid, sun boat oars, Ba bird wings |
| 💡 | **Blinn–Phong & Gouraud shading** | Directional, point and spot lights; the heart is a moving light |
| 🌑 | **Shadow mapping with PCF** | Pillars, statues, falling debris |
| 🧱 | **Textures + specular + normal maps** | Procedurally generated stone, sand and gold |
| 🔥 | **Instanced billboard particles** | Djinn, fireflies, dust, souls, river of souls |
| 🎞️ | **Post-processing, bloom, SSAO** | Stone-grey gaze effect, vignette, glow |
| 🪞 | **Shader ray tracing** | Pool reflects up to 48 boxes and 40 ellipsoids |
| 👁️ | **Line-of-sight testing** | Medusa's gaze checks several body points, so pillars give partial cover |
| 🎥 | **Four camera modes** | Cinematic, first-person, orbit, free-fly |

---

## 🗿 Hand-Built Models

Every character and prop is built in code from simple shapes. No model files are loaded.

<table>
  <tr>
    <td align="center" width="33%"><img src="figures/obj_traveller.png" alt="Traveller"><br><b>The Traveller</b></td>
    <td align="center" width="33%"><img src="figures/obj_scale.png" alt="Scale"><br><b>Anubis's Scale</b></td>
    <td align="center" width="33%"><img src="figures/obj_lamp.png" alt="Lamp"><br><b>The Djinn Lamp</b></td>
  </tr>
  <tr>
    <td align="center"><img src="figures/obj_medusa.png" alt="Medusa"><br><b>Medusa</b></td>
    <td align="center"><img src="figures/obj_gate.png" alt="Gate"><br><b>Constellation Gate</b></td>
    <td align="center"><img src="figures/obj_boat.png" alt="Sun boat"><br><b>Ra's Sun Boat</b></td>
  </tr>
</table>

---

## 🎮 Controls

### Playing

| Key | Action |
|:-:|---|
| `W` `A` `S` `D` / Arrows | Move the traveller |
| Mouse drag / Scroll | Look around / zoom |
| `TAB` | Switch view: cinematic → first-person → free camera |
| `SPACE` | Start the trial / show the gate clue |
| Arrows *(at the gate)* | Pick a ring and turn it |
| `ENTER` *(at the gate)* | Auto-solve the puzzle |
| `R` | Restart the trial |
| `ESC` | Quit |

### Graphics toggles

| Key | Toggle | | Key | Toggle |
|:-:|---|---|:-:|---|
| `G` | Shadows | | `T` | Wireframe |
| `V` | Normal mapping | | `N` | Show normals |
| `Y` | Textures | | `B` | Back-face culling |
| `U` | Post-processing | | `J` | Particles |
| `Z` | Ray-traced pool | | `H` | HUD |
| `F2` | SSAO | | `F3` | Bloom |
| `F4` | Gouraud shading | | `F5` | Reload shaders |
| `C` | Free camera (`E`/`Q` up/down) | | `L` | Light markers |

---

## 🛠️ Build & Run

**You need:** Windows and [MSYS2](https://www.msys2.org/) with the UCRT64 toolchain.

```bash
# In an MSYS2 UCRT64 shell
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-glfw mingw-w64-ucrt-x86_64-glm
```

Then, from the project folder in **PowerShell**:

```powershell
.\build.ps1 -Run     # build and play
.\build.ps1          # build only
.\build.ps1 -Clean   # delete app.exe
```

> [!IMPORTANT]
> Run the game from the project root. Shaders are loaded by relative path.

> [!NOTE]
> `build.ps1` uses `C:\msys64\ucrt64\bin\g++.exe` on purpose. An older 32-bit `g++` on PATH cannot link the 64-bit GLFW.

---

## 📁 Project Structure

```
Trial of Three Curses/
├── src/
│   ├── main.cpp              # Game loop, input, story timeline
│   ├── Scene.cpp/.h          # Builds every room, prop and character
│   ├── TrialState.*          # Anubis's judgement
│   ├── DjinnForm.*           # Particle Djinn
│   ├── Collapse.* Debris.*   # Falling tomb
│   ├── Pursuer.* Gaze.*      # Medusa's chase and stare
│   ├── GatePuzzle.* Fireflies.*
│   ├── Ascension.*           # Final cinematic
│   ├── ParticleSystem.*      # Instanced particles
│   ├── ShadowMap.* PostProcess.*
│   ├── CameraDirector.*      # Cinematic camera shots
│   └── ProceduralTexture.*   # Generated stone, sand, gold
├── shaders/                  # Phong, depth, particle, HUD, bloom, SSAO, post
├── include/                  # GLAD, KHR, stb
├── figures/                  # Screenshots
└── build.ps1                 # One-command build
```

<p align="center">
  <img src="archi.png" width="85%" alt="Architecture diagram">
  <br><sub><i>How the systems fit together</i></sub>
</p>

---

## 📊 By the Numbers

<div align="center">

| 🏛️ **2** worlds | 👤 **7** stone travellers | 👻 **150** river souls | 🚣 **8** oars |
|:-:|:-:|:-:|:-:|
| 🐦 **5** Ba birds | 🎬 **~44 s** ascension | 🧩 **3** gate rings | 📄 **~18k** lines of C++ & GLSL |

</div>

---

## 🙏 Credits

**Made by Adit Mugdha Das** (Roll 2107118)
Dept. of Computer Science & Engineering, **Khulna University of Engineering & Technology**

*CSE 4102: Computer Graphics and Image Processing Laboratory*

**Supervised by** Md Tajmilur Rahman and Md. Mubtashim Abrar Nihal, Lecturers, Dept. of CSE, KUET

**Built with** [GLFW](https://www.glfw.org/) · [GLAD](https://glad.dav1d.de/) · [GLM](https://github.com/g-truc/glm) · [stb](https://github.com/nothings/stb)

📖 Full write-up: [report.pdf](report.pdf)

<br>

<div align="center">

*𓋹 May your heart be lighter than a feather. 𓋹*

</div>
