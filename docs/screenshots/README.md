# Drops screenshots

[Back to Drops](../../README.md) · [Open the full preview](../preview.png)

Captured from the [Arch Linux alpha](https://github.com/coslatte/Drops/releases/tag/v0.1.0-alpha.1) with temporary sample files. Select a screenshot to see it at full resolution.

**Blood** is built into Drops. **Tokyo Night**, **Catppuccin Latte** and **Everforest** use the same views with different Omarchy palettes. Choose **Appearance → Omarchy** to follow the active desktop theme.

| View | Blood | Tokyo Night | Catppuccin Latte | Everforest |
| --- | --- | --- | --- | --- |
| **Storage overview** | [![Storage overview in Blood](blood/overview.png)](blood/overview.png) | [![Storage overview in Tokyo Night](tokyo-night/overview.png)](tokyo-night/overview.png) | [![Storage overview in Catppuccin Latte](catppuccin-latte/overview.png)](catppuccin-latte/overview.png) | [![Storage overview in Everforest](everforest/overview.png)](everforest/overview.png) |
| **File explorer** | [![File explorer in Blood](blood/explorer.png)](blood/explorer.png) | [![File explorer in Tokyo Night](tokyo-night/explorer.png)](tokyo-night/explorer.png) | [![File explorer in Catppuccin Latte](catppuccin-latte/explorer.png)](catppuccin-latte/explorer.png) | [![File explorer in Everforest](everforest/explorer.png)](everforest/explorer.png) |
| **Compact layout** | [![Compact layout in Blood](blood/compact.png)](blood/compact.png) | [![Compact layout in Tokyo Night](tokyo-night/compact.png)](tokyo-night/compact.png) | [![Compact layout in Catppuccin Latte](catppuccin-latte/compact.png)](catppuccin-latte/compact.png) | [![Compact layout in Everforest](everforest/compact.png)](everforest/compact.png) |
| **Item details** | [![Item details in Blood](blood/details.png)](blood/details.png) | [![Item details in Tokyo Night](tokyo-night/details.png)](tokyo-night/details.png) | [![Item details in Catppuccin Latte](catppuccin-latte/details.png)](catppuccin-latte/details.png) | [![Item details in Everforest](everforest/details.png)](everforest/details.png) |
| **Rename** | [![Rename in Blood](blood/rename.png)](blood/rename.png) | [![Rename in Tokyo Night](tokyo-night/rename.png)](tokyo-night/rename.png) | [![Rename in Catppuccin Latte](catppuccin-latte/rename.png)](catppuccin-latte/rename.png) | [![Rename in Everforest](everforest/rename.png)](everforest/rename.png) |
| **Move to Trash** | [![Move to Trash in Blood](blood/trash.png)](blood/trash.png) | [![Move to Trash in Tokyo Night](tokyo-night/trash.png)](tokyo-night/trash.png) | [![Move to Trash in Catppuccin Latte](catppuccin-latte/trash.png)](catppuccin-latte/trash.png) | [![Move to Trash in Everforest](everforest/trash.png)](everforest/trash.png) |
| **User cache** | [![User cache in Blood](blood/cache.png)](blood/cache.png) | [![User cache in Tokyo Night](tokyo-night/cache.png)](tokyo-night/cache.png) | [![User cache in Catppuccin Latte](catppuccin-latte/cache.png)](catppuccin-latte/cache.png) | [![User cache in Everforest](everforest/cache.png)](everforest/cache.png) |
| **Clear cache** | [![Clear cache in Blood](blood/clear.png)](blood/clear.png) | [![Clear cache in Tokyo Night](tokyo-night/clear.png)](tokyo-night/clear.png) | [![Clear cache in Catppuccin Latte](catppuccin-latte/clear.png)](catppuccin-latte/clear.png) | [![Clear cache in Everforest](everforest/clear.png)](everforest/clear.png) |

## Regenerate the gallery

Run these commands from the repository root on Arch Linux after [building Drops](../../README.md). Allow about 300 MiB of free space in `/tmp` for the samples and additional space for Chromium and the images.

```sh
sudo pacman -S --needed xorg-server-xvfb xorg-xauth xdotool imagemagick chromium noto-fonts util-linux
scripts/screenshots.sh
```

The script opens `dist/arch/bin/drops` on a private Xvfb display with a temporary home, sample projects and a disposable cache. It reads `colors.toml` from the `tokyo-night`, `catppuccin-latte` and `everforest` folders under `/usr/share/omarchy/themes`. Your desktop theme stays unchanged.

The script checks the dimensions of all 32 screenshots and renders the [HTML template](../../scripts/preview.html) with Chromium before copying images into `docs/screenshots/` and `docs/preview.png`.

- Use `scripts/screenshots.sh --output .local/gallery` to review a separate copy.
- Use `scripts/screenshots.sh --preview-only` to rebuild just the mosaic from the existing PNGs. This requires Chromium, Noto Sans and ImageMagick.
- Use `--binary FILE` or `--themes DIR` to override the executable or palette directory.

Review the images before publishing. Disk usage can reflect the host system. If controls move, update the click coordinates in [screenshots.sh](../../scripts/screenshots.sh) for the 1160 × 800 window.
