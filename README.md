# Dark Liquid Glass

A Windhawk pack that restyles the Windows 11 shell into a dark macOS-like liquid glass look. The glass is a real lens: each panel captures what is behind it, blurs it, and bends it along the edge. The styler themes are original and share one set of colors. They clear panel fills so that lens can show through.

This pack is applied on a Windows 11 PC. The Windows 11 stylers do not run on Windows 10 or Windows Server builds that use the older shell.

## What it covers

- Taskbar, tray flyouts, Alt+Tab, task view, volume, and snap popups
- Start menu and Search
- Notification Center, calendar, Quick Settings, and toasts
- File Explorer, including its menus
- Settings
- Notepad and other classic windows you add to the mod
- Dark Win32 menus

Windhawk cannot restyle every control in every app. Third-party apps, the lock screen, and sign-in stay as Windows draws them. Shared values are in [tokens.md](tokens.md).

## Requirements

- Windows 11 build 22000 or later
- Dark mode for apps and the system
- Transparency effects on, and energy saver off
- Windhawk 1.7.3 from [windhawk.net](https://windhawk.net/) or `winget install -e --id RamenSoftware.Windhawk`

Run the check script from this folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\install.ps1
```

The script reports the Windows build, dark mode, transparency, and energy saver, then prints the apply order. It does not install mods or change settings. On build 26100 or later it suggests `themes\start-redesigned.yaml`. On older Windows 11 builds it suggests `themes\start-classic.yaml`. If Start does not change, use the other file.

Stable Windhawk 1.7.3 has no command-line tool. Apply the themes in the Windhawk window.

## Mods

Install these from Windhawk, and compile the local glass mod:

| Mod | Theme or source |
| --- | --- |
| Dark Liquid Glass | [mods/dark-liquid-glass.wh.cpp](mods/dark-liquid-glass.wh.cpp) |
| Windows 11 Taskbar Styler | [themes/taskbar.yaml](themes/taskbar.yaml) |
| Windows 11 Start Menu Styler | [themes/start-classic.yaml](themes/start-classic.yaml) or [themes/start-redesigned.yaml](themes/start-redesigned.yaml) |
| Windows 11 Notification Center Styler | [themes/notification-center.yaml](themes/notification-center.yaml) |
| Windows 11 File Explorer Styler | [themes/file-explorer.yaml](themes/file-explorer.yaml) |
| Windows 11 Settings Styler | [themes/settings.yaml](themes/settings.yaml) |
| Dark mode context menus | [themes/other-mods.md](themes/other-mods.md) |

Start Menu Styler also styles Search. The Search WebView styles are inside both Start files.

Do not install Taskbar height and icon size with this pack. Do not install Aero Explorer Menus with File Explorer Styler. Both mods use XAML diagnostics in `explorer.exe`, and only one consumer can run at a time. Translucent Windows is left out because its material is a blur. Win32 Modernizer is left out so it does not overlap the stylers.

## Apply

1. Run `install.ps1` and fix any failed check.
2. Install Windhawk.
3. In Windhawk, create a new mod, paste [mods/dark-liquid-glass.wh.cpp](mods/dark-liquid-glass.wh.cpp), compile it, and enable it.
4. Install the styler mods listed above.
5. Open each styler, set Theme to None, open textual mode, paste the matching YAML file, and save.
6. For File Explorer Styler, confirm the textual settings include `backgroundTranslucentEffect: none`.
7. Set Dark mode context menus as described in [themes/other-mods.md](themes/other-mods.md).
8. Restart Explorer from Task Manager. Reopen Start, Search, Notification Center, Quick Settings, File Explorer, and Settings.

## Check these surfaces

- Taskbar is a floating dark glass bar, and the clock and tray labels stay readable
- Moving a window behind the taskbar bends along the glass edge
- Start still shows pinned apps, recommendations, and the app list
- Search results sit on the same glass
- Notification Center, calendar, Quick Settings, and a toast use the same material
- File Explorer tabs, address bar, search, and a right-click menu
- Settings sidebar, cards, and search
- Notepad shows the same glass
- A Win32 menu, such as a Notepad menu bar dropdown, is dark

Screenshots and screen recordings hide the glass and the windows it covers. Judge the look on the screen itself.

If a classic program becomes unreadable, exclude its process from Dark Liquid Glass.

## Remove

Disable or uninstall the mods in Windhawk, then restart Explorer. Windhawk styles are not permanent system file changes.

## Target references

These guides document the control names the themes use:

- [Windows 11 taskbar styling guide](https://github.com/ramensoftware/windows-11-taskbar-styling-guide)
- [Windows 11 Start menu styling guide](https://github.com/ramensoftware/windows-11-start-menu-styling-guide)
- [Windows 11 notification center styling guide](https://github.com/ramensoftware/windows-11-notification-center-styling-guide)
- [Windows 11 File Explorer styling guide](https://github.com/ramensoftware/windows-11-file-explorer-styling-guide)
- [Windows 11 Settings styling guide](https://github.com/ramensoftware/windows-11-settings-styling-guide)

## Limits

- Windows 11 only.
- Start and taskbar targets can change after a Windows feature update.
- A styler target that no longer matches is skipped. The rest of the theme still applies.
- The File Explorer file list is a classic control. If that list stays opaque, the chrome around it still shows the glass.
- Glass and the windows it covers are excluded from screenshots while the mod is enabled.
