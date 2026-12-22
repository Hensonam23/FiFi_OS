# Temporary site compatibility for Mozilla bug 2101361. Keep global RFP and
# content blocking as chosen by the user; exempt only YouTube's own domains.
fifi_browser_rfp_exemptions() {
    _fifi_rfp_existing=""
    for _fifi_rfp_file in "$1/prefs.js" "$1/user.js"; do
        [ -f "$_fifi_rfp_file" ] || continue
        _fifi_rfp_line=$(sed -nE '/^[[:space:]]*user_pref[[:space:]]*\([[:space:]]*"privacy\.resistFingerprinting\.exemptedDomains"[[:space:]]*,[[:space:]]*".*"[[:space:]]*\)[[:space:]]*;[[:space:]]*$/p' "$_fifi_rfp_file" | tail -n 1)
        if [ -n "$_fifi_rfp_line" ]; then
            _fifi_rfp_existing=$(printf '%s\n' "$_fifi_rfp_line" | sed -nE 's/^[^,]*,[[:space:]]*"(.*)"[[:space:]]*\)[[:space:]]*;[[:space:]]*$/\1/p')
        fi
    done
    for _fifi_rfp_domain in youtube.com '*.youtube.com' youtube-nocookie.com '*.youtube-nocookie.com'; do
        if ! printf '%s\n' "$_fifi_rfp_existing" | tr ',' '\n' | grep -Fx "$_fifi_rfp_domain" >/dev/null; then
            _fifi_rfp_existing="${_fifi_rfp_existing:+$_fifi_rfp_existing,}$_fifi_rfp_domain"
        fi
    done
    printf '%s' "$_fifi_rfp_existing"
}
