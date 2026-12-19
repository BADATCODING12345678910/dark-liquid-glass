# Dark Liquid Glass

A Windhawk mod that restyles the Windows 11 shell into a dark macOS-like liquid glass look. The glass is a real lens: each panel captures what is behind it, blurs it, and bends it along the edge. The same mod also clears the panel fills and sets the dark text and chip colors so that lens can show through.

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

The script reports the Windows build, dark mode, transparency, and energy saver, then prints the apply order. It does not install the mod or change settings.

Stable Windhawk 1.7.3 has no command-line tool. Compile the mod in the Windhawk window.

## Install

Compile and enable [mods/dark-liquid-glass.wh.cpp](mods/dark-liquid-glass.wh.cpp). That one mod draws the glass, clears the shell fills, and darkens Win32 menus.

If Windows 11 Taskbar Styler, Start Menu Styler, Notification Center Styler, File Explorer Styler, Settings Styler, or Dark mode context menus are already installed, disable them. Only one XAML diagnostics consumer can run in `explorer.exe`.

Do not install Taskbar height and icon size with this pack. Do not install Aero Explorer Menus with this pack. Both conflict with the glass shell.

## Apply

1. Run `install.ps1` and fix any failed check.
2. Install Windhawk.
3. In Windhawk, create a new mod, paste [mods/dark-liquid-glass.wh.cpp](mods/dark-liquid-glass.wh.cpp), compile it, and enable it. Do not open that file from disk in the Windhawk editor; Windhawk only uses its own compile flags for a new or installed mod.
4. Restart Explorer from Task Manager. Reopen Start, Search, Notification Center, Quick Settings, File Explorer, and Settings.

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

## License

This project is open source under the [MIT License](LICENSE).
