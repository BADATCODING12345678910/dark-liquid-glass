# Dark Liquid Glass

A Windhawk theme pack that restyles Windows 11 shell and common system UI into a dark, macOS-inspired glass look. It keeps the Windows layout and dark mode.

This pack is applied on a Windows 11 PC. The Windows 11 stylers do not run on Windows 10 or Windows Server builds that use the older shell.

## What it covers

- Taskbar, tray flyouts, Alt+Tab, task view, volume, and snap popups
- Start menu and Search
- Notification Center, calendar, Quick Settings, and toasts
- File Explorer, including its menus
- Settings
- Window chrome for classic windows that can take a blur backdrop
- Dark Win32 menus

Windhawk cannot restyle every control in every app. Third-party apps, the lock screen, and sign-in stay as Windows draws them. Apple's real-time refraction cannot be reproduced. The pack uses blur, a dark tint, a light rim, and rounded panels. Shared values are in [tokens.md](tokens.md).

## Requirements

- Windows 11 build 22000 or later. Build 22621 or later is recommended for window blur.
- Dark mode for apps and the system
- Transparency effects on, and energy saver off
- Windhawk 1.7.3 from [windhawk.net](https://windhawk.net/) or `winget install -e --id RamenSoftware.Windhawk`

Run the check script from this folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\install.ps1
```

The script reports the Windows build, dark mode, and transparency, then prints the apply order. It does not install mods or change settings. On build 26100 or later it suggests `themes\start-redesigned.yaml`. On older Windows 11 builds it suggests `themes\start-classic.yaml`. If Start does not change, use the other file.

Stable Windhawk 1.7.3 has no command-line tool. Apply the themes in the Windhawk window. If Windhawk 2.0 is already installed, `windhawk-cli` can install mods, but the YAML files are still pasted in the mod settings.

## Mods

Install these from Windhawk:

| Mod | Theme file |
| --- | --- |
| Windows 11 Taskbar Styler | [themes/taskbar.yaml](themes/taskbar.yaml) |
| Windows 11 Start Menu Styler | [themes/start-classic.yaml](themes/start-classic.yaml) or [themes/start-redesigned.yaml](themes/start-redesigned.yaml) |
| Windows 11 Notification Center Styler | [themes/notification-center.yaml](themes/notification-center.yaml) |
| Windows 11 File Explorer Styler | [themes/file-explorer.yaml](themes/file-explorer.yaml) |
| Windows 11 Settings Styler | [themes/settings.yaml](themes/settings.yaml) |
| Translucent Windows | [themes/other-mods.md](themes/other-mods.md) |
| Dark mode context menus | [themes/other-mods.md](themes/other-mods.md) |

Start Menu Styler also styles Search. The Search WebView styles are inside both Start files.

Do not install Taskbar height and icon size with this pack. Do not install Aero Explorer Menus with File Explorer Styler. Both mods use XAML diagnostics in `explorer.exe`, and only one consumer can run at a time. Win32 Modernizer is left out so it does not overlap the stylers.

## Apply

1. Run `install.ps1` and fix any failed check.
2. Install Windhawk, then install the mods listed above.
3. Open each styler, set Theme to None, open textual mode, paste the matching YAML file, and save.
4. For File Explorer Styler, confirm Translucent background effect is Blur (AccentBlurBehind). The YAML sets this when textual mode accepts it. If the window stays opaque, set it in the Settings tab.
5. Set Translucent Windows and Dark mode context menus as described in [themes/other-mods.md](themes/other-mods.md).
6. Restart Explorer from Task Manager. Reopen Start, Search, Notification Center, Quick Settings, File Explorer, and Settings.

## Check these surfaces

- Taskbar is a dark glass bar, and the clock and tray labels stay readable
- Start still shows pinned apps, recommendations, and the app list
- Search results sit on the same dark glass
- Notification Center, calendar, Quick Settings, and a toast use the same material
- File Explorer tabs, address bar, search, and a right-click menu
- Settings sidebar, cards, and search
- A classic window such as Notepad or Control Panel has a dark blur backdrop
- A Win32 menu, such as a Notepad menu bar dropdown, is dark

If a program becomes unreadable, add it as a Translucent Windows process rule with background effects set to Default.

## Remove

Disable or uninstall the mods in Windhawk, then restart Explorer. Windhawk styles are not permanent system file changes.

## Credits

These community themes were starting points. They were retuned to the shared dark tokens in this pack.

- OS26 Liquid Glass taskbar and File Explorer themes, and OS26 Tahoe Glass, by [WasiXGamer](https://github.com/wasixgamer)
- TranslucentStartMenu by [Undisputed00x](https://github.com/Undisputed00x)
- LiquidGlass Start menu theme by [MohsinHasanPc](https://github.com/mohsinhasanpc)
- Translucent Seamless Settings theme by [ArvindSaini978](https://github.com/ArvindSaini978)
- WindowGlass Settings theme by Nathaniel4JC

Styler guides:

- [Windows 11 taskbar styling guide](https://github.com/ramensoftware/windows-11-taskbar-styling-guide)
- [Windows 11 Start menu styling guide](https://github.com/ramensoftware/windows-11-start-menu-styling-guide)
- [Windows 11 notification center styling guide](https://github.com/ramensoftware/windows-11-notification-center-styling-guide)
- [Windows 11 File Explorer styling guide](https://github.com/ramensoftware/windows-11-file-explorer-styling-guide)
- [Windows 11 Settings styling guide](https://github.com/ramensoftware/windows-11-settings-styling-guide)

## Limits

- Windows 11 only.
- Start and taskbar targets can change after a Windows feature update.
- Translucent Windows does not glass most WinUI, Qt, Electron, or Chromium windows.
- A styler target that no longer matches is skipped. The rest of the theme still applies.
