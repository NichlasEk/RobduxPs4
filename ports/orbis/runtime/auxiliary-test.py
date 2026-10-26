#!/usr/bin/env python3
"""Check independent-process random data and controls that must be rejected."""
import os
import re
import subprocess
import sys


def run(mode=None):
    environment = os.environ.copy()
    if mode:
        environment[mode] = "1"
    result = subprocess.run(sys.argv[1:], env=environment, capture_output=True, text=True)
    if mode in ("CORDIAL_AUX_ZERO", "CORDIAL_AUX_WRONG_PAGES"):
        assert result.returncode != 0 and "FAIL auxiliary" in result.stdout, result.stdout
        return None
    assert result.returncode == 0 and "PASS Android auxiliary" in result.stdout, result.stdout
    match = re.search(r"AUX_RANDOM_CRC32 ([0-9a-f]{8})", result.stdout)
    assert match, result.stdout
    return match[1]


assert run() != run(), "independent processes returned identical random fingerprints"
for control in ("CORDIAL_AUX_ZERO", "CORDIAL_AUX_WRONG_PAGES"):
    run(control)
assert run("CORDIAL_AUX_FIXED_RANDOM") == run("CORDIAL_AUX_FIXED_RANDOM"), "constant control was not constant"
print("PASS independent random fingerprints; zero/page-size controls fail; constant random control detected")
