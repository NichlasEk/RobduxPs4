# Updating Roblox and Cordial on PS4

Use the last hardware-tested package stage as the baseline. Preserve its package
and manifest for rollback. From the repository root, fetch upstream and review
the changes, then run the signed client preparation tool.

```sh
git fetch upstream main
git log --oneline HEAD..upstream/main
python3 ports/orbis/prepare-client-update.py --baseline build/texture-cache-073/stage
```

The tool prints a new private candidate directory. Its release.json records the
APK version, engine version, signing certificate, SHA-256 digests and import
delta. Its inputs directory contains the engine and assets from the same APK
and the baseline settings. Pass it as --inputs to package-client.py. Preserve
the baseline package options when comparing builds. Verify all extracted files
with verify-package.py and check the runtime log for the embedded engine version.

## 2026-11-22 integration

Merged upstream 521f3274 (Cordial 0.34.2) on integration/cordial-0342 and
fast-forwarded local main. Roblox 2.748.1527 has 18 new imports relative to
2.742.1059. Four are weak linker section boundaries. Leave those to the loader.
The Orbis runtime supplies its own Android, codec, descriptor and binary128
math providers. Build and exercise those adapters before deploying.

Package 0.75 uses Roblox Android 2.748.1527 (engine 2.748.0.1527).
The APK SHA-256 is 6674ca356ed366c3b30f03112c859422e22cb436c850a48a04b6598f35fad786.
The tested package was built from the local development tree, including
existing local runtime and profiling changes. Keep this exact PKG for comparison.

- Robdux-Client-Update-0.75.pkg SHA-256 is fd9120db3a4b2f428586c3e37f55ed28fde23d2547e341cc297c06d912ced6b2.
- Package extraction verified 640 files. shadPS4 showed its first frame after
  23.175 seconds and reached 493 presentations during the smoke test.
- FTP readback verified the package at /data/pkg/Robdux-Client-Update-0.75.pkg.
- Physical installation and game testing are pending. Revisit a game that
  previously showed gray characters followed by error 304 and record whether
  textures finish loading and the session stays connected.
