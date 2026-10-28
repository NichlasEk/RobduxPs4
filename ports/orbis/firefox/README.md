# Firefox verifier for the shad diagnostic

Run from the Cordial checkout:

```sh
npm install --prefix build/firefox-tools --no-audit --no-fund web-ext@10.8.0
ports/orbis/play-web.sh
```

The runner starts a disposable Firefox profile with a temporary extension,
waits for native-messaging readiness, then opens shad for the existing
five-minute diagnostic. Sign in manually in shad. Roblox's `openWindow` request
opens the verifier in Firefox. Follow that page normally; the extension relays
its Android hybrid messages through the native host to the client's exported
`WebViewProtocol.signalJavascriptCallback`. Closing the tab reports
`WebView.handleWindowClose`; an engine close removes its owned tab without
reporting a second user close.

This is an emulator transport, not a PS4 browser implementation or a completed
login solution. The real-user run `run-dx1xzqlz` opened the verifier and delivered
four messages back to the client, but the page remained at 100% and Roblox
reported `Load generic challenge failed` after approximately 60 seconds.
Authentication is NOT verified. No CAPTCHA is solved or approval fabricated.
The next retry records only bridge module/function names, bounded protocol feature
names and failed Roblox HTTP status/hostname pairs to distinguish a missing
platform response from failed page loading.

The Firefox adapter now implements the narrow `CaptchaShown`/`CaptchaSuccess`
page callback contract already present in `cordial-shell/src/webview_captcha.rs`.
It answers only a page-originated event with a bounded callback ID, after the
native host confirms mailbox delivery. Other commands receive no fabricated
reply, and only the engine closes the tab automatically. Mailbox delivery does
not prove that the engine acted on the message. A real headless Firefox fixture
checks the complete return path; a fresh manual Roblox attempt is still needed.

When the local engine log reports `Load generic challenge failed`, the Firefox
status page now explains the failed verification and explicitly leaves credential
validity unknown. The incremental reader exports only that fixed marker, never
log contents. An engine close also clears the misleading waiting message.

The previously generic APIs 401 was identified in the diagnostic browser cache
as `/rotating-client-service/v1/prelude/latest`, code 9002, "Authentication token
is missing". Its causal role remains unverified. That route now has its own
label and reports only whether Authorization/Cookie/X-CSRF-Token headers were
observed, never their values. Feature names use the same bounded identifier
filter as module/function; callback IDs and navigation data remain excluded.

Network failures are aggregated by host/status/route so repeated metrics errors
do not erase a distinct login-related failure. Private status also records native
dispatch start/return and elapsed milliseconds, without message contents. This
separates delivery from time spent inside the client callback. The verifier asks
Firefox to maximize its window; compositor behavior needs manual confirmation.

Failed verifier API responses (401/403 only, owned tab, selected API routes) now
report numeric error codes and a small allowlist of static message classifications.
Firefox's [response stream filter](https://developer.mozilla.org/en-US/docs/Mozilla/Add-ons/WebExtensions/API/webRequest/filterResponseData)
forwards all bytes unchanged; only up to 64 KiB is held temporarily, with a ten-second
time bound. No response body is logged. This covers errors that are not cached.
The real browser fixture verifies a no-store POST 403 is unchanged at the page
while only its numeric code reaches the diagnostic status.

Error-code extraction accepts `errors[].code`, root `code`/`errorCode`, and
`error.code`/`error.errorCode`. Unknown replies report only types of known
error/challenge fields. The status page shows observed HTTP and numeric error
codes without claiming credentials were rejected.

For isolated GUI tests, run (requires Xvfb):

```sh
env -u WAYLAND_DISPLAY MOZ_ENABLE_WAYLAND=0 xvfb-run -a -s '-screen 0 1280x900x24 -nolisten tcp' python3 ports/orbis/firefox/test_firefox.py --headed --response-shape flat
```

Repeat with `array`, `nested`, or `challenge`. These loopback fixtures exercise
our adapter with synthetic responses; they never sign in or solve a CAPTCHA.

## Boundaries

- The daily Firefox profile is untouched. `web-ext run` creates its temporary
  profile. A native-host registration is installed at
  `~/.mozilla/native-messaging-hosts/org.eutherworks.robdux_web.json`; it grants
  access only to `robdux-verifier@eutherworks.local` and contains no credentials.
- The controlled top-level tab and its current HTTPS Roblox origin are checked
  for every page message. Other tabs, frames, origins, malformed JSON and large
  messages are rejected. The extension neither reads cookies nor fills passwords.
- The host and guest exchange bounded records under the run's
  `profile/shadPS4/data/cordial-web` directory (0700; records 0600). URLs and
  message bodies remain local and are removed after delivery. They are never
  logged or committed. Diagnostics report counters, protocol names, timings and header-presence booleans only.
- The native bridge installs window subscriptions and an availability request
  handler before initializing `WebViewProtocol`, matching the reference bridge.
  Availability reflects the diagnostic browser-ready handshake, not authentication. The current APK declaration confirms the zero-argument
  native signature; shad startup is verified, but login completion is not.
- The vocabulary comes from this client's exported getters. Connection objects
  and callback roots live for the diagnostic process lifetime. Polling/delivery
  happen on the Activity thread; guest callbacks enqueue under a mutex.
- Only the verifier tab gets the Android Hybrid app tokens, appended to
  Firefox's actual User-Agent (not the Linux WebKit browser identity). The client version is
  read from its own local engine log filename; the engine HTTP identity stays
  unchanged. The protocol and identity shape follow Cordial's existing
  `webview.rs` and ADR-063.
- `--client-webbridge` enables the native mailbox. `--firefox-webbridge` also
  launches the host/browser. Both are opt-in; `play-web.sh` selects both.
- The PS4 system WebBrowserDialog needs separate work. shad's current Open
  function is a stub, not a usable browser.

## Verification

```sh
python3 ports/orbis/firefox/test_host.py
node ports/orbis/firefox/test_extension.cjs
node ports/orbis/firefox/test_content.cjs
node ports/orbis/firefox/test_response.cjs
python3 ports/orbis/firefox/test_firefox.py
ctest --test-dir build/orbis-loader-host --output-on-failure
```

80 host tests pass, including native JNI subscription/connection/callback
fixtures and mailbox dispatch/rejection. The JS test rejects wrong tabs,
frames, origins and invalid JSON. The real headless Firefox fixture passes
repeatedly: document-start Android bridge and UA -> native messaging host ->
private mailbox. It serves dummy content on loopback port 18764, with a
separate fixture-only extension copy; production does not permit localhost.
The fixture also emits an engine-close command; it does not prove successful
Roblox authentication. `run-o2hfd2o4` completes a ten-second native client run
with both engine subscriptions connected. Linux Cordial MCP cannot attach to
standalone Orbis probes, hence the native runner and these host fixtures.

Mozilla references:
[temporary extension execution](https://extensionworkshop.com/documentation/develop/web-ext-command-reference/),
[native messaging](https://developer.mozilla.org/en-US/docs/Mozilla/Add-ons/WebExtensions/Native_messaging),
[sharing page objects](https://developer.mozilla.org/en-US/docs/Mozilla/Add-ons/WebExtensions/Sharing_objects_with_page_scripts).
