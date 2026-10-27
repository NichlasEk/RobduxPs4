#!/usr/bin/env python3
"""Adapt the donor's bounded vertex format switch, without changing its checkout."""
import sys
import hashlib
import json
from pathlib import Path
source, output = map(Path, sys.argv[1:])
manifest = json.loads(Path(__file__).with_name("vertex-driver-origin.json").read_text())
expected = manifest["donor_sources"].get(source.name)
if not expected or hashlib.sha256(source.read_bytes()).hexdigest() != expected:
    raise SystemExit("donor source hash changed; review ABI and adaptation")
text = source.read_text()
def replace(old, new):
    global text
    if text.count(old) != 1:
        raise SystemExit('donor source changed; review: ' + old[:80])
    text = text.replace(old, new)
if source.name == 'vk_ps4_pipeline.c':
    replace('            fetch_ci.numinputusages = pipe->vs_input_usage_slot_count;', """            fetch_ci.numinputusages = pipe->vs_input_usage_slot_count;
            /* Sonic: rates are indexed by shader semantic, not buffer binding. */
            GnmFetchShaderInstancingMode rates[VK_PS4_MAX_VERTEX_BINDINGS] = {0};
            const VkPipelineVertexInputStateCreateInfo *vi = &pipe->vertex_input_state;
            for (uint32_t n = 0; n < pipe->vs_input_semantic_count; ++n) {
                for (uint32_t a = 0; a < vi->vertexAttributeDescriptionCount; ++a) {
                    const VkVertexInputAttributeDescription *attr = &vi->pVertexAttributeDescriptions[a];
                    if (attr->location != pipe->vs_input_semantics[n].semantic) continue;
                    for (uint32_t b = 0; b < vi->vertexBindingDescriptionCount; ++b)
                        if (vi->pVertexBindingDescriptions[b].binding == attr->binding &&
                            vi->pVertexBindingDescriptions[b].inputRate == VK_VERTEX_INPUT_RATE_INSTANCE)
                            rates[n] = GNM_FETCH_MODE_INSTANCEID;
                }
            }
            fetch_ci.instancedata = rates;
            fetch_ci.numinstancedata = pipe->vs_input_semantic_count;""")
    output.write_text(text)
    raise SystemExit(0)
old = '\n'.join(f'        case VK_FORMAT_{name}_SFLOAT: bytes = {width}; break;' for name, width in [('R32',4),('R32G32',8),('R32G32B32',12),('R32G32B32A32',16)])
new = '\n'.join(f'        case VK_FORMAT_{name}_SINT:\n        case VK_FORMAT_{name}_UINT:\n        case VK_FORMAT_{name}_SFLOAT: bytes = {width}; break;' for name, width in [('R32',4),('R32G32',8),('R32G32B32',12),('R32G32B32A32',16)])
if text.count(old) != 1:
    raise SystemExit('donor vertex format switch changed; review adaptation')
replace(old, new)
replace('binding->inputRate != VK_VERTEX_INPUT_RATE_VERTEX ||', '(binding->inputRate != VK_VERTEX_INPUT_RATE_VERTEX && binding->inputRate != VK_VERTEX_INPUT_RATE_INSTANCE) ||')
replace('(firstVertex || firstInstance || instanceCount != 1)', '(firstVertex || firstInstance)')
replace('(vertexOffset || firstInstance || instanceCount != 1)', '(vertexOffset || firstInstance)')
# Sonic's GFX7 ABI adjustment: shader InstanceID and fetch InstanceID agree.
old = '    sceGnmDrawCmdSetNumInstances(&cmd->gnm_cmd, instanceCount);'
if text.count(old) != 2:
    raise SystemExit('draw instance setup changed')
text = text.replace(old, '    sceGnmDrawCmdSetInstanceStepRate(&cmd->gnm_cmd, 1, 1);\n' + old)
output.write_text(text)
