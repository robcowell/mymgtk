#!/usr/bin/env bash
# Build the mymgtk Flatpak: mymgtk.flatpak, a single file to install with
#     flatpak install --user mymgtk.flatpak
# Needs flatpak-builder and the GNOME 51 SDK:
#     flatpak install --user flathub org.gnome.Platform//51 org.gnome.Sdk//51
# --install also installs it (flatpak run io.github.robcowell.mymgtk).
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
cd "$here"
app_id="io.github.robcowell.mymgtk"
flatpak-builder --user --force-clean --repo=flatpak-repo flatpak-build "packaging/flatpak/$app_id.yml"
flatpak build-bundle flatpak-repo mymgtk.flatpak "$app_id" --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo
echo "Built $here/mymgtk.flatpak"
if [[ "${1:-}" == "--install" ]]; then
    flatpak install --user -y --reinstall mymgtk.flatpak
    echo "Installed: flatpak run $app_id, or mymgtk in the app menu"
fi
