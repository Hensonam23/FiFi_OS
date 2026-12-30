# Browser playback validation

## December 30 V1.063 laptop retest

In General, LibreWolf completed 360 seconds of muted local VP9 playback
at 2560x1600 with 10,793 frames, no drops and no stalls. Both panels stayed
hidden at 312 seconds. A separate silent 10:01 YouTube timer ran fullscreen
past the idle timeout while the local AI handled questions. The player
reported `MediaDecoder::PlaybackEnded` and `PLAY_STATE_ENDED`. The compositor
logged no display blanking. This test copied playback preferences and uBlock
Origin 1.78.0 data into a temporary profile without sign-in or browsing data.
The normal-profile failure remains open.

## December 30 fullscreen playback with partial uploads

LibreWolf on the V1.057 laptop completed a six-minute muted 720p30 VP9
run in a temporary profile. The player reported 10,793 frames, zero
dropped frames and zero stalls. At 312 seconds, the internal display was
enabled and the live fullscreen frame had no desktop panels. The update
was downloading in the background. This does not test normal-profile
YouTube or establish hardware video decoding.

## December 30 laptop retest

On the V1.050 boot, LibreWolf completed a six-minute muted 720p30 VP9
test in a separate profile. At 2560x1600 the player reported 10,796
frames, zero drops and zero stalls. The screen stayed on past the previous
five-minute timeout. A separate temporary LibreWolf profile with uBlock
Origin reached the end screen of a ten-minute silent YouTube timer.
The regular browsing profile, longer sessions, pause, minimize and manual
lock still need coverage. These results apply to the shipped V1.050
image, whose compositor carried the older V1.044 version label.

## December 29 muted playback

LibreWolf on the V1.042 laptop played a looping local 720p30 VP9 test clip in
a separate profile. The player reported 10,796 frames in 360 seconds with
zero drops or stalls at a 2560x1600 fullscreen size. The compositor logged
display blanking at 300 seconds of idle time while playback continued.
This isolates a display timeout from a decoder stall.

The new compositor also checks sustained visible frame updates when a client
omits an idle inhibitor. Automated coverage includes windowed and fullscreen
activity, small surfaces, minimization and inactivity. Verify actual idle
behavior after installing the update. Repeat the separate YouTube failure in
the normal profile before calling online playback reliable.

## December 23-25 comparison and desktop fixes

A normal Firefox 162.0.2 profile, with the signed uBlock Origin installed and
automatic next-video playback disabled, completed a silent 10:01 timer. Media
logs recorded `MediaDecoder::PlaybackEnded`. LibreWolf remains the default;
this comparison does not establish the cause of its intermittent failure.
The temporary YouTube WebGL permission also failed a later run and was restored
to its original default without replacing unrelated permissions or site data.

The long test exposed a separate five-minute idle-blanking problem while video
was playing. V1.033 implements the standard Wayland idle-inhibition interface
with mapped/minimized/destroyed surface lifetime checks. Manual locking and an
already blanked screen remain effective. Firefox advertised/bound the interface
on the laptop. A December 25 run requested an inhibitor, completed the entire
10:01 silent timer without input or display blanking, and logged
`MediaDecoder::PlaybackEnded`. The client then destroyed its inhibitor.
Pause/idle and wake-up checks remain required; LibreWolf's intermittent playback
failure remains open.

The same batch fixes misplaced nested panels and an invisible XWayland root
that could take browser input. It removes the universal dark chrome text color
while retaining bundled fonts and window-button glyphs. Firefox Page Info was
readable and responsive in the actual laptop test. Dark LibreWolf dialogs and
repeat full-length playback still need final validation.

## December 22 recurrence

The normal persistent profile failed again at 48 seconds. Its previous targeted
domain exception was already effective: normal screen geometry and the Pacific
time zone were visible to the page. Media logs reproduced playback followed by
shutdown without a fatal decoder error. The earlier successful run below did
not resolve the intermittent failure.

A diagnostic run with blocking disabled only on YouTube completed the 10:34
video. Blocking was then restored, and another run also reached normal
`MediaDecoder::PlaybackEnded`. That comparison does not establish the blocker
as the cause. The installed uBlock version was 1.78.0; its standard built-in
filter lists were refreshed through its dashboard, with automatic updates
enabled. Cookies and site data were retained. Repeat fresh browser launches and
full-length playback with blocking enabled before making a stability claim.
The next fresh launch failed again at 34 seconds, so refreshing filters is not
a reliable fix. Browser-console diagnostics also showed blocked WebGL context
creation; a site-specific permission check remains a diagnostic, not a proven
cause or a reason to enable WebGL globally.

V1.030 fixes the separate fullscreen-panel problem: the dock and top bar no
longer draw or intercept player controls while the foreground window is
fullscreen. This was tested directly on the laptop, including bottom-edge
hover and clicking YouTube's settings menu. It is not a media-decoder fix.

## Earlier compatibility work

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
