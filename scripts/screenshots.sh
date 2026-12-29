#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
out="$root/docs"
binary="$root/dist/arch/bin/drops"
themes=/usr/share/omarchy/themes
preview_only=false
usage() {
    cat <<'HELP'
Usage: scripts/screenshots.sh [options]
  --binary FILE    Drops executable (default: dist/arch/bin/drops)
  --themes DIR     Omarchy themes directory (default: /usr/share/omarchy/themes)
  --output DIR     Destination for screenshots/ and preview.png (default: docs)
  --preview-only   Compose the preview from existing screenshots in the destination
  -h, --help       Show this help
HELP
}
while (($#)); do
    case "$1" in
        --binary) binary=$(realpath "${2:?Missing executable}"); shift 2 ;;
        --themes) themes=$(realpath "${2:?Missing themes directory}"); shift 2 ;;
        --output) out=$(realpath -m "${2:?Missing output directory}"); shift 2 ;;
        --preview-only) preview_only=true; shift ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
done

fail() { echo "Drops screenshots: $*" >&2; exit 1; }
tools=(chromium identify)
if ! $preview_only; then
    tools+=(Xvfb xvfb-run xauth xdotool import fallocate)
    [[ -x "$binary" ]] || fail "Build Drops with python3 scripts/build-arch.py or pass --binary FILE."
fi
for tool in "${tools[@]}"; do
    command -v "$tool" >/dev/null || fail "Missing command: $tool"
done

palettes=(blood tokyo-night catppuccin-latte everforest)
views=(overview explorer details rename trash cache clear compact)
work=$(mktemp -d /tmp/drops-preview-XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work/screenshots"
for style in "${palettes[@]}"; do
    mkdir "$work/screenshots/$style"
    if $preview_only; then
        for view in "${views[@]}"; do
            cp "$out/screenshots/$style/$view.png" "$work/screenshots/$style/"
        done
    elif [[ "$style" != blood ]]; then
        palette="$themes/$style/colors.toml"
        [[ -r "$palette" ]] || fail "Missing palette: $palette"
        cp "$palette" "$work/$style.toml"
    fi
done

if ! $preview_only; then
    # Send input only to a private X server. The app sees disposable working and cache folders.
    xvfb-run -a -s '-screen 0 1200x840x24 -nolisten tcp' bash -s -- "$work" "$binary" "${palettes[@]}" <<'CAPTURE'
set -euo pipefail
export HOME=$1
binary=$2
shift 2
unset WAYLAND_DISPLAY WAYLAND_SOCKET
export MAGICK_THREAD_LIMIT=1
if [[ -z ${VK_DRIVER_FILES:-} && -f /usr/lib/chromium/vk_swiftshader_icd.json ]]; then
    export VK_DRIVER_FILES=/usr/lib/chromium/vk_swiftshader_icd.json
fi
export XDG_STATE_HOME=$HOME/.local/state XDG_CACHE_HOME=$HOME/.cache XDG_CONFIG_HOME=$HOME/.config
theme=$XDG_STATE_HOME/omarchy/current/theme
mkdir -p "$HOME/Projects" "$XDG_CACHE_HOME" "$theme"
cd "$HOME/Projects"
sample(){
 mkdir -p "$1"
 fallocate -l "$2"M "$1/sample"
 touch -d "2026-11-$3 14:30" "$1"
}
sample 'Motion studies' 58 21
sample Photography 37 17
fallocate -l 25M Portfolio.pdf
sample 'Sound library' 16 07
sample Illustrations 9 22
sample Typography 5 11
fallocate -l 600K 'Contact sheet.png'
(cd "$XDG_CACHE_HOME"; sample Chromium 47 28; sample Thumbnails 27 22; sample Blender 19 06; sample Inkscape 13 12; sample Fontconfig 6 15; sample Icons 3 14; sample 'Shader cache' 1 25)

"$binary" &
app=$!
trap 'kill "$app" 2>/dev/null || true; wait "$app" 2>/dev/null || true' EXIT
win=$(timeout 30 xdotool search --sync --onlyvisible --limit 1 --name '^Drops$') || {
    echo "Drops did not open a window within 30 seconds." >&2
    exit 1
}
sleep 2
click() {
    xdotool mousemove --window "$win" "$1" "$2" click 1 mousemove 1190 822
    sleep 1
}
shot() {
    echo "Capturing $style/$1"
    import -silent -window "$win" -strip "$folder/$1.png"
}
resize() {
    xdotool windowsize "$win" "$1" 800
    sleep 2
}

# Coordinates refer to the 1160 x 800 desktop layout. Never confirm a mutation.
for style in "$@"; do
    folder="$HOME/screenshots/$style"
    if [[ "$style" != blood ]]; then
        cp "$HOME/$style.toml" "$theme/colors.toml"
        click 158 754
        sleep 2
    fi
    click 88 157; shot overview
    click 94 205; shot explorer
    click 1070 285; shot details
    click 472 288; shot rename
    click 94 205
    click 1070 285
    click 337 353; shot trash
    click 90 261; shot cache
    click 1096 315; shot clear
    click 94 205
    resize 711; shot compact
    resize 1160
done
CAPTURE
fi

# Validate all inputs before replacing any published file.
for style in "${palettes[@]}"; do
    for view in "${views[@]}"; do
        size=1160x800
        [[ "$view" != compact ]] || size=711x800
        file="$work/screenshots/$style/$view.png"
        [[ $(identify -format '%wx%h' "$file") == "$size" ]] || fail "Unexpected dimensions: $style/$view"
    done
done
cp "$root/scripts/preview.html" "$work/"
chromium --headless --disable-gpu --disable-background-networking --no-first-run \
    --no-default-browser-check --disable-dev-shm-usage --user-data-dir="$work/browser" \
    --window-size=1976,1988 --hide-scrollbars --screenshot="$work/preview.png" "file://$work/preview.html"
[[ $(identify -format '%wx%h' "$work/preview.png") == 1976x1988 ]] || fail "Preview generation failed"

mkdir -p "$out"
if ! $preview_only; then
    for style in "${palettes[@]}"; do
        mkdir -p "$out/screenshots/$style"
        cp "$work/screenshots/$style/"*.png "$out/screenshots/$style/"
    done
fi
cp "$work/preview.png" "$out/preview.png"
echo "Saved $out/preview.png"
