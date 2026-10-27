# Bounded sampler objects

PS4GL now exports the ten GLES3 sampler-object entry points: generation,
deletion, binding, identity, scalar/vector integer/float parameter setters and
integer/float parameter queries. There are 128 objects and eight texture units.
`GL_SAMPLER_BINDING` queries the active unit. A generated object exists immediately;
deleting one unbinds it from every unit. Object zero restores texture-owned state.
Capacity failures leave the caller's output names untouched.

Supported parameters are min/mag filtering and S/T/R wrapping (repeat or clamp
to edge). Defaults follow the GLES sampler API: nearest-mipmap-linear minification,
linear magnification and repeat wrapping. The backend applies overrides to **2D**
textures only; a draw using a nonzero sampler with cube/1D/rectangle sampling
returns `GL_INVALID_OPERATION`. Unsupported LOD, comparison and wrap modes return
errors. Wrap R is stored/queryable and has no effect on 2D sampling.

The implementation follows the Khronos GLES3 reference definitions, including
`GL_INVALID_OPERATION` for an unknown sampler in bind/parameter/query calls:
- https://github.com/KhronosGroup/OpenGL-Refpages/blob/main/es3.0/glBindSampler.xml
- https://github.com/KhronosGroup/OpenGL-Refpages/blob/main/es3.0/glSamplerParameter.xml
- https://github.com/KhronosGroup/OpenGL-Refpages/blob/main/es3.0/glGetSamplerParameter.xml

## Native path

A draw copies the texture descriptor and overlays sampler settings, then uses the
existing native texture/sampler snapshot uploader. Texture object state is not
mutated. Snapshot keys include filtering and wrapping, allowing two units to use
the same texture with different settings. Deletion/name reuse cannot change
already recorded draws. Feedback is checked against the original texture pointer,
before creating the effective copy. Render-target CPU synchronization consults
the effective minification filter too.

Mip filtering keeps the existing bounded mip-chain rules; missing chains are
rejected. This does not implement general GLES texture completeness or all GLES
texture formats. Cross-frame cache retention still uses texture-owned settings,
so overridden settings may require fresh uploads in later frames. This is a
performance limitation, not a claim of an optimized sampler cache.

## Verification

The standalone `integer_vertex_probe` samples one red/green texture on two units
with different samplers. Six GPU readbacks exercise repeat/clamp, swapped units,
parameter mutation, deletion **before readback**, restoration of texture defaults,
and nearest versus linear magnification. Expected RG values are (255,255), (0,0),
(0,255), (255,255), (255,0), and approximately (128,255). Removing both overrides
is the control: the same coordinates return the texture's own repeat/nearest
result. The fixture also checks default/query state, bad names/units/parameters,
capacity exhaustion without partial output, incomplete mip rejection and feedback
rejection with a bound sampler. Exact run evidence is in `verification.json`.

The Cordial MCP cannot attach to this standalone Orbis GPU fixture, so the bounded
emulator runner and synchronized guest readback are used. These are synthetic
shadPS4 pixels, not Roblox rendering or physical-console evidence. No version
string was raised; the real client's GLES3 capability gate remains unresolved.
