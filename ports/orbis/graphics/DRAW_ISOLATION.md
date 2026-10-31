# Leased draw isolation

The native Orbis client has no Cordial MCP endpoint. These experiments use the
existing run-emulator.py / control-client.py capture path. No engine hooks or
compositor input are involved. Isolation changes the owned GL renderer only.

With --client-frame-profile enabled, write `PROGRAM FRAMES` to the private
profile's data/cordial-draw-omit file. The renderer consumes it once and omits
only that program's GPU draw commands. Validation, uploads and resource
ownership still execute. FRAMES must be1..120 and the program must exist.
`0 0` restores immediately. A lease also expires after60seconds or the requested
number of presentations, whichever is first. Profiling disabled means normal
rendering even if a diagnostic program is retained in context state.

cordial-frame-times.log acknowledges DRAW_OMIT transitions and the number of
omitted draws. These intervals are NOT performance benchmarks or fixes.
Two fixed0600 local files, cordial-draw-vertex.glsl and cordial-draw-fragment.glsl,
capture the attached compiled API shader inputs when available, at most256KiB
each. They are replaced for each request and never committed. These are graphics
API inputs, not decompiled engine code. Missing inputs are reported as zero
bytes, never silently replaced by a previous program's source.

## World-sign isolation

The previous run-29ls1ysx GL trace showed program5 frequently drawing small
indexed quads into the main1280x720 world framebuffer, separately from the
program1/2 screen UI. In run-5kc0_omy, private captures isolate-baseline.png,
isolate-omit5.png and isolate-restored.png show: normal striped signs; empty
sign faces with their frames and screen UI retained; then the stripes return.
This identifies program5's contribution; it does not fix text or show that
all rendering using that program is wrong. The avatar was already absent in
the baseline, so this is not attributed to draw omission.

The120-presentation lease automatically restored after15075 omitted draws.
A repeat12-presentation lease restored after1668 omissions. The explicit zero
request was also acknowledged. No navigation/gameplay commands were issued
during the visual isolation itself.

The API interface uses sparse input locations0/2/4, a24-byte interleaved
position/normalized-byte-colour/float-UV layout, and seven mixed-width varying
values. There are both2D,3D and cube sampler declarations. This motivates a
new owned sparse-input/seven-varying spatial fixture rather than copying the
client shader into tests or guessing a texture-pitch change.

Native run-9j9s0sno passed the existing pixel suite, including an explicit
omission pixel check and the disabled-profiling normal-rendering control.
Further fixture results and client teardown are recorded in HANDOFF.md.
Physical PS4 behaviour is not established.

Final native run-hvdd2j36 passes the full prior suite and192 spatial pixel
checks: ordinary UV, packed `.yw` UV, and independently authored sparse0/2/4
inputs with seven mixed-width varyings, each using both ordinary/projective
sampling at130x66 and256x128. The omission and disabled-profiling controls
also pass. guest_pass/cleanup are true; runner-15 occurs after PASS.
86/86 host tests pass. The live client completed600s with exit0, cleanup and
activity/finalizers complete, and no crash/validation markers. A121-frame
omission request was rejected.

These results narrow the investigation to the actual data and the more complex
fragment/sampler path. They do not prove that every use of sparse attributes,
interpolation, texture storage or mixed sampler types is correct. Next capture
the diffuse texture and packed UVs for a selected affected draw, then compare
fragment sampling; do not rerun generic spatial tests as a substitute.
