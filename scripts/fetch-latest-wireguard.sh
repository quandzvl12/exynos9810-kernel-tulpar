#!/bin/bash
set -e
USER_AGENT="WireGuard-AndroidROMBuild/0.3 ($(uname -a))"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

patch_exynos9810_wireguard()
{
	# Kbuild.include invokes this script through $(shell ...).
	# Silence successful checks; Python errors remain visible on stderr.
	python3 "$SCRIPT_DIR/patch-wireguard-exynos9810.py" >/dev/null
}


exec 9>.wireguard-fetch-lock
flock 9

if [[ -f net/wireguard/Kconfig && $(( $(date +%s) - $(stat -c %Y "net/wireguard/.check" 2>/dev/null || echo 0) )) -le 86400 ]]; then
	patch_exynos9810_wireguard
	exit 0
fi

while read -r distro package version _; do
	if [[ $distro == upstream && $package == linuxcompat ]]; then
		VERSION="$version"
		break
	fi
done < <(curl -A "$USER_AGENT" -LSs --connect-timeout 15 https://build.wireguard.com/distros.txt || true)

VERSION="${VERSION:-1.0.20220627}"

if [[ -f net/wireguard/Kconfig && -f net/wireguard/version.h && $(< net/wireguard/version.h) == *$VERSION* ]]; then
	touch net/wireguard/.check
	patch_exynos9810_wireguard
	exit 0
fi

rm -rf net/wireguard
mkdir -p net/wireguard
curl -A "$USER_AGENT" -LsS --connect-timeout 30 "https://github.com/WireGuard/wireguard-linux-compat/archive/refs/tags/v$VERSION.tar.gz" | tar -C "net/wireguard" -xzf - --strip-components=2 "wireguard-linux-compat-$VERSION/src"
sed -i 's/tristate/bool/;s/default m/default y/;' net/wireguard/Kconfig
touch net/wireguard/.check
patch_exynos9810_wireguard
