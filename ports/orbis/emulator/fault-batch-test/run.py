#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise supplied real MemoryTracker, RegionManager and PageManager sources."""
import argparse,pathlib,subprocess
p=argparse.ArgumentParser();p.add_argument('source',type=pathlib.Path);p.add_argument('output',type=pathlib.Path);a=p.parse_args()
here=pathlib.Path(__file__).resolve().parent;source=a.source.resolve();output=a.output.resolve();output.parent.mkdir(parents=True,exist_ok=True)
subprocess.run(['c++','-std=c++20','-O1','-g','-pthread','-I'+str(here/'stubs'),'-I'+str(here.parent/'page-watch-test/stubs'),'-I'+str(source/'src'),str(source/'src/video_core/page_manager.cpp'),str(here/'main.cpp'),'-o',str(output)],check=True)
subprocess.run([str(output)],check=True)
