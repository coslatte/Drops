# Drops 0.1.0 Alpha 1

Drops scans local storage, shows allocated and logical sizes and helps you find large folders. This first alpha includes an English interface, the Blood color palette, an optional live Omarchy palette on Linux and experimental Windows x64 support.

## Downloads

- **Arch Linux x86_64** — Download `drops-storage-explorer-0.1.0_alpha.1-1-x86_64.pkg.tar.zst` and install it with `sudo pacman -U ./drops-storage-explorer-0.1.0_alpha.1-1-x86_64.pkg.tar.zst`. Launch `drops` from a graphical session with a Vulkan driver.
- **Windows 10/11 x64** — Extract `Drops-0.1.0-alpha.1-windows-x86_64.zip` and open `Drops.exe`. Requires Direct3D 12. This build is unsigned.

The SHA-256 digests for both downloads are in `SHA256SUMS.txt`. See the [installation and usage guide](https://github.com/coslatte/Drops/blob/v0.1.0-alpha.1/README.md) for source builds and limitations.

## Alpha limitations

These packages were compiled without running the application or test suites. Back up important files. Clearing a selected cache or temporary item permanently deletes it and its contents. Close the relevant app and check the full path first. Partial results are possible on restricted folders, nested mounts and long paths. Windows skips reparse points and does not scan network shares.
