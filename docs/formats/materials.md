# Materials (`.pmd`)

Plain-text material definitions, one per file, stored under `mats\` inside
`mesh.dat`, `carmesh.dat` and every `cars/<car>.dat` (10,034 files).

The game looks a material up by name in its material library and, on a
miss, reads `<name>.pmd` and builds the material from it, requesting its
textures by name from the texture library.

## Syntax

One `Key = Value` pair per line, CRLF line endings. Values are numbers,
space-separated colour triples (0–255), or paths. Example
(`mats\tyre_vs2_rim.pmd`):

```
Material Program = Coloured Spec ABlend
Colour = 153 153 153
Specular Colour = 255 255 255
Specular Highlight = 0.000000
Shininess = 25.500000
Texture = X:\data\textures\tyre_vs2_rim.ptd
```

Texture paths point at the developers' machine (`X:\data\textures\...ptd`);
the shipped textures are `<name>.ddt`. **Open:** confirm how the game turns
one into the other (presumably it keeps the base name only).

## `Material Program`

Selects the shader. Every value seen in `mesh.dat`, most common first:

`Standard Opaque`, `Coloured Spec Opaque`, `Coloured Spec ABlend`,
`Standard Alpha Test`, `Car Body`, `Building Opaque`, `Standard Alpha Blend`,
`Specular Opaque`, `Unlit Opaque`, `Tarmac`, `Unlit ABlend`, `Glass`,
`Shiny Opaque`, `Constant Colour`, `Vert-Col Alpha Blend`, `Car Glass`,
`Tree-Standard`, `SpecMap Opaque`, `Chrome`, `Tree-Sprite`, `Building`,
`Unlit Sign Scroll`, `AmbientLit`, `Vert-Col Alpha Test`, `Sprite (Unlit)`,
`Unlit ATest`, `Vertex Coloured`, `Sea`, `Sprite (Lit)`, `Grass`,
`Anim Alpha-Add`, `Line Vert-Col ABlend`, `Unlit Sign Anim`, `Water`,
`Fade To Const Colour`, `Vertex Coloured Unlit`.

**Open:** map each program to its effect in `effects.dat`; see
[effects.md](effects.md).

## Car programs

Two programs work differently from the rest (observed in the files and
confirmed visually in the viewer, not yet in the game's code):

**`Car Body`** (the paintable body):

```
Material Program = Car Body
Car Colour = 255 216 0
Metallic Colour = 255 216 0
Pearlescent Colour = 0 0 0
Metallic Shininess = 35.000000
Metallic = TRUE
Side Fresnel = 0.307692
Z-Bias = 0.200000
Paint Work = X:\data\cars\350z\textures\350Z_BODY.ptd
Scratch & Reflect = X:\data\cars\350z\textures\NISSAN_350Z_SCRATCHED.ptd
```

`Car Colour` is the default paint (the 350Z's is Juiced's yellow); a paint
from the palette in `cardefs.txt` replaces it ([car-defs.md](car-defs.md)).
The `Paint Work` texture is black in RGB and carries the panel lines and
shading in its **alpha**: the colour is `lerp(paint, texture.rgb,
texture.alpha)`. **Open:** metallic, pearlescent, fresnel and the
`Scratch & Reflect` texture.

**`Car Glass`**: `Colour` (black for the 350Z), `Front Fresnel`,
`Side Fresnel`, `Base Opacity`, `Start Fade` / `End Fade` (distances), a
`Texture` (the body texture; its alpha darkens the glass) and a `Scratch`
texture. Its shader is decoded in [effects.md](effects.md): dark, mostly
opaque glass whose look comes from an environment reflection. The viewer
implements colour and fresnel opacity. **Open:** reflections, scratches,
fade.

`Z-Bias` (0–0.9; 0.4 on decals) pulls a surface towards the camera so decals
win over the body they lie on. `Single-sided = FALSE` means double-sided.

## Keys

Keys seen in `mesh.dat`, with how many files use them:

| Key | Files | Value |
|---|---|---|
| `Material Program` | 1,697 | program name (above) |
| `Texture` | 705 | texture path |
| `Double-sided` | 582 | flag (**Open:** value form) |
| `Opaque Texture` | 525 | texture path |
| `Shininess` | 518 | float |
| `Specular Colour` | 512 | R G B |
| `Specular Highlight` | 481 | float |
| `Colour` | 449 | R G B |
| `Side Fresnel`, `Front Fresnel` | 291 | float |
| `Additive` | 162 | flag |
| `Alpha Test Texture` | 157 | texture path |
| `Z-Bias` | 147 | number |
| `Car Colour`, `Paint Work` | 129, 128 | car paint settings |
| `Metallic`, `Metallic Shininess`, `Metallic Colour` | ~127 | car paint settings |
| `Scratch & Reflect` | 125 | car paint settings |
| `Alpha Texture` | 107 | texture path |
| `Night-Light` | 94 | flag or texture |
| `Pearlescent Colour`, `Pearlescent Shininess` | 87 | car paint settings |
| `Disable Fog` | 80 | flag |
| `Z-Write` | 74 | flag |
| `Light-Tile-X`, `Light-Tile-Y` | 71 | numbers |
| `Base Texture` | 39 | texture path |
| `Single-sided` | 29 | flag |
| `Diffuse 2x Min` | 22 | number |

**Open:** exact parsing rules (whitespace, unknown keys, defaults), as the
game applies them when it builds a material.
