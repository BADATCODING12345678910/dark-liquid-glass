# Dark Liquid Glass tokens

The glass material is drawn by [mods/dark-liquid-glass.wh.cpp](mods/dark-liquid-glass.wh.cpp). The styler themes do not paint a blur brush. They clear the panel fills so that material can show, and they use the same text and chip colors on every surface.

| Token | Value | Use |
| --- | --- | --- |
| Tint | `#8C141414` | Dark tint over the refracted image |
| Refraction | `26` | Pixel shift at the lens edge |
| Lens width | `18` | How far the bend reaches inward |
| Blur | `5` | Softening before refraction |
| Dispersion | `2` | Color separation at the bent edge |
| Corner radius | `18` | Glass and panel corners |
| Rim highlight | `48` | Specular edge, 0 to 100 |
| Taskbar inset | `8` | Gap between the taskbar glass and the screen edge |
| Text | `#F5F5F7` | Primary labels |
| Muted | `#A1A1A6` | Secondary labels |
| Chip | `#28FFFFFF` | Search fields, tabs, Settings cards, Quick Settings tiles |
| Hover | `#1FFFFFFF` | Hover rows |
| Selected | `#33FFFFFF` | Selected Explorer tab |
| Control radius | `12` | Buttons, fields, tabs |

`RequestedTheme=Dark` is set on styled shell roots so these surfaces stay dark. Windows itself should also be in dark mode.

Main panel backgrounds are `Transparent`. A blur brush cannot move pixels, so it is not used as the material.
