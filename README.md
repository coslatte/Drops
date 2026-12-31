# Drops

[**v0.1.0-alpha.1**](https://github.com/coslatte/Drops/releases/tag/v0.1.0-alpha.1) · A desktop storage explorer built with [Blood](https://github.com/anomalyco/blood) 0.0.26 for Arch Linux and Windows x64.

[![Drops on Arch Linux showing storage usage, file browsing, item details, renaming, Trash and cache cleanup in four themes](docs/preview.png)](docs/screenshots/README.md)

[Compare all 32 screenshots](docs/screenshots/README.md) · Eight views in the native Blood theme and three Omarchy themes, captured on Arch Linux with sample files.

This is an early alpha. The release builds have not undergone functional testing. Review the full path before changing files. Keep backups and use a standard user account.

## Installation

Download the asset for your platform from [GitHub Releases](https://github.com/coslatte/Drops/releases). Compare the download with [`SHA256SUMS.txt`](https://github.com/coslatte/Drops/releases/download/v0.1.0-alpha.1/SHA256SUMS.txt).

### Arch Linux x86_64

Download the [Arch Linux package](https://github.com/coslatte/Drops/releases/download/v0.1.0-alpha.1/drops-storage-explorer-0.1.0_alpha.1-1-x86_64.pkg.tar.zst). Install a Vulkan driver for your GPU, then run the following from the download directory.

```sh
sudo pacman -U ./drops-storage-explorer-0.1.0_alpha.1-1-x86_64.pkg.tar.zst
drops
```

The package includes wgpu-native, a desktop entry and the required package dependencies. Drops supports Wayland and X11. The **Blood** theme is the default. Select **Appearance → Omarchy** to follow the active desktop palette during the session. Drops only reads the current colors and falls back to Blood when they are unavailable.

### Windows 10 or 11 x64

Windows support is experimental and requires Direct3D 12. Extract the Windows ZIP into a user-writable folder and launch `Drops.exe`. No system-wide installation is required. The alpha is unsigned.

## Usage

- **Overview** shows capacity, usage and available space. Choose **Scan folder** to inspect a volume or **Working folder** to inspect the launch directory.
- **Browse** opens a directory. **Up** returns to its parent. Search filters the current folder. **Stop scan** keeps partial results and **Refresh** starts a new scan.
- **Details** shows the path, date and sizes. Use **Open**, **Rename** or the desktop trash action. Names cannot overwrite existing files. Recycling an item may leave its blocks allocated.
- **User cache** on Linux opens the current user's XDG cache directory, normally `~/.cache`. **Temporary files** on Windows opens the current user's local AppData Temp folder, which can contain work in progress. Close the associated application first.
- **Clear…** permanently removes one selected item and its contents after confirmation. It bypasses Trash or the Recycle Bin. This action requires a completed scan with no reported errors and is limited to direct children of the designated cache or temporary folder. An interrupted cleanup can leave some contents deleted.

## Scope and limitations

Logical size and allocated blocks can differ. Folder percentages refer to the measured contents of the open directory. Drops counts hard-linked files once per scan. Permissions, shared blocks, quotas and snapshots may affect totals and recoverable space.

Linux uses `statx` and `statvfs`. Windows uses Unicode Win32 APIs, lists fixed, removable and RAM drives with letters, and skips reparse points such as junctions. Scans, renames and cleanup handle Windows paths beyond 260 characters, but **Open** and the Recycle Bin do not. Network shares are outside this alpha's scope. Deep or inaccessible entries can produce partial results. Scans yield between batches. Disk operations can still block the window.

## Build from source

Clone the repository with Git. The manifest and lock file pin the compiler and UI dependencies. Both builds download dependencies and compile the application without launching it.

### Arch Linux

Install the build tools, graphical dependencies and Blood.

```sh
sudo pacman -S --needed base-devel clang git python curl wayland libxkbcommon libxcb harfbuzz fontconfig freetype2 vulkan-icd-loader glib2 xdg-utils
sh install.sh --version 0.0.26
export PATH="$HOME/.blood/bin:$PATH"
python3 scripts/build-arch.py
(cd packaging && makepkg -f)
```

The build stages verified Blood packages and the pinned wgpu-native headers in a temporary directory. The runnable tree is in `dist/arch` and the pacman package is generated in `packaging`.

### Windows

Install Git, PowerShell 7.3+, LLVM with Clang and lld-link, and Visual Studio 2022 Build Tools with **Desktop development with C++** and a Windows 10 or 11 SDK. Use an x64 developer shell. See [Blood's Windows guide](https://github.com/anomalyco/blood/blob/v0.0.26/docs/windows-bootstrap.md).

```powershell
git clone -c core.autocrlf=false https://github.com/coslatte/Drops.git
Set-Location Drops
pwsh -File scripts/build-windows.ps1 -DownloadCompiler
```

The script downloads the pinned Windows toolchain, verifies its SHA-256 digest, compiles `dist/windows/Drops.exe` and packages `dist/Drops-windows-x86_64.zip`. Omit `-DownloadCompiler` when Blood 0.0.26 is already on PATH. The manual GitHub Actions workflow runs the same build for an alpha tag and uploads the ZIP to its matching draft release.

Third-party notices are included under `licenses/`.

## Screenshots

After building on Arch Linux, run `scripts/screenshots.sh` to refresh the gallery and README preview. See the [capture requirements and options](docs/screenshots/README.md#regenerate-the-gallery).
