# Roblox files outside the package

The development client can load a locally staged Roblox bundle from `/data`.
This is a startup selector, not an automatic updater. The prepared 0.01 PKG
predates this change and retains its original contents and hash.

Write one identifier, optionally followed by a newline, to
`/data/robdux-active-client`. Identifiers contain 1–64 ASCII letters, digits,
hyphens or underscores. The client selects `/data/robdux/clients/<identifier>`
once, before loading the engine. That directory must contain:

- `libroblox.so` and `assets.apk` from the same locally verified Android build;
- extracted `assets/`, including `assets/content` and `assets/ssl/cacert.pem`;
- `client-settings.json` and `native-flag-names.txt`;
- `client-cordial-identity-diagnostic`, with the matching engine version and
  diagnostic memory parameter used by this port.

The selector checks required files are nonempty regular files and the content
directory exists. It does **not** authenticate, hash-check, or establish that
these files belong together. Use only locally verified inputs. Do not point it
at a download directory or overwrite an active bundle. Stage a new directory,
then replace the selector between launches. An invalid selector or incomplete
bundle stops startup; it never silently mixes in packaged files. Removing the
selector selects `/app0` on the next launch. Sessions remain separate.

For the isolated emulator runner, add `--client-external-data` to the existing
Activity command, with settings and engine identity. It moves the client files
out of the staged `/app0`, writes the selector in the isolated profile and
records hashes of external files in `results.json`. This does not modify an
installed package or the source APK. PS4 filesystem and execution behaviour
remain untested on hardware.

## Update architecture still to implement

Keep a small PS4 launcher/package, versioned Roblox bundles, and private user
state separate. Before network updates can activate a bundle, port or reuse
the existing `cordial-update` APK signature verification, extraction checks
and store transaction logic. Verify the selected x86-64 library's Orbis page
layout and required interfaces, and bind assets, version and hashes in one
manifest. Retain the last working directory for explicit rollback; never
replace libraries while the process uses them. A new client can still need
new platform APIs even when its download verifies successfully.

The existing desktop provider supports a mirror protocol and verifies the
Roblox APK signature independently of that mirror. A configurable URL is not
a replacement for that provider or verification. The desktop source currently
does not implement a direct Roblox-hosted Android APK feed; the public
[Roblox Android download page](https://www.roblox.com/download?platform=android)
is not itself a version manifest for this loader. Network acquisition is not
implemented in the Orbis client.

Cordial's native PS4 compatibility and graphics code is currently linked into
the executable. Upstream Linux Cordial binaries cannot be substituted for it.
A separately updateable core would need a PS4 build, a deliberately versioned
launcher/core ABI and verified loading on hardware. That work is not present.
Until then, changes to that code require a new PKG. Data-only changes can use
the external bundle after validating compatibility with the installed core.
