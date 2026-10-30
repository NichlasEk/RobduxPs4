# Joined-game program inventory and frame budget

## Evidence

The opt-in Linux Cordial identity comparison passes the former 524 stopping
point. First joined Zoo Tycoon run-yx_k58rj aborted at glAttachShader. Error
505 at glCreateProgram's slot-exhaustion line precedes error 501 attaching to
program zero: all 128 metadata slots were occupied, not a failed GPU allocation.

Program metadata now grows from 32 to at most 4096 slots. Names and Vulkan
handles survive growth. Link-destination imports cannot grow the table while
holding a slot pointer. Existing GPU lifetime rules remain: delete retains
linked resources until context teardown, where both resources and table are
released. This is bounded capacity growth, not general early pipeline reclamation.

Native run-h9v4jmeo passes 512-program inventory growth with retained attached
shader state. Run-0l0jkmlh additionally grows around a linked executable and
verifies the subsequent texture-gradient GPU readbacks. Both integer_vertex_probe
runs pass with Vulkan validation enabled.

Real run-miowsuqm joins Zoo Tycoon again, links program names 129 through 134,
and supplies a fresh captured in-experience image (build/program-joined.png):
HUD, menus and some 3D geometry are visible. Large black regions remain.
Later it aborts at draw with the explicit texture/uniform frame budget diagnostic:
288 snapshots, 58,027,342 payload bytes, 33,685,504 upload allocation bytes,
28 upload pages, 73,286,700 CPU texture bytes, 21,362,752 target bytes.
This is not stable/playable gameplay proof.

The next bounded change raises the frame payload/upload reservation ceiling
from 64 to 128 MiB and page inventory from 64 to 128; allocations stay lazy and
real allocation failures still propagate. Native regression run-gxwbyg5u passes.
Real run-0v5he9zb joins at 88.725 seconds, captures partial geometry and a
responsive Roblox player-list menu (build/budget-joined.png, budget-menu.png),
then aborts at 174.457 seconds with OutOfMemoryGraphics at glClearBufferfv.
The earlier allocation-budget diagnostic does not occur; zero VUID messages
were observed. Thus the join-to-crash interval was about 86 seconds, not a
successful five-minute gameplay test. The later clear failure is unresolved.

## Remaining graphics gaps

The real client reports unsupported declarations, builtins and sampler2D
location 8. Sampler count is 8 and named UBO bindings start at 10, so increasing
samplers alone would collide with UBOs. Any sampler expansion must update the
translator, reflection, descriptor layout and tests together. Do not mask shader
failures or claim missing objects are rendered.
