# Native client session persistence

The user requested persistent sign-in across shad runs. Copying appData alone
cannot do this: Android expects Java to persist the native cookie jar and account
identity. The existing Linux implementation in native/cookies.cpp and
crates/cordial-runtime/src/{cookies,identity}.rs documents the measured JNI
contract and boot ordering. This adapter follows that contract for Orbis.

SessionBoundary registers the real NativeGLJavaInterface data-model notification
and NativeUserJavaInterface mirrors. Login/account-switch notifications retain
identity JSON privately; logout/unauthorised logout clear identity and cookie
snapshots on the next controlling-thread tick. Cookie natives are resolved from
the unmodified client exports. Restore occurs after AppBridge preparation and
before StartAppParams; the latter and NativeUserJavaInterface use the same saved
identity. Identity is discarded when no session cookie accompanies it. No signed-in
success is inferred from a cookie or identity: server authentication still decides.

Getter data is Netscape records separated by semicolon-space. Setter data is a
Cookie header. Conversion is bounded and rejects malformed input. Restore reads
back through the getter and checks each restored pair: a void setter returning
is not proof of restoration. A missing pair fails the explicit boundary.

The controlling thread snapshots every two seconds, avoiding reentrant jar calls
on HTTP callbacks. Writes use a temporary file, fsync and rename; unchanged files
are not rewritten. A crash before the next tick may lose recent changes. This is
per-file atomic replacement, not a transactional whole-jar checkpoint. Identity
is decoded/validated on the host before the next launch; its account fields are
length-delimited and bounded before being used by the native mirrors.

play-input.sh/play-web.sh default to
$XDG_STATE_HOME/robdux-ps4/session (or ~/.local/state/robdux-ps4/session).
The runner exposes only that directory at /data/cordial-session for the guest.
The host directory is0700, files0600, and the emulator inherits umask077; this
was checked on actual files after native writes. A nonblocking exclusive lock
prevents concurrent test clients sharing the store. Contents are not encrypted.
The directory is outside the checkout by default. Never commit, print or upload
its contents, raw cookie dumps or client cores. Logging reports counts/status
only. Browser cookies are not imported.

Explicit runner use: --client-session-dir PATH with --probe client_probe and
--client-activity. Omit the option for an isolated nonpersistent control. Sign
out in the client to clear the stored session. If a malformed identity is
rejected, stop and inspect metadata rather than printing its contents.

Validation:84 host tests pass, including session JNI conversion/restore/login
capture/logout and host identity parsing, privacy, exclusive locking and symlink
rejection. The focused JNI test also rejects a setter that returns but retains
nothing. Empty-store native startup run-ppe2jmn_ passes. A harmless test-cookie
is restored and read back in run-dp96md31, then survives another actual client
restart in run-54ii8h03 (four domain jars restored); both runs pass. These are
not authentication tests. A real Quick Sign-in must still be captured once,
then verified by restarting and observing authenticated Home without a prompt.
The standalone Orbis client has no Cordial MCP endpoint, so existing native
runner and exported platform JNI methods are used.
