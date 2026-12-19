# Notes for mods that are no longer required

Dark Liquid Glass now draws the glass, clears the shell fills, and darkens Win32 menus. Compile and enable [mods/dark-liquid-glass.wh.cpp](../mods/dark-liquid-glass.wh.cpp).

The YAML files in this folder document the colors and targets the mod applies. They do not need to be pasted into other Windhawk mods.

## Left out

- Translucent Windows is not used. Its material is a blur, and this pack draws its own refraction.
- Win32 Modernizer is not included. It restyles classic controls and can overlap the glass shell.
- Aero Explorer Menus is not included. Only one XAML diagnostics consumer can run in `explorer.exe`.
- Taskbar height and icon size is not included. It conflicts with the floating glass taskbar.
- The Windows 11 styler mods and Dark mode context menus are not required. Disable them if they are already installed.
