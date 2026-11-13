#!/usr/bin/env bash
# Build a Flatpak: mymgtk.flatpak (the default) or ymonkey.flatpak, a single file to install with
#     flatpak install --user mymgtk.flatpak
# Usage: tools/build-flatpak.sh [mymgtk|ymonkey] [--install]
# Needs flatpak-builder and the GNOME 51 SDK:
#     flatpak install --user flathub org.gnome.Platform//51 org.gnome.Sdk//51
# --install also installs it (flatpak run io.github.robcowell.<name>).
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
cd "$here"
name=mymgtk
if [[ "${1:-}" == "mymgtk" || "${1:-}" == "ymonkey" ]]; then
    name="$1"
    shift
fi
app_id="io.github.robcowell.$name"
flatpak-builder --user --force-clean --repo=flatpak-repo flatpak-build "packaging/flatpak/$app_id.yml"
flatpak build-bundle flatpak-repo "$name.flatpak" "$app_id" --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo
echo "Built $here/$name.flatpak"
if [[ "${1:-}" == "--install" ]]; then
    flatpak install --user -y --reinstall "$name.flatpak"
    echo "Installed: flatpak run $app_id, or $name in the app menu"
fi
