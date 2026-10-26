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
  --report build/orbis-loader/emulator-runs/run-emr1tlqp/results.json \
  --output build/client-import-inventory.json
```

Use the new run's report path after rebuilding. Python 3.11+ and readelf are
required. The audit checks the exact client input hash, completed emulator
cleanup and the guest's inventory count. It reports strong and optional weak
imports separately. Controls with a removed registration and a mismatched
client hash are both rejected. Generated output and client data remain local.

The measured client has 568 strong imports and eight weak imports. The current
probe records 700 distinct symbols and **zero strong imports without registration**.
The six built-in libdl symbols are included. Exact report paths, hashes and weak
imports are in verification.json under client_constructor_bringup.inventory.
Registration alone is not proof of execution; existing sysinfo/media/file-mapping
paths can still be unsupported.

The real client's dlopen now returns after relocation and constructors, and the
probe finds JNI_OnLoad. Explicit --client-jni-onload is a separate diagnostic:
it enters JNI_OnLoad but stops at a missing NativeGLJavaInterface/class-loader
HardAssert. No Android framework is registered by the probe and missing classes
return null. See runtime/CLIENT_BOOTSTRAP.md for observed CPU/VM obstacles and
limits. Host diagnostics still expect absent libGLESv2. Neither successful native
loading nor symbol registration establishes gameplay or physical-console proof.
MCP is unavailable until the native framework/control surface exists.

The original import work is grouped with dependencies in [IMPORT_PLAN.md](IMPORT_PLAN.md).
