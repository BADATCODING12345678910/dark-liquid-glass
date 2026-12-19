# Settings for the mods that are not styler themes

These mods do not take the YAML files in this folder. Set them in each mod's Settings tab.

## Translucent Windows

Mod id: `translucent-windows`

- Windows theme custom rendering: on
- New system colors: off
- Windows theme accent colorizer: off
- Background effects: Blur (AccentBlurBehind)
- AccentBlurBehind color blend: `761E1E1E`
- Flyout effects: on

Add a process rule with background effects set to Default for programs that draw badly with blur:

- `chrome.exe`
- `msedge.exe`
- `firefox.exe`
- `brave.exe`
- `Discord.exe`
- `Slack.exe`
- `Code.exe`
- `Cursor.exe`
- `Teams.exe`
- `Spotify.exe`
- `ApplicationFrameHost.exe` is not excluded by default. If a Store app becomes unreadable, add its process name.

Transparency effects must be on, and energy saver must be off. This mod does not glass most WinUI, Qt, Electron, or Chromium windows.

## Dark mode context menus

Mod id: `dark-menus`

- When do you want context menus in dark mode: Always

## Left out

- Win32 Modernizer is not included. It restyles classic controls across many programs and can overlap the stylers.
- Aero Explorer Menus is not included. File Explorer Styler already owns XAML diagnostics in `explorer.exe`.
- Taskbar height and icon size is not included. It conflicts with a floating glass taskbar.
