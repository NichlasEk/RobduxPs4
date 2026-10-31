#!/usr/bin/env python3
"""Offline RenderDoc UV/sampling experiment; run with qrenderdoc --python.

The standalone Orbis guest has no MCP endpoint. This reads an existing capture,
never attaches to the client, and replaces only replay resources. Inputs:
ROBDUX_CAPTURE, ROBDUX_EVENT, ROBDUX_OUTPUT (private directory under build/).
Optional ROBDUX_IMAGE_INDEX and ROBDUX_SAMPLER_INDEX select reflection entries.
The atlas variant displays red-channel intensity, not the game's full shading.
"""
import json
import os
from pathlib import Path
import subprocess
import traceback

import renderdoc as rd

DIRECT = """#version 450
layout(location=0) in vec4 uv;
layout(location=0) out vec4 color;
void main(){color=vec4(uv.xy,0,1);}
"""
MANUAL = """#version 450
#extension GL_EXT_fragment_shader_barycentric : require
layout(location=0) pervertexEXT in vec4 uv[];
layout(location=0) out vec4 color;
void main(){vec2 v=fma(uv[1].xy-uv[0].xy,vec2(gl_BaryCoordEXT.y),uv[0].xy);
v=fma(uv[2].xy-uv[0].xy,vec2(gl_BaryCoordEXT.z),v);color=vec4(v,0,1);}
"""


def main():
    os.umask(0o077)
    root = Path.cwd().resolve()
    if not (root / 'ports/orbis/graphics/replay-text-diagnostic.py').is_file():
        raise ValueError('Run qrenderdoc from the Cordial repository root')
    out = Path(os.environ['ROBDUX_OUTPUT']).resolve()
    if not out.is_relative_to(root / 'build'):
        raise ValueError('Diagnostic output must stay in ignored build storage')
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    cap = rd.OpenCaptureFile()
    ctl = None
    original = None
    replacement = None
    report = {'event': int(os.environ['ROBDUX_EVENT']), 'offline_only': True}
    try:
        result = cap.OpenFile(str(Path(os.environ['ROBDUX_CAPTURE']).resolve(strict=True)), '', None)
        report['open'] = str(result)
        result, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
        report['replay'] = str(result)
        if ctl is None:
            raise RuntimeError('Capture replay unavailable')
        ctl.SetFrameEvent(report['event'], True)
        p = ctl.GetPipelineState()
        original = p.GetShader(rd.ShaderStage.Fragment)
        target = p.GetOutputTargets()[0].resource
        tex = next(t for t in ctl.GetTextures() if t.resourceId == target)
        report.update(shader=str(original), target=str(target), width=tex.width,
                      height=tex.height, format=tex.format.Name())
        baseline = ctl.GetTextureData(target, rd.Subresource())
        (out / 'original.bin').write_bytes(baseline)
        reflection = p.GetShaderReflection(rd.ShaderStage.Fragment)
        im = reflection.readOnlyResources[int(os.environ.get('ROBDUX_IMAGE_INDEX', '0'))]
        sm = reflection.samplers[int(os.environ.get('ROBDUX_SAMPLER_INDEX', '0'))]
        report['image_binding'] = [im.fixedBindSetOrSpace, im.fixedBindNumber]
        report['sampler_binding'] = [sm.fixedBindSetOrSpace, sm.fixedBindNumber]
        atlas = f"""#version 450
layout(location=0) in vec4 uv;
layout(set={im.fixedBindSetOrSpace},binding={im.fixedBindNumber}) uniform texture2D atlas;
layout(set={sm.fixedBindSetOrSpace},binding={sm.fixedBindNumber}) uniform sampler atlasSampler;
layout(location=0) out vec4 color;
void main(){{float c=texture(sampler2D(atlas,atlasSampler),uv.xy).r;color=vec4(c,c,c,1);}}
"""
        for name, source in [('direct', DIRECT), ('manual', MANUAL), ('atlas', atlas)]:
            shader = out / (name + '.frag')
            binary = out / (name + '.spv')
            shader.write_text(source)
            subprocess.run(['glslangValidator', '-V', '--target-env', 'vulkan1.3',
                            str(shader), '-o', str(binary)], check=True, capture_output=True)
            replacement, errors = ctl.BuildTargetShader('main', rd.ShaderEncoding.SPIRV,
                binary.read_bytes(), rd.ShaderCompileFlags(), rd.ShaderStage.Fragment)
            if replacement == rd.ResourceId.Null():
                raise RuntimeError('Diagnostic shader failed: ' + errors)
            ctl.ReplaceResource(original, replacement)
            ctl.SetFrameEvent(report['event'], True)
            (out / (name + '.bin')).write_bytes(ctl.GetTextureData(target, rd.Subresource()))
            ctl.RemoveReplacement(original)
            ctl.FreeTargetResource(replacement)
            replacement = None
        ctl.SetFrameEvent(report['event'], True)
        restored = ctl.GetTextureData(target, rd.Subresource())
        report['restored_byte_equal'] = baseline == restored
        (out / 'restored.bin').write_bytes(restored)
        if not report['restored_byte_equal']:
            raise RuntimeError('Restored replay differs from baseline')
        report['completed'] = True
    except Exception:
        report['error'] = traceback.format_exc()
        raise
    finally:
        (out / 'report.json').write_text(json.dumps(report, indent=2))
        if ctl:
            if replacement:
                ctl.RemoveReplacement(original)
                ctl.FreeTargetResource(replacement)
            ctl.Shutdown()
        cap.Shutdown()


# qrenderdoc otherwise leaves its GUI open after a script returns/errors.
try:
    main()
except Exception:
    traceback.print_exc()
    os._exit(1)
os._exit(0)
