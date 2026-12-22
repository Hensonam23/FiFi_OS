# Browser playback validation

Tested December 21, 2026 on the Lenovo Legion, LibreWolf 162.0.1, build
20261215173225. The failing YouTube player reset after about 44 seconds with
“Something went wrong. Refresh or try again later.” Media logs showed ordinary
playback followed by cancellation, without a kernel GPU reset or OOM kill.

[Mozilla bug 2101361](https://bugzilla.mozilla.org/show_bug.cgi?id=2101361)
tracks the matching 40–55-second failure with fingerprint resistance enabled.
FiFi temporarily exempts only youtube.com, its subdomains, and the
YouTube-nocookie embedded-player domains from that setting. Existing domain
exceptions are merged; global fingerprint resistance and content blockers keep
the user's settings. This exception exposes normal browser characteristics on
those sites and should be removed once an upstream fix is shipped and tested.

The image also includes standard zoneinfo data and uses America/Los_Angeles,
matching the previous Pacific desktop clock with an IANA zone both libc and
browser ICU understand. App launches outside the desktop inherit the same
default through /etc/timezone.

A normal browser window in an isolated copy of the existing profile played
past 6:20, rather than stopping at 44 seconds. This test used real mouse input
and media logs, with no browser automation session. A separate launch then
retested the existing persistent profile without deleting cookies or site data.
Automated WebDriver playback tests still failed at 44 seconds even with the
compatibility changes, so those results were not used to validate normal use.

Regression tests cover preserving and merging existing exceptions, whitespace,
comment handling, repeated launches, and retaining global privacy choices.
GPU rendering remains on the existing LibreWolf software fallback pending
compatible client GPU-buffer import. Browser playback stability is separate
from hardware video decode and game performance.
