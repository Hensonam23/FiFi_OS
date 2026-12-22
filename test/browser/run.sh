#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
. "$ROOT/initramfs/root/usr/share/fifi/browser-compat.sh"
expected='youtube.com,*.youtube.com,youtube-nocookie.com,*.youtube-nocookie.com'
test "$(fifi_browser_rfp_exemptions "$TMP")" = "$expected"
printf 'user_pref("privacy.resistFingerprinting.exemptedDomains", "example.org,*.private.test");\n' > "$TMP/prefs.js"
test "$(fifi_browser_rfp_exemptions "$TMP")" = "example.org,*.private.test,$expected"
printf '// "privacy.resistFingerprinting.exemptedDomains" is a comment\n' > "$TMP/user.js"
test "$(fifi_browser_rfp_exemptions "$TMP")" = "example.org,*.private.test,$expected"
printf '  user_pref ( "privacy.resistFingerprinting.exemptedDomains" , "*.custom.test" ) ;\n' > "$TMP/user.js"
merged="$(fifi_browser_rfp_exemptions "$TMP")"
test "$merged" = "*.custom.test,$expected"
printf 'user_pref("privacy.resistFingerprinting.exemptedDomains", "%s");\n' "$merged" > "$TMP/user.js"
test "$(fifi_browser_rfp_exemptions "$TMP")" = "$merged"
! grep -Fq 'user_pref("privacy.resistFingerprinting", false)' "$ROOT/initramfs/root/usr/share/fifi/fifi-run"
! grep -Fq 'disable.*ublock' "$ROOT/initramfs/root/usr/share/fifi/fifi-run"
sh -n "$ROOT/initramfs/root/usr/share/fifi/browser-compat.sh" "$ROOT/initramfs/root/usr/share/fifi/fifi-run"
echo '[browser-test] YouTube compatibility preserves existing domain exceptions and global privacy choices'
