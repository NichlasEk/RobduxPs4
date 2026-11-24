# Guarded GL dispatch

The PS4 frame pipeline can retain recording resources after a presentation.
An immediately following GLES call may mutate or delete those resources. The
full diagnostic dispatch avoided that race by calling
`diagnostic_pending_guard()` before non-sync API entry points, but it also
enabled high-volume disk traces and periodic framebuffer readback.

`client-gl-guarded-dispatch` keeps the ownership guard without opening the GL
diagnostic log. Shader compile and link use their lightweight loading-progress
wrappers, so production mode does not scan shader objects or write failure
captures after every successful compile. Integer shader-dialect compatibility
remains independently controlled by `client-gl-integer-compatibility`.

Evidence boundary:

- physical 0.56: visible output with the full diagnostic dispatch;
- physical 0.57 through 0.60: black at zero client presentations after the
  diagnostic dispatch was removed;
- physical 0.60 cache-off control: still black;
- byte-exact 0.56 rollback: visible output restored;
- guarded 0.61: PS4 build and 627-file package extraction verified; after the
  workstation reboot it reached Vulkan initialisation but remained black at
  zero client presentations for 120 seconds in shadPS4. It was not installed
  on the console. Restoring ownership guards alone did not fix startup.

The post-reboot NVIDIA kernel/userspace versions both report 620.73.04 and
Vulkan enumerates the RTX 4090. In the same Wayland emulator configuration,
exact 0.56 reached the signed-out menu after 15.113 seconds and advanced to
232 client presentations. These are startup observations, not gameplay rates.

The old diagnostic switch also changed `glGetString` version strings and
`glGetIntegerv` major/minor values. Integer shader compatibility alone does
not preserve those answers: the underlying renderer reports an experimental
subset. Removing tracing therefore changed the client's graphics setup path.
`client-gl-version-diagnostic` now selects those existing query overrides
independently of tracing. It remains explicitly a diagnostic replay, not a
claim of GLES3 conformance; default raw renderer answers are unchanged.

Exact 0.62 adds that replay to the guarded candidate. Its 628-file extraction
passed, and the isolated shadPS4 run reached its first client presentation at
18.393 seconds and advanced to 255. The displayed sign-in view was inspected;
GL/Vulkan trace files were absent. Input differed between the visible runs,
so this is not a pixel-equivalence or speed comparison. The runs use a 13 GiB
memory cgroup and fresh profiles. Evidence is under ignored
`build/{guarded-061,control-056,version-062}-postreboot/`.

Physical 0.62 validation is a separate gate. Keep exact 0.56 as rollback.
