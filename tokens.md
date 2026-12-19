# Dark Liquid Glass tokens

Every theme in this pack uses the same dark material. Change a value here, then copy it into the style constants of each YAML file.

| Token | Value | Use |
| --- | --- | --- |
| Glass | `<WindhawkBlur BlurAmount="20" TintColor="#761E1E1E" FallbackColor="#E61E1E1E"/>` | Main panels: taskbar, Start, Search, Notification Center, Quick Settings, toasts, Settings |
| GlassSoft | `<WindhawkBlur BlurAmount="14" TintColor="#59141414" FallbackColor="#CC141414"/>` | Inner chips: search boxes, tabs, address bar, cards |
| GlassHover | `<WindhawkBlur BlurAmount="12" TintColor="#33FFFFFF" FallbackColor="#33FFFFFF"/>` | Hover and selected rows |
| Rim | `<LinearGradientBrush StartPoint="0,0" EndPoint="1,1"><GradientStop Color="#66FFFFFF" Offset="0"/><GradientStop Color="#22FFFFFF" Offset="0.45"/><GradientStop Color="#14FFFFFF" Offset="0.7"/><GradientStop Color="#55FFFFFF" Offset="1"/></LinearGradientBrush>` | Thin light edge on glass panels |
| Text | `#F2F2F2` | Primary labels |
| Muted | `#C8C8C8` | Secondary labels |
| Panel radius | `22` | Large surfaces |
| Control radius | `14` | Buttons, fields, tabs |
| Window tint | `761E1E1E` | Translucent Windows AccentBlurBehind color, ARGB |

`FallbackColor` is used when transparency effects are off or battery saver is on. Keep it dark so text stays readable.

`RequestedTheme=Dark` is set on styled shell roots so these surfaces stay dark even if an app is still in light mode. Windows itself should also be in dark mode.

Apple Liquid Glass uses real-time refraction and lensing. Windhawk can only approximate that with blur, a dark tint, a light rim, and rounded panels.
