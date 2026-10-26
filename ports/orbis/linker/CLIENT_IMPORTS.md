# Client import registration inventory

client_probe writes /data/cordial-client-providers.tsv in its emulator profile.
It records the actual successful library registrations from that executable,
plus six existing libdl entries checked against dlsym. It does not register a
second libdl or alter import resolution. Empty optional media libraries add no
symbols. The file is closed before attempting client relocation.

Run the native probe with the private client as usual, then audit its results:

```sh
python3 ports/orbis/tools/audit-client-imports.py \
  --library build/roblox-input/libroblox.so \
  --report build/orbis-loader/emulator-runs/run-z9tjo5uj/results.json \
  --output build/client-import-inventory.json
```

Use the new run's report path after rebuilding. Python 3.11+ and readelf are
required. The audit checks the exact client input hash, completed emulator
cleanup and the guest's inventory count. It reports strong and optional weak
imports separately. Controls with a removed registration and a mismatched
client hash are both rejected. Generated output and client data remain local.

The measured client has 568 strong imports and eight weak imports. The final
probe records 697 distinct symbols across all providers; three strong imports are
not registered: strtold_l, fmal and powl. The six built-in libdl symbols are
included. Exact hashes and optional weak imports are under text_locale.inventory
in verification.json. Native sysinfo still returns ENOSYS; registration does
not mean working system statistics. Text/locale boundaries are in
runtime/TEXT_LOCALE.md.

This is a registration inventory, not proof of symbol versions, dependency
scope, runtime dlsym requests or correct execution. Existing functions may still
have unsupported paths; even an empty missing list would not demonstrate
startup. Native loading still stops at strtold_l before constructors/JNI_OnLoad.
The host diagnostic separately stops at its expected absent libGLESv2 library.
Neither successful diagnostic is a running Roblox client. MCP cannot attach
before relocation, which is why this metadata is captured by the native probe.

The remaining work is grouped with dependencies in [IMPORT_PLAN.md](IMPORT_PLAN.md).
