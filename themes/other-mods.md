# Settings for the mods that are not styler themes

These mods do not take the YAML files in this folder. Set them in each mod's Settings tab.

## Dark Liquid Glass

Source: [mods/dark-liquid-glass.wh.cpp](../mods/dark-liquid-glass.wh.cpp)

In Windhawk, choose Create a new mod, replace the editor contents with that file, and compile it. Leave the default settings unless you want a stronger lens or a darker tint.

This mod draws the glass. The styler themes only clear panel fills and set text, hover, and inner chips.

## Dark mode context menus

Mod id: `dark-menus`

- When do you want context menus in dark mode: Always

The glass sits behind the menu. Dark menus keep the menu text readable on that glass.

## Left out

- Translucent Windows is not used. Its material is a blur, and this pack draws its own refraction.
- Win32 Modernizer is not included. It restyles classic controls and can overlap the stylers.
- Aero Explorer Menus is not included. File Explorer Styler already owns XAML diagnostics in `explorer.exe`.
- Taskbar height and icon size is not included. It conflicts with the floating glass taskbar.
