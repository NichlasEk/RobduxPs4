#!/usr/bin/env python3
"""Run the standalone bring-up probes in isolated shadPS4 profiles.

Cordial's MCP requires a running Linux client. It cannot exercise these Orbis
executables or their pre-client loader, so this runner reads guest-written logs.
"""
import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import socket
import signal
import subprocess
import sys
import tempfile
import time
from stage_assets import stage_assets
from session_store import prepare as prepare_session


def read_guest_log(path):
    raw = path.read_bytes() if path.exists() else b""
    try:
        return raw.decode("utf-8"), True
    except UnicodeDecodeError:
        # Preserve diagnostics and cleanup/report generation, but never accept
        # PASS markers from a malformed guest log as a successful run.
        return raw.decode("utf-8", errors="replace"), False


def gl_diagnostic_evidence(data):
    trace = data / "cordial-gl-diagnostic.log"
    if not trace.exists():
        return {"trace_present": False}
    raw = trace.read_bytes()
    text, valid = read_guest_log(trace)
    captures = {}
    for stage in ("fragment", "vertex"):
        source = data / f"cordial-gl-first-{stage}.glsl"
        if source.exists():
            payload = source.read_bytes()
            captures[stage] = {"bytes": len(payload), "sha256": hashlib.sha256(payload).hexdigest()}
    return {"trace_present": True, "sha256": hashlib.sha256(raw).hexdigest(),
            "bytes": len(raw), "lines": len(text.splitlines()), "utf8_valid": valid,
            "trace_limit_reached": "TRACE_LIMIT reached" in text,
            "first_failed_shader_captures": captures,
            "frame_captures": {p.name: {"bytes": p.stat().st_size, "sha256": hashlib.sha256(p.read_bytes()).hexdigest()}
                               for p in sorted(data.glob("cordial-frame-*.ppm"))}}


def group_running(group):
    # The wrapper may exit before shadPS4. Only inspect its isolated session,
    # and exclude zombies which can no longer consume memory or execute code.
    for entry in Path('/proc').iterdir():
        if not entry.name.isdigit():
            continue
        try:
            fields=(entry/'stat').read_text().rsplit(')',1)[1].split()
            if fields[0]!='Z' and int(fields[2])==group and int(fields[3])==group:
                return True
        except (OSError,ValueError,IndexError):
            continue
    return False


def stop_process_group(process, grace=5):
    requested=group_running(process.pid)
    def send(sig):
        try:
            os.killpg(process.pid,sig)
        except ProcessLookupError:
            pass
    if requested:
        send(signal.SIGTERM)
    deadline=time.monotonic()+grace
    while group_running(process.pid) and time.monotonic()<deadline:
        process.poll()
        time.sleep(0.05)
    forced=group_running(process.pid)
    if forced:
        send(signal.SIGKILL)
    process.wait(timeout=5)
    deadline=time.monotonic()+5
    while group_running(process.pid) and time.monotonic()<deadline:
        time.sleep(0.05)
    return requested,forced,not group_running(process.pid)


def emulator_identity(root_pid, executable):
    # Inspect only descendants of our own runner, never unrelated processes.
    pending=[root_pid];seen=set()
    while pending:
        pid=pending.pop()
        if pid in seen:continue
        seen.add(pid);base=Path('/proc')/str(pid)
        try:
            pending.extend(int(x) for x in (base/'task'/str(pid)/'children').read_text().split())
            if (base/'exe').resolve(strict=True)!=executable:continue
            fields=dict(line.split(':',1) for line in (base/'status').read_text().splitlines())
            uids=[int(x) for x in fields['Uid'].split()]
            return dict(uid=uids[0],euid=uids[1],pid=int(fields['Pid']),ppid=int(fields['PPid']))
        except (OSError,KeyError,ValueError):
            continue
    return None

def identity_matches(log, expected):
    matches=re.findall(r'^IDENTITY uid=(\d+) euid=(\d+) pid=(\d+) ppid=(\d+)$',log,re.MULTILINE)
    return expected is not None and len(matches)==1 and dict(zip(('uid','euid','pid','ppid'),map(int,matches[0])))==expected

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--emulator", type=Path, required=True)
    parser.add_argument("--build-dir", type=Path, default=Path("build/orbis-loader"))
    parser.add_argument("--probe", choices=("shader_pair_probe", "file_mapping_probe", "native_heap_probe", "buffer_memory_probe", "integer_vertex_probe", "futex_probe", "direct_mapping_probe", "direct_memory_probe", "bootstrap_probe", "activity_probe", "fmod_audio_probe", "webrtc_audio_probe", "audio_output_probe", "renderbuffer_probe", "timer_epoll_probe", "timer_native_probe", "epoll_probe", "epoll_native_probe", "kqueue_backend_probe", "realpath_probe", "event_counter_probe", "file_times_probe", "inet_probe", "socketpairs_probe", "terminals_probe", "signals_probe", "signal_fault_probe", "signal_action_probe", "scan_probe", "messages_probe", "auxiliary_probe", "directories_probe", "vm_probe", "jni_probe", "loader_probe", "tls_probe", "mutex_probe", "client_probe", "android_probe", "log_probe", "dl_probe", "asset_audit", "media_probe", "shader_probe", "gl_probe", "egl_probe", "stdio_probe", "codec_backend_probe", "codec_probe", "signal_probe", "jump_probe", "stack_probe", "descriptors_probe", "finalizers_probe", "looper_backend_probe", "looper_probe", "window_probe", "format_probe", "numbers_probe", "clocks_probe", "error_strings_probe", "detach_probe", "scheduler_probe", "random_probe", "block_io_probe", "process_control_probe", "semaphores_probe", "wide_memory_probe", "dns_backend_probe", "resolver_probe", "sockets_probe", "ioctl_probe", "poll_probe", "addrinfo_probe"))
    parser.add_argument("--client-session-dir", type=Path, help="private persistent cookie/identity store; native client only")
    parser.add_argument("--shader-pair-capture", action="store_true", help="private bounded compiler-stage capture in standalone shader_pair_probe only")
    parser.add_argument("--shader-pair", nargs=2, type=Path, metavar=("VERTEX", "FRAGMENT"), help="local bounded GLES sources for shader_pair_probe; no draw claim")
    parser.add_argument("--toolchain", type=Path, default=Path(os.environ.get(
        "OO_PS4_TOOLCHAIN", "/opt/openorbis/OpenOrbis/PS4Toolchain")))
    parser.add_argument("--loader-fixture", choices=("relr", "android"), default="relr")
    parser.add_argument("--client-library", type=Path,
                        help="local client ELF, only with explicit --probe client_probe")
    parser.add_argument("--client-jni-onload", action="store_true", help="explicit bounded JNI_OnLoad diagnostic; no Android framework or gameplay claim")
    parser.add_argument("--timeout-seconds", type=int, default=30, choices=range(1,1201), metavar="1..1200", help="bounded per-probe emulator deadline (default 30 seconds)")
    parser.add_argument("--client-webbridge", action="store_true", help="enable diagnostic WebView message transport")
    parser.add_argument("--firefox-webbridge", action="store_true", help="start isolated Firefox verifier for --client-webbridge")
    parser.add_argument("--client-pad", action="store_true", help="poll native scePad and drive Roblox UI pointer")
    parser.add_argument("--client-text-roundtrip-test", action="store_true", help="synthetic dummy text callback, password focus and username readback; not host typing")
    parser.add_argument("--client-text-dialog-test", action="store_true", help="synthetic Sign In then username focus; verifies dialog opening only")
    parser.add_argument("--renderdoc-library", type=Path, help="optional local librenderdoc.so; enables capture only in this isolated profile")
    parser.add_argument("--emulator-videoout-timing", action="store_true", help="enable bounded tracing in the separately patched diagnostic emulator")
    parser.add_argument("--emulator-vblank-hz", type=int, choices=(30,60,120), help="isolated synthetic pacing control; may change guest speed, never a PS4 performance result")
    parser.add_argument("--emulator-present-mode", choices=("Mailbox","Fifo","Immediate"), help="isolated host swapchain timing control, not a PS4 presentation setting")
    parser.add_argument("--vulkan-validation", action="store_true", help="enable host Vulkan core validation in this isolated emulator profile")
    parser.add_argument("--client-jni-call-trace", action="store_true", help="bounded JNI invocation metadata; no argument values")
    parser.add_argument("--client-tls-trace", action="store_true", help="bounded thread-local storage metadata; no stored values")
    parser.add_argument("--client-file-trace", action="store_true", help="bounded numeric file-boundary diagnostics; no file contents")
    parser.add_argument("--client-control", action="store_true", help="private file-based pointer diagnostic; no compositor input")
    parser.add_argument("--client-input-click-test", action="store_true", help="synthetic Sign In click through the pad adapter; no hardware-input claim")
    parser.add_argument("--visible", action="store_true", help="show emulator on current display instead of Xvfb")
    parser.add_argument("--client-cordial-identity-diagnostic", metavar="ENGINE_VERSION", help="replay Linux pc-windows-11 JNI identity parameters; diagnostic only")
    parser.add_argument("--client-android-api-diagnostic", type=int, choices=[26,33], help="explicit API-level parameter experiment; no Android conformance claim")
    parser.add_argument("--client-observation-seconds", type=int, default=5, choices=range(1,901), metavar="1..900", help="bounded Activity observation window (1-900 seconds)")
    parser.add_argument("--client-horse-trials-profile", action="store_true", help="stage the measured Horse Trials graphics settings in this emulator run and record frame intervals")
    parser.add_argument("--client-runtime-timing", action="store_true", help="record intervals with normal client graphics policies and no per-call profiling")
    parser.add_argument("--client-frame-profile", action="store_true", help="measure inclusive native graphics phase wall times")
    parser.add_argument("--client-native-allocation-profile", action="store_true", help="sample owned native malloc/new callsites during observation")
    parser.add_argument("--client-direct-memory", action="store_true", help="explicit direct backing for large anonymous client mappings")
    parser.add_argument("--client-settings", type=Path, help="explicit local official settings JSON for Activity bootstrap")
    parser.add_argument("--client-gl-diagnostic", choices=["trace","gles3","gles3-integer-conversions"], help="explicit trace/version/integer-dialect experiment; never GLES3 acceptance")
    parser.add_argument("--client-gl-integer-compatibility", action="store_true", help="enable the production integer shader dialect without GL tracing")
    parser.add_argument("--client-gl-guarded-dispatch", action="store_true", help="preserve frame/resource ownership without GL tracing")
    parser.add_argument("--client-gl-version-diagnostic", action="store_true", help="replay GLES3 version query values without tracing; no conformance claim")
    parser.add_argument("--client-activity", action="store_true", help="explicit Activity/Surface diagnostic after JNI; requires client APK")
    parser.add_argument("--client-apk", type=Path, help="local APK for explicit asset_audit or client Activity diagnostic")
    parser.add_argument("--client-external-data", action="store_true", help="stage the complete local client under /data instead of /app0; no downloader")
    parser.add_argument("--gl-guest", type=Path, help="own GLES guest override for explicit gl_probe controls")
    parser.add_argument("--integer-uniform-varying-control", action="store_true", help="exercise integer-uniform vector-select varying regression")
    parser.add_argument("--stack-corrupt", action="store_true", help="negative stack_probe run; never counted as normal PASS")
    parser.add_argument("--fd-readonly", action="store_true", help="separate exact read-only write errno test")
    parser.add_argument("--immediate-exit", type=int, help="finalizers_probe immediate exit status")
    parser.add_argument("--exit-finalizers-control", action="store_true")
    parser.add_argument("--epoll-force-level", action="store_true", help="negative epoll_native_probe control")
    parser.add_argument("--epoll-bad-data", action="store_true", help="negative Android epoll payload control")
    parser.add_argument("--mipmap-nearest-level", action="store_true")
    parser.add_argument("--mipmap-stale-capture", action="store_true")
    parser.add_argument("--mipmap-skip-generation", action="store_true")
    parser.add_argument("--mipmap-clamp-base", action="store_true")
    parser.add_argument("--renderbuffer-break-alpha", action="store_true")
    parser.add_argument("--renderbuffer-ignore-depth", action="store_true")
    parser.add_argument("--renderbuffer-ignore-stencil", action="store_true")
    parser.add_argument("--renderbuffer-skip-clear", action="store_true", help="negative candidate renderbuffer pixel control")
    parser.add_argument("--properties-empty", action="store_true", help="negative property lookup control for auxiliary_probe")
    parser.add_argument("--timer-drop-interval", action="store_true", help="negative native timer periodic control")
    args = parser.parse_args()
    if args.integer_uniform_varying_control and args.probe != "integer_vertex_probe":
        parser.error("--integer-uniform-varying-control requires integer_vertex_probe")
    if (args.renderbuffer_skip_clear or args.renderbuffer_ignore_depth or args.renderbuffer_ignore_stencil) and args.probe != "renderbuffer_probe":
        parser.error("renderbuffer controls require renderbuffer_probe")
    if args.properties_empty and args.probe != "auxiliary_probe":
        parser.error("--properties-empty requires auxiliary_probe")
    if args.timer_drop_interval and args.probe not in ("timer_native_probe", "epoll_probe"):
        parser.error("--timer-drop-interval requires timer_native_probe or epoll_probe")
    if args.epoll_bad_data and args.probe != "epoll_probe":
        parser.error("--epoll-bad-data requires epoll_probe")
    if args.epoll_force_level and args.probe != "epoll_native_probe":
        parser.error("--epoll-force-level requires epoll_native_probe")
    if args.immediate_exit is not None and args.probe != "finalizers_probe":
        parser.error("--immediate-exit requires finalizers_probe")
    if args.exit_finalizers_control and args.immediate_exit is None:
        parser.error("--exit-finalizers-control requires --immediate-exit")
    if args.fd_readonly and args.probe != "descriptors_probe":
        parser.error("--fd-readonly requires --probe descriptors_probe")
    if args.stack_corrupt and args.probe != "stack_probe":
        parser.error("--stack-corrupt requires --probe stack_probe")
    if args.client_external_data and not (args.probe == "client_probe" and args.client_activity and args.client_settings and args.client_cordial_identity_diagnostic):
        parser.error("external data requires client_probe, Activity, settings and engine identity")
    if (args.probe == "client_probe") != bool(args.client_library):
        parser.error("client_probe requires --client-library; client inputs are never staged by default")
    if args.client_jni_onload and args.probe != "client_probe":
        parser.error("--client-jni-onload requires --probe client_probe")
    horse_trials_frame_times_only = args.client_horse_trials_profile and not args.client_frame_profile
    if args.client_horse_trials_profile:
        args.client_frame_profile = True
    if args.client_runtime_timing and (args.probe != "client_probe" or not args.client_activity or args.client_frame_profile):
        parser.error("--client-runtime-timing requires client Activity without the live frame profiler")
    if args.client_frame_profile and (args.probe != "client_probe" or not args.client_activity):
        parser.error("client frame profiling requires --probe client_probe --client-activity")
    if args.client_native_allocation_profile and (args.probe != "client_probe" or not args.client_activity):
        parser.error("--client-native-allocation-profile requires --probe client_probe --client-activity")
    if args.client_direct_memory and (args.probe != "client_probe" or not args.client_activity):
        parser.error("--client-direct-memory requires --probe client_probe --client-activity")
    if (args.client_pad or args.client_input_click_test or args.client_control or args.client_file_trace or args.client_jni_call_trace or args.client_tls_trace) and not args.client_activity:
        parser.error("input requires --client-activity")
    if args.client_webbridge and not args.client_activity:
        parser.error("web bridge requires --client-activity")
    if args.firefox_webbridge and not args.client_webbridge:
        parser.error("Firefox requires --client-webbridge")
    if args.client_text_roundtrip_test and not args.client_text_dialog_test:
        parser.error("--client-text-roundtrip-test requires --client-text-dialog-test")
    if args.client_text_dialog_test and not args.client_input_click_test:
        parser.error("--client-text-dialog-test requires --client-input-click-test")
    if args.client_control and (args.client_pad or args.client_input_click_test):
        parser.error("--client-control owns input; omit pad and synthetic click")
    if args.client_pad and args.client_input_click_test:
        parser.error("select real pad or synthetic click, not both")
    if args.client_cordial_identity_diagnostic:
        if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+", args.client_cordial_identity_diagnostic) or len(args.client_cordial_identity_diagnostic)>48:
            parser.error("invalid Cordial diagnostic engine version")
        if not args.client_session_dir or args.client_android_api_diagnostic!=33:
            parser.error("Cordial identity diagnostic requires --client-session-dir and --client-android-api-diagnostic 33")
    if args.client_android_api_diagnostic and not (args.client_gl_integer_compatibility or args.client_gl_diagnostic in ("gles3","gles3-integer-conversions")):
        parser.error("--client-android-api-diagnostic requires a GLES3 compatibility mode")
    if args.client_observation_seconds!=5 and not args.client_activity:
        parser.error("--client-observation-seconds requires --client-activity")
    if args.client_gl_diagnostic and not args.client_activity:
        parser.error("--client-gl-diagnostic requires --client-activity")
    if (args.client_gl_integer_compatibility or args.client_gl_guarded_dispatch or args.client_gl_version_diagnostic) and not args.client_activity:
        parser.error("GL controls require --client-activity")
    if args.client_settings and not args.client_activity:
        parser.error("--client-settings requires --client-activity")
    if args.client_activity and (args.probe != "client_probe" or not args.client_jni_onload):
        parser.error("--client-activity requires --probe client_probe --client-jni-onload")
    if (args.probe == "asset_audit" or args.client_activity) != bool(args.client_apk):
        parser.error("asset_audit and --client-activity require --client-apk; APK inputs are never staged by default")
    if args.gl_guest and args.probe != "gl_probe":
        parser.error("--gl-guest requires explicit --probe gl_probe")
    build = args.build_dir.resolve()
    emulator = args.emulator.resolve(strict=True)
    renderdoc = args.renderdoc_library.resolve(strict=True) if args.renderdoc_library else None
    if renderdoc and (not renderdoc.is_file() or renderdoc.name != "librenderdoc.so"):
        parser.error("--renderdoc-library must name a local librenderdoc.so")
    renderdoc_hash = hashlib.sha256(renderdoc.read_bytes()).hexdigest() if renderdoc else None
    modules = args.toolchain.resolve() / "samples/hello_world/sce_module"
    runs = build / "emulator-runs"
    runs.mkdir(exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix="run-", dir=runs))
    results = []
    cases = [
        ("fmod_audio_probe", build / "fmod_audio_probe/eboot.bin", "cordial-fmod-audio-probe.log",
         "PASS FMOD JNI PCM/errors/close/reopen"),
        ("bootstrap_probe", build / "linker/bootstrap_probe/eboot.bin", "cordial-bootstrap-probe.log",
         "PASS bootstrap settings/flags/concurrent once/errors; fixture callbacks only"),
        ("activity_probe", build / "linker/activity_probe/eboot.bin", "cordial-activity-probe.log",
         "PASS Activity arguments/bootstrap/lifecycle order/Surface ownership/errors"),
        ("webrtc_audio_probe", build / "webrtc_audio_probe/eboot.bin", "cordial-webrtc-audio-probe.log",
         "PASS WebRTC JNI callbacks/PCM/worker/errors/capture unavailable"),
        ("audio_output_probe", build / "audio_output_probe/eboot.bin", "cordial-audio-output-probe.log",
         "PASS audio output boundary"),
        ("vm_probe", build / "vm_probe/eboot.bin", "cordial-vm-probe.log",
         "PASS allocate/write/RX/execute/release and invalid ranges"),
        ("jni_probe", build / "jni_probe/eboot.bin", "cordial-jni-probe.log",
         "PASS strict framework class loader/identity/errors/device fields/VM isolation"),
        ("loader_probe", build / "linker/loader_probe/eboot.bin", "cordial-loader-probe.log",
         "PASS Android ELF load/relocations/constructor/call/unload"),
        ("tls_probe", build / "linker/tls_probe/eboot.bin", "cordial-tls-probe.log",
         "PASS emulated TLS initial/zero/alignment/thread isolation"),
        ("mutex_probe", build / "linker/mutex_probe/eboot.bin", "cordial-mutex-probe.log",
         "PASS guest rwlock shared readers/exclusive writer/trylock/canaries"),
    ]
    cases.append(("android_probe", build / "linker/android_probe/eboot.bin", "cordial-android-probe.log",
                  "PASS Android asset four workers/32 reads each; no client startup"))
    cases.append(("log_probe", build / "linker/log_probe/eboot.bin", "cordial-log-probe.log",
                  "PASS Android logging/variadic ABI/four workers/write failure; no client startup"))
    cases.append(("dl_probe", build / "linker/dl_probe/eboot.bin", "cordial-dl-probe.log",
                  "PASS Android libdl/RTLD_NEXT/caller identity/phdr callbacks/address canaries"))
    cases.append(("media_probe", build / "linker/media_probe/eboot.bin", "cordial-media-probe.log",
                  "PASS media format types/copies/replacement/output canaries; codecs unavailable"))
    session_directory = None
    session_lock = None
    if args.client_session_dir:
        if args.probe != "client_probe" or not args.client_activity:
            parser.error("--client-session-dir requires client_probe with --client-activity")
        session_directory, session_lock = prepare_session(args.client_session_dir)
    if bool(args.shader_pair) != (args.probe == "shader_pair_probe"):
        parser.error("--shader-pair requires --probe shader_pair_probe, and vice versa")
    if args.shader_pair_capture and args.probe != "shader_pair_probe":
        parser.error("--shader-pair-capture requires shader_pair_probe")
    if args.shader_pair:
        for path in args.shader_pair:
            if not path.is_file() or not 0 < path.stat().st_size <= 256*1024:
                parser.error("shader replay input must be a file of 1..262144 bytes")
    if args.probe == "shader_pair_probe":
        cases = [("shader_pair_probe", build / "graphics/shader_pair_probe/eboot.bin", "cordial-shader-pair.log",
                  "PASS shader pair native compile/link; no draw verification")]
    if args.probe == "integer_vertex_probe":
        cases = [("integer_vertex_probe", build / "graphics/integer_vertex_probe/eboot.bin", "cordial-integer-vertex-probe.log",
                  "PASS integer vertex and instancing formats/constants/ranges/GPU pixels")]
    if args.probe == "futex_probe":
        cases = [("futex_probe", build / "linker/futex_probe/eboot.bin", "cordial-futex-probe.log",
                  "PASS futex compare/wait/wake counts/bitsets/deadlines/address isolation/errors")]
    if args.probe == "file_mapping_probe":
        cases = [("file_mapping_probe", build / "linker/file_mapping_probe/eboot.bin", "cordial-file-mapping.log",
                  "PASS shared readonly file mmap offsets/aliases/writes/close/protection/partial-unmap/guards")]
    if args.probe == "direct_mapping_probe":
        cases = [("direct_mapping_probe", build / "linker/direct_mapping_probe/eboot.bin", "cordial-direct-mapping-probe.log",
                  "PASS direct guest mmap zero/trim/fixed replacement/protection/mremap/neighbour/backing release")]
    if args.probe == "direct_memory_probe":
        cases = [("direct_memory_probe", build / "direct_memory_probe/eboot.bin", "cordial-direct-memory-probe.log",
                  "PASS direct 1GiB backing/readback/protection/partial trim/reallocation; guest mmap integration unverified")]
    if args.probe == "client_probe":
        cases = [("client_probe", build / "linker/client_probe/eboot.bin", "cordial-client-probe.log",
                  "PASS client Activity and bounded main looper observation; rendering unverified" if args.client_activity else "PASS client JNI_OnLoad returned; framework/gameplay unverified" if args.client_jni_onload else "PASS client relocation and constructors returned; JNI_OnLoad NOT called")]
    if args.probe == "asset_audit":
        cases = [("asset_audit", build / "linker/asset_audit/eboot.bin", "cordial-asset-audit.log",
                  "PASS APK asset guest readback:")]
    if args.probe == "native_heap_probe":
        cases = [("native_heap_probe", build / "native_heap_probe/eboot.bin", "cordial-native-heap.log",
                  "PASS native malloc arena 512MiB/calloc/realloc/reuse")]
    if args.probe == "buffer_memory_probe":
        cases = [("buffer_memory_probe", build / "graphics/buffer_memory_probe/eboot.bin", "cordial-buffer-memory.log",
                  "PASS graphics buffer direct backing 512MiB/readback/overflow/two release cycles")]
    if args.probe == "shader_probe":
        cases = [("shader_probe", build / "graphics/shader_probe/eboot.bin", "cordial-shader-probe.log",
                  "PASS reused PS4 GLSL compiler/GLES100/link errors/reinitialization; GPU not tested")]
    if args.probe == "event_counter_probe":
        cases = [("event_counter_probe", build / "linker/event_counter_probe/eboot.bin", "cordial-event-counter-probe.log",
                  "PASS Android event counter aggregation/semaphore/flags/blocking/poll/select")]
    elif args.probe == "realpath_probe":
        cases = [("realpath_probe", build / "linker/realpath_probe/eboot.bin", "cordial-realpath-probe.log",
                  "PASS Android realpath paths/allocation/traversal/errors")]
    elif args.probe == "file_times_probe":
        cases = [("file_times_probe", build / "linker/file_times_probe/eboot.bin", "cordial-file_times-probe.log",
                  "PASS Android file_times timestamps/readback/current/errors")]
    elif args.probe == "inet_probe":
        cases = [("inet_probe", build / "linker/inet_probe/eboot.bin", "cordial-inet-probe.log",
                  "PASS Android inet IPv4/IPv6/parse/format/bounds/errors")]
    elif args.probe == "socketpairs_probe":
        cases = [("socketpairs_probe", build / "linker/socketpairs_probe/eboot.bin", "cordial-socketpairs-probe.log",
                  "PASS Android socketpairs stream/datagram/seqpacket/flags/half-close/messages/errors")]
    if args.probe == "terminals_probe":
        cases = [("terminals_probe", build / "linker/terminals_probe/eboot.bin", "cordial-terminals-probe.log",
                  "PASS Android terminal PTY raw/canonical/echo/speeds/flush/errors")]
    if args.probe == "signals_probe":
        cases = [("signals_probe", build / "linker/signals_probe/eboot.bin", "cordial-signals-probe.log",
                  "PASS Android signal actions/delivery/context/alternate stack/errno/threads/nonlocal return; unsupported masks rejected")]
    if args.probe == "signal_fault_probe":
        cases = [("signal_fault_probe", build / "linker/signal_fault_probe/eboot.bin", "cordial-signal-fault-probe.log",
                  "PASS native own-instruction fault GPR/PC/XMM0/MXCSR/mask writeback; normal/alternate stacks and NODEFER/reset")]
    if args.probe == "signal_action_probe":
        cases = [("signal_action_probe", build / "linker/signal_action_probe/eboot.bin", "cordial-signal-action-probe.log",
                  "PASS native sigaction query/replace/masks/flags/delivery/ignore/default/siginfo; context registers unverified")]
    if args.probe == "scan_probe":
        cases = [("scan_probe", build / "linker/scan_probe/eboot.bin", "cordial-scan-probe.log",
                  "PASS Android scanned input integers/floats/scansets/counts/va_copy/stdio aliases/EOF/errors/threads; binary128 rejected")]
    if args.probe == "messages_probe":
        cases = [("messages_probe", build / "linker/messages_probe/eboot.bin", "cordial-messages-probe.log",
                  "PASS Android message vectors/IPv4/IPv6/peek/truncation/timestamps/bounds/errors")]
    if args.probe == "auxiliary_probe":
        cases = [("auxiliary_probe", build / "linker/auxiliary_probe/eboot.bin", "cordial-auxiliary-probe.log",
                  "PASS Android auxiliary pages/identity/platform/capabilities/random lifetime/absence/thread errno")]
    if args.probe == "directories_probe":
        cases = [("directories_probe", build / "linker/directories_probe/eboot.bin", "cordial-directories-probe.log",
                  "PASS Android directory records/refills/inodes/types/streams/paths/EOF/errors")]
    if args.probe == "descriptors_probe":
        cases = [("descriptors_probe", build / "linker/descriptors_probe/eboot.bin", "cordial-descriptors-probe.log",
                  "PASS Android read-only descriptor write rejected with EBADF" if args.fd_readonly else
                  "PASS Android descriptor core flags/bytes/8GiB offsets/errno/stdio ownership/path operations/getcwd/stat/fcntl/permissions/ownership-error/identity")]
    if args.probe == "error_strings_probe":
        cases = [("error_strings_probe", build / "linker/error_strings_probe/eboot.bin", "cordial-error-strings-probe.log",
                  "PASS Android strerror/POSIX/GNU bounds/unknown errors/four thread buffers; native errno isolated")]
    if args.probe == "addrinfo_probe":
        cases = [("addrinfo_probe", build / "linker/addrinfo_probe/eboot.bin", "cordial-addrinfo-probe.log",
                  "PASS Android addrinfo owned lists/IPv4/IPv6/DNS/nameinfo/bounds/errors")]
    if args.probe == "poll_probe":
        cases = [("poll_probe", build / "linker/poll_probe/eboot.bin", "cordial-poll-probe.log",
                  "PASS Android poll flags/pipe/TCP/UDP/readiness/timeouts/HUP/NVAL/bounds")]
    if args.probe == "ioctl_probe":
        cases = [("ioctl_probe", build / "linker/ioctl_probe/eboot.bin", "cordial-ioctl-probe.log",
                  "PASS Android ioctl descriptor flags/pipe bytes/stream bytes/bounds/unsupported UDP")]
    if args.probe == "sockets_probe":
        cases = [("sockets_probe", build / "linker/sockets_probe/eboot.bin", "cordial-sockets-probe.log",
                  "PASS Android IPv4/IPv6 UDP/TCP/accept bounds/WAITALL/half-close/flags/ICMP errors")]
    if args.probe == "resolver_probe":
        cases = [("resolver_probe", build / "linker/resolver_probe/eboot.bin", "cordial-resolver-probe.log",
                  "PASS Android resolver IPv4/numeric/DNS/NXDOMAIN/four thread results and h_errno")]
    if args.probe == "dns_backend_probe":
        cases = [("dns_backend_probe", build / "linker/dns_backend_probe/eboot.bin", "cordial-dns-backend-probe.log",
                  "PASS native DNS numeric/configuration/real name lookup")]
    if args.probe == "wide_memory_probe":
        cases = [("wide_memory_probe", build / "linker/wide_memory_probe/eboot.bin", "cordial-wide-memory-probe.log",
                  "PASS Android 32-bit wide memory/search/length/signed comparisons/overlap/canaries; UTF-8 conversion verified")]
    if args.probe == "semaphores_probe":
        cases = [("semaphores_probe", build / "linker/semaphores_probe/eboot.bin", "cordial-semaphores-probe.log",
                  "PASS Android semaphores native blocking/512 tokens/trywait/overflow/ABI canaries; process sharing unsupported")]
    if args.probe == "process_control_probe":
        cases = [("process_control_probe", build / "linker/process_control_probe/eboot.bin", "cordial-process-control-probe.log",
                  "PASS Android native TIDs/identity syscalls/errno; futex compare mismatch; Orbis nice remains unsupported")]
    if args.probe == "block_io_probe":
        cases = [("block_io_probe", build / "linker/block_io_probe/eboot.bin", "cordial-block-io-probe.log",
                  "PASS Android fortified block I/O bounds/overflow/stream flags/position/canaries and native readback")]
    if args.probe == "random_probe":
        cases = [("random_probe", build / "linker/random_probe/eboot.bin", "cordial-random-probe.log",
                  "PASS Android rand/random reference sequences, seed boundaries and four-thread shared state; native errno isolated")]
    if args.probe == "scheduler_probe":
        cases = [("scheduler_probe", build / "linker/scheduler_probe/eboot.bin", "cordial-scheduler-probe.log",
                  "PASS Android sched_yield invokes native backend 1024 times across four threads; no fairness claim")]
    if args.probe == "detach_probe":
        cases = [("detach_probe", build / "linker/detach_probe/eboot.bin", "cordial-detach-probe.log",
                  "PASS Android parent/self/attribute detach, native state and TLS destructors; DSO retained")]
    if args.probe == "clocks_probe":
        cases = [("clocks_probe", build / "linker/clocks_probe/eboot.bin", "cordial-clocks-probe.log",
                  "PASS Android realtime/monotonic/coarse/process/thread clocks, sleep and cond deadline; no suspend clock claim")]
    if args.probe == "numbers_probe":
        cases = [("numbers_probe", build / "linker/numbers_probe/eboot.bin", "cordial-numbers-probe.log",
                  "PASS Android ASCII ctype/int domain and integer/float conversions; binary128 parsing verified")]
    if args.probe == "format_probe":
        cases = [("format_probe", build / "linker/format_probe/eboot.bin", "cordial-format-probe.log",
                  "PASS Android formatted output GP/SSE/stack/va_copy/stdio aliases/fortify bounds/concurrent files; binary128 rejected")]
    if args.probe == "window_probe":
        cases = [("window_probe", build / "linker/window_probe/eboot.bin", "cordial-window-probe.log",
                  "PASS Android native-window ownership/JNI lifetime/final release; no client startup")]
    if args.probe == "looper_probe":
        cases = [("looper_probe", build / "linker/looper_probe/eboot.bin", "cordial-looper-probe.log",
                  "PASS Android looper TLS/refcounts/poll/wake/FD callbacks/replacement/HUP/NVAL; four lifecycles without FD leaks")]
    if args.probe == "looper_backend_probe":
        cases = [("looper_backend_probe", build / "linker/looper_backend_probe/eboot.bin", "cordial-looper-backend.log",
                  "PASS native looper pipe/poll bytes/timeouts/thread wake/HUP/EOF/NVAL; no Android looper yet")]
    if args.probe == "epoll_probe":
        cases = [("epoll_probe", build / "linker/epoll_probe/eboot.bin", "cordial-epoll-probe.log",
                  "PASS Android epoll packed events/flags/errno/edge/oneshot/eventfd/close; shared provider")]
    if args.probe in ("timer_native_probe", "timer_epoll_probe"):
        cases = [(args.probe, build / f"linker/epoll/{args.probe}/eboot.bin", "cordial-timer-native.log",
                  "PASS native timer epoll level/oneshot/rearm/count/disarm/pending-close; internal backend" if args.probe == "timer_epoll_probe" else
                  "PASS native monotonic timer create/relative/absolute/periodic/count/read/poll/disarm/close; internal backend")]
    if args.probe == "epoll_native_probe":
        cases = [("epoll_native_probe", build / "linker/epoll/epoll_native_probe/eboot.bin", "cordial-epoll-native.log",
                  "PASS isolated native epoll levels/edges/oneshot/token/wake/timeout/close; no Android provider yet")]
    if args.probe == "kqueue_backend_probe":
        cases = [("kqueue_backend_probe", build / "linker/kqueue_backend_probe/eboot.bin", "cordial-kqueue-backend.log",
                  "PASS native kqueue read/write/level/edge/oneshot/close; no Android epoll yet")]
    if args.probe == "finalizers_probe":
        cases = [("finalizers_probe", build / "linker/finalizers_probe/eboot.bin", "cordial-finalizers-probe.log",
                  "PASS Android C++ finalizers DSO/LIFO/reentry/threads/dlclose/reload/native exit")]
    if args.probe == "stack_probe":
        cases = [("stack_probe", build / "linker/stack_probe/eboot.bin", "cordial-stack-probe.log",
                  "PASS compiler-protected Android global guard/import/identity/stability; no TLS guard claim")]
    if args.probe == "jump_probe":
        cases = [("jump_probe", build / "linker/jump_probe/eboot.bin", "cordial-jump-probe.log",
                  "PASS NDK jumps/registers/stack/values/canaries/mask save and no-save; client NOT started")]
    if args.probe == "signal_probe":
        cases = [("signal_probe", build / "linker/signal_probe/eboot.bin", "cordial-signal-probe.log",
                  "PASS native signal mask query/block/readback/restore; no signal delivered")]
    if args.probe == "codec_probe":
        cases = [("codec_probe", build / "codec/codec_probe/eboot.bin", "cordial-codec-probe.log",
                  "PASS NDK MediaCodec H264 exact YUV/PTS/EOS/flush/restart; client NOT started")]
    if args.probe == "codec_backend_probe":
        cases = [("codec_backend_probe", build / "codec/codec_backend_probe/eboot.bin", "cordial-codec-backend.log",
                  "PASS native H264 decode/two-frame exact YUV/flush/reuse; client NOT started")]
    if args.probe == "stdio_probe":
        cases = [("stdio_probe", build / "linker/stdio_probe/eboot.bin", "cordial-stdio-probe.log",
                  "PASS Android stdio streams/data/seek/EOF/errors/descriptor ownership; formatted output tested separately")]
    if args.probe == "egl_probe":
        cases = [("egl_probe", build / "graphics/egl_probe/eboot.bin", "cordial-egl-probe.log",
                  "PASS Android EGL window/context/deferred deletion/GPU; client NOT started")]
    if args.probe == "renderbuffer_probe":
        cases = [("renderbuffer_probe", build / "graphics/renderbuffer_probe/eboot.bin", "cordial-renderbuffer-probe.log",
                  "PASS shared renderbuffer color/depth/stencil GPU/sharing/lifetime/RGB/mip-upload/generation/GPU-base")]
    if args.probe == "gl_probe":
        cases = [("gl_probe", build / "graphics/gl_probe/eboot.bin", "cordial-gl-probe.log",
                  "PASS Android GLES shader/triangle/two-frame GPU pixels/canaries; client NOT started")]
    requested = [case[0] for case in cases if not args.probe or case[0] == args.probe]
    emulator_hash = hashlib.sha256(emulator.read_bytes()).hexdigest()
    def checkpoint():
        report = dict(loader_fixture=args.loader_fixture, emulator=str(emulator), client_external_data=args.client_external_data,
                      client_horse_trials_profile=args.client_horse_trials_profile,
                      emulator_sha256=emulator_hash, physical_ps4_tested=False, client_gl_diagnostic=args.client_gl_diagnostic, client_android_api_diagnostic=args.client_android_api_diagnostic, client_cordial_identity_diagnostic=args.client_cordial_identity_diagnostic,
                      integer_uniform_varying_control=args.integer_uniform_varying_control, requested_probes=requested, stack_corruption_requested=args.stack_corrupt, fd_readonly_requested=args.fd_readonly,
                      completed=len(results) == len(requested),
                      results=results)
        temporary = run / "results.json.tmp"
        temporary.write_text(json.dumps(report, indent=2) + "\n")
        temporary.replace(run / "results.json")
    # Keep measured probes even if a later emulator launch or the parent stops.
    checkpoint()
    print(run / "results.json", flush=True)
    for name, binary, log_name, marker in cases:
        if args.probe and args.probe != name:
            continue
        stage = run / name
        stage.mkdir()
        shutil.copy2(binary, stage / "eboot.bin")
        shutil.copytree(modules, stage / "sce_module")
        if name == "shader_pair_probe":
            if args.shader_pair_capture:
                (stage / "capture-compiler").write_bytes(b"1\n")
            for source, target in zip(args.shader_pair, ("replay.vert", "replay.frag")):
                destination = stage / target
                shutil.copyfile(source, destination)
                destination.chmod(0o600)

        if name == "loader_probe":
            fixture = "libcordial_guest_android.so" if args.loader_fixture == "android" else "libcordial_guest.so"
            shutil.copy2(build / "linker" / fixture, stage / "libcordial_guest.so")
        if name == "asset_audit":
            shutil.copy2(build / "linker/libcordial_asset_audit.so", stage)
            shutil.copy2(args.client_apk.resolve(strict=True), stage / "assets.apk")
            subprocess.run([sys.executable, str(Path(__file__).parent / "runtime/asset-manifest.py"),
                            str(stage / "assets.apk"), str(stage / "assets.manifest")], check=True)
        if name == "messages_probe":
            shutil.copy2(build / "linker/libcordial_messages_guest.so", stage)
        if name == "auxiliary_probe":
            shutil.copy2(build / "linker/libcordial_auxiliary_guest.so", stage)
        if name == "directories_probe":
            shutil.copy2(build / "linker/libcordial_directories_guest.so", stage)
        if name == "descriptors_probe":
            shutil.copy2(build / "linker/libcordial_descriptors_guest.so", stage)
            if args.fd_readonly:
                (stage / "fd-readonly").write_text("exact EBADF test\n")
        if name == "error_strings_probe":
            shutil.copy2(build / "linker/libcordial_error_strings_guest.so", stage)
        if name == "integer_vertex_probe" and args.integer_uniform_varying_control:
            (stage / "cordial-uniform-varying-control").write_text("1\n")
        if name == "addrinfo_probe":
            shutil.copy2(build / "linker/libcordial_addrinfo_guest.so", stage)
        if name == "poll_probe":
            shutil.copy2(build / "linker/libcordial_poll_guest.so", stage)
        if name == "ioctl_probe":
            shutil.copy2(build / "linker/libcordial_ioctl_guest.so", stage)
        if name == "sockets_probe":
            shutil.copy2(build / "linker/libcordial_sockets_guest.so", stage)
        if name == "resolver_probe":
            shutil.copy2(build / "linker/libcordial_resolver_guest.so", stage)
        if name == "wide_memory_probe":
            shutil.copy2(build / "linker/libcordial_wide_memory_guest.so", stage)
        if name == "semaphores_probe":
            shutil.copy2(build / "linker/libcordial_semaphores_guest.so", stage)
        if name == "process_control_probe":
            shutil.copy2(build / "linker/libcordial_process_control_guest.so", stage)
        if name == "block_io_probe":
            shutil.copy2(build / "linker/libcordial_block_io_guest.so", stage)
        if name == "random_probe":
            shutil.copy2(build / "linker/libcordial_random_guest.so", stage)
        if name == "scheduler_probe":
            shutil.copy2(build / "linker/libcordial_scheduler_guest.so", stage)
        if name == "detach_probe":
            shutil.copy2(build / "linker/libcordial_detach_guest.so", stage)
        if name == "clocks_probe":
            shutil.copy2(build / "linker/libcordial_clocks_guest.so", stage)
        if name == "numbers_probe":
            shutil.copy2(build / "linker/libcordial_numbers_guest.so", stage)
        if name == "event_counter_probe":
            shutil.copy2(build / "linker/libcordial_event_counter_guest.so", stage)
        if name == "realpath_probe":
            shutil.copy2(build / "linker/libcordial_realpath_guest.so", stage)
        if name == "file_times_probe":
            shutil.copy2(build / "linker/libcordial_file_times_guest.so", stage)
        if name == "inet_probe":
            (stage / "interface-reference.txt").write_text("".join(f"{index} {interface}\n" for index, interface in socket.if_nameindex()))
            shutil.copy2(build / "linker/libcordial_inet_guest.so", stage)
        if name == "socketpairs_probe":
            shutil.copy2(build / "linker/libcordial_socketpairs_guest.so", stage)
        if name == "terminals_probe":
            shutil.copy2(build / "linker/libcordial_terminals_guest.so", stage)
        if name == "signals_probe":
            shutil.copy2(build / "linker/libcordial_signals_guest.so", stage)
        if name == "scan_probe":
            shutil.copy2(build / "linker/libcordial_scan_guest.so", stage)
            shutil.copy2(build / "linker/libcordial_scan_legacy_guest.so", stage)
        if name == "format_probe":
            shutil.copy2(build / "linker/libcordial_format_guest.so", stage)
            shutil.copy2(build / "linker/libcordial_format_legacy_guest.so", stage)
        if name == "window_probe":
            shutil.copy2(build / "linker/libcordial_window_guest.so", stage)
            shutil.copy2(build / "graphics/libcordial_egl_guest.so", stage)
        if name == "looper_probe":
            shutil.copy2(build / "linker/libcordial_looper_guest.so", stage)
        if name in ("timer_native_probe", "epoll_probe") and args.timer_drop_interval:
            (stage / "timer-drop-interval").write_text("1\n")
        if name == "auxiliary_probe" and args.properties_empty:
            (stage / "properties-empty").write_text("1\n")
        if name == "epoll_probe":
            shutil.copy2(build / "linker/libcordial_epoll_guest.so", stage)
            if args.epoll_bad_data:
                (stage / "epoll-bad-data").write_text("1\n")
        if name == "epoll_native_probe" and args.epoll_force_level:
            (stage / "epoll-force-level").write_text("1\n")
        if name == "finalizers_probe":
            if args.immediate_exit is not None:
                (stage / "immediate-exit").write_text(f"{args.immediate_exit} {int(args.exit_finalizers_control)}\n")
                marker=f"BEGIN Android immediate exit status={args.immediate_exit}"
            for variant in ("a", "b"):
                shutil.copy2(build / f"linker/libcordial_finalizers_{variant}.so", stage)
        if name == "stack_probe":
            shutil.copy2(build / "linker/libcordial_stack_guest.so", stage)
            if args.stack_corrupt:
                (stage / "stack-corrupt").write_text("deliberate test corruption\n")
        if name == "jump_probe":
            shutil.copy2(build / "linker/libcordial_jump_guest.so", stage)
        if name == "stdio_probe":
            shutil.copy2(build / "linker/libcordial_stdio_guest.so", stage)
            shutil.copy2(build / "linker/libcordial_stdio_legacy_guest.so", stage)
        if name == "egl_probe":
            shutil.copy2(build / "graphics/libcordial_egl_guest.so", stage)
        if name == "renderbuffer_probe":
            shutil.copy2(build / "graphics/libcordial_renderbuffer_guest.so", stage)
            if args.mipmap_nearest_level:
                (stage / "mipmap-nearest-level").write_text("1\n")
            if args.mipmap_stale_capture:
                (stage / "mipmap-stale-capture").write_text("1\n")
            if args.mipmap_skip_generation:
                (stage / "mipmap-skip-generation").write_text("1\n")
            if args.mipmap_clamp_base:
                (stage / "mipmap-clamp-base").write_text("1\n")
            if args.renderbuffer_break_alpha:
                (stage / "renderbuffer-break-alpha").write_text("1\n")
            if args.renderbuffer_ignore_depth:
                (stage / "renderbuffer-ignore-depth").write_text("1\n")
            if args.renderbuffer_ignore_stencil:
                (stage / "renderbuffer-ignore-stencil").write_text("1\n")
            if args.renderbuffer_skip_clear:
                (stage / "renderbuffer-skip-clear").write_text("1\n")
        if name == "gl_probe":
            shutil.copy2(args.gl_guest.resolve(strict=True) if args.gl_guest else build / "graphics/libcordial_gl_guest.so", stage / "libcordial_gl_guest.so")
        if name == "codec_probe":
            shutil.copy2(build / "codec/libcordial_codec_guest.so", stage)
        if name == "media_probe":
            shutil.copy2(build / "linker/libcordial_media_guest.so", stage)
        if name == "dl_probe":
            shutil.copy2(build / "linker/libcordial_dl_guest.so", stage)
            shutil.copy2(build / "linker/libcordial_dl_next.so", stage)
            shutil.copy2(build / "linker/libcordial_dl_decoy.so", stage)
        if name == "log_probe":
            shutil.copy2(build / "linker/libcordial_log_guest.so", stage / "libcordial_log_guest.so")
        if name == "android_probe":
            shutil.copy2(build / "linker/libcordial_android_guest.so", stage)
            shutil.copy2(build / "linker/cordial-assets.apk", stage)
        if name == "client_probe":
            shutil.copy2(args.client_library.resolve(strict=True), stage / "libroblox.so")
            if args.client_webbridge:(stage / "client-webbridge").write_text("1\n")
            if args.client_jni_call_trace:(stage / "client-jni-call-trace").write_text("1\n")
            if args.client_tls_trace:(stage / "client-tls-trace").write_text("1\n")
            if args.client_file_trace:(stage / "client-file-trace").write_text("1\n")
            if args.client_control:(stage / "client-control").write_text("1\n")
            if args.client_pad:
                (stage / "client-pad").write_text("1\n")
                if args.client_horse_trials_profile:
                    (stage / "client-direct-pad").touch(mode=0o600)
            if args.client_text_roundtrip_test:(stage / "client-text-roundtrip-test").write_text("1\n")
            if args.client_text_dialog_test:(stage / "client-text-dialog-test").write_text("1\n")
            if args.client_input_click_test:(stage / "client-input-click-test").write_text("1\n")
            if args.client_cordial_identity_diagnostic:
                ram_kb=int(next(line.split()[1] for line in Path("/proc/meminfo").read_text().splitlines() if line.startswith("MemTotal:")))
                (stage / "client-cordial-identity-diagnostic").write_text(f"{args.client_cordial_identity_diagnostic} {ram_kb//1024}\n")
            if args.client_android_api_diagnostic:(stage / "client-android-api-diagnostic").write_text(str(args.client_android_api_diagnostic)+"\n")
            if args.client_activity:(stage / "client-observation-seconds").write_text(str(args.client_observation_seconds)+"\n")
            if args.client_frame_profile:(stage / "client-frame-profile").write_text("1\n")
            if args.client_native_allocation_profile:(stage / "client-native-allocation-profile").write_text("1\n")
            if args.client_direct_memory:(stage / "client-direct-memory").write_text("1\n")
            if args.client_gl_diagnostic:(stage / "client-gl-diagnostic").write_text("2\n" if args.client_gl_diagnostic=="gles3-integer-conversions" else "1\n" if args.client_gl_diagnostic=="gles3" else "0\n")
            if args.client_gl_integer_compatibility:(stage / "client-gl-integer-compatibility").write_text("1\n")
            if args.client_gl_guarded_dispatch:(stage / "client-gl-guarded-dispatch").write_text("1\n")
            if args.client_gl_version_diagnostic:(stage / "client-gl-version-diagnostic").write_text("1\n")
            if args.client_jni_onload:(stage / "client-jni-onload").write_text("1\n")
            if args.client_activity:
                (stage / "client-activity").write_text("1\n")
                shutil.copy2(args.client_apk.resolve(strict=True), stage / "assets.apk")
                assets = stage_assets(stage / "assets.apk", stage / "assets")
                (stage / "assets.manifest").write_text(json.dumps(assets, sort_keys=True))
                if args.client_settings:
                    body=args.client_settings.resolve(strict=True).read_bytes()
                    if len(body)>8*1024*1024 or not isinstance(json.loads(body).get("applicationSettings"),dict):
                        raise ValueError("client settings must contain applicationSettings within 8 MiB")
                    (stage / "client-settings.json").write_bytes(body)
                    shutil.copy2(Path(__file__).resolve().parents[2] / "docs/traces/native-flag-names.txt",stage / "native-flag-names.txt")
        if name == "mutex_probe":
            shutil.copy2(build / "linker/libcordial_mutex_guest.so", stage)
        if name == "tls_probe":
            for mode in ("emulated", "native"):
                shutil.copy2(build / f"linker/libcordial_tls_{mode}.so", stage)
        profile = stage / "profile"
        if session_directory is not None:
            stage.chmod(0o700)
            data_directory = profile / "shadPS4/data"
            data_directory.mkdir(parents=True, mode=0o700)
            (data_directory / "cordial-session").symlink_to(session_directory, target_is_directory=True)
            (stage / "client-session").write_text("1\n")

        profile.mkdir(mode=0o700, exist_ok=True)
        profile.chmod(0o700)
        if name == "client_probe" and args.client_activity:
            cert = stage / "assets/ssl/cacert.pem"
            if not cert.is_file():
                raise ValueError("Activity startup requires APK CA bundle")
            cert_target = profile / "shadPS4/data/cordial-activity/exe/cacert.pem"
            cert_target.parent.mkdir(parents=True)
            shutil.copy2(cert, cert_target)
            if args.client_runtime_timing:
                (profile / "shadPS4/data/cordial-runtime-timing").touch(mode=0o600)

        if name == "client_probe" and args.client_horse_trials_profile:
            data = profile / "shadPS4/data"
            for setting in (
                "upload-pages-large", "pack-typed", "pack-skip-prefix-zero",
                "gpu-packed-recycle", "native-vertex-fetch", "gpu-packed-cache",
                "profile-uniform-detail", "texture-cache-128", "texture-sampler-variants",
                "texture-owned-transitions", "frame-pipeline", "defer-flip",
                "snapshot-pool", "cpu-packed-recycle", "cpu-packed-96m", "cpu-packed-page-pool",
                "gpu-packed-fit", "index-range-cache", "batch-policy-poll",
            ):
                (data / f"cordial-{setting}").touch(mode=0o600)
            if horse_trials_frame_times_only:
                (data / "cordial-frame-times-only").touch(mode=0o600)
        if name == "client_probe" and args.client_external_data:
            data = profile / "shadPS4/data"
            bundle = data / "robdux/clients/staged-test"
            bundle.mkdir(parents=True)
            for entry in ("libroblox.so", "assets.apk", "assets", "client-settings.json",
                          "native-flag-names.txt", "client-cordial-identity-diagnostic"):
                shutil.move(str(stage / entry), bundle / entry)
            (data / "robdux-active-client").write_text("staged-test\n")

        if name == "realpath_probe":
            fixture=profile/"shadPS4/data/realpath-fixture"
            (fixture/"d/sub").mkdir(parents=True)
            (fixture/"file").write_bytes(b"payload")
            for entry,target in {"link":"d/sub","broken":"missing","loopa":"loopb","loopb":"loopa"}.items():
                (fixture/entry).symlink_to(target)
        if name == "directories_probe":
            fixture = profile / "shadPS4/data/entries"
            fixture.mkdir(parents=True)
            for i in range(400):
                (fixture / f"f{i:03}").touch()
            (fixture / ("x" * 255)).touch()
            (fixture / "sub").mkdir()
            (fixture / "link").symlink_to("f000")
            (fixture / "broken").symlink_to("absent")

        if name == "descriptors_probe":
            fixture=profile/"shadPS4/data/lstat-fixture"
            fixture.mkdir(parents=True)
            (fixture/"file").write_bytes(b"payload-bytes")
            (fixture/"file").chmod(0o600)
            (fixture/"dir").mkdir(mode=0o700)
            links={"link":"file","broken":"missing","dirlink":"dir","chain":"link"}
            for entry,target in links.items():
                (fixture/entry).symlink_to(target)
            manifest={"payload_sha256":hashlib.sha256((fixture/"file").read_bytes()).hexdigest(),
                      "links":{entry:os.readlink(fixture/entry) for entry in links}}
            (stage/"lstat-fixture.manifest").write_text(json.dumps(manifest,sort_keys=True))

        if (renderdoc or args.vulkan_validation or args.emulator_present_mode or args.emulator_vblank_hz or name in ("integer_vertex_probe", "gl_probe", "egl_probe", "window_probe", "renderbuffer_probe") or (name=="client_probe" and args.client_gl_diagnostic)):
            # Match the existing ScummVM GPU readback runner for this pinned emulator.
            config_path = profile / "shadPS4/config.json"
            config_path.parent.mkdir(parents=True, exist_ok=True)
            config={"GPU": {"readbacks_mode": 2}}
            if args.emulator_vblank_hz:
                config["GPU"]["vblank_frequency"]=args.emulator_vblank_hz
            if args.emulator_present_mode:
                config["GPU"]["present_mode"]=args.emulator_present_mode
            if args.vulkan_validation:
                config["Vulkan"]={"vkvalidation_enabled": True, "vkvalidation_core_enabled": True}
            if renderdoc:
                config.setdefault("Vulkan", {})["renderdoc_enabled"] = True
            config_path.write_text(json.dumps(config))
        # e3ce810 asks about migrating saves whenever it creates user 1000,
        # even in an empty profile. Precreate only our empty test-user folders.
        for user in range(1000, 1004):
            for directory in ("savedata", "trophy", "inputs"):
                (profile / "shadPS4/home" / str(user) / directory).mkdir(parents=True)
        video_driver = os.environ.get("SDL_VIDEODRIVER", "wayland") if args.visible else "x11"
        env = dict(os.environ, SDL_VIDEODRIVER=video_driver,
                   XDG_DATA_HOME=str(profile), XDG_CONFIG_HOME=str(stage / "config"),
                   XDG_CACHE_HOME=str(stage / "cache"))
        if args.emulator_videoout_timing:
            env["CORDIAL_VIDEOOUT_TIMING"]="1"
        if renderdoc:
            # No global layer registration or LD_PRELOAD. Load through shad's API,
            # then let Vulkan discover the same library in this private profile.
            layers = stage / "renderdoc-layers"
            layers.mkdir(mode=0o700)
            (layers / "renderdoc.json").write_text(json.dumps({
                "file_format_version": "1.0.0", "layer": {
                    "name": "VK_LAYER_RENDERDOC_Capture", "type": "GLOBAL",
                    "library_path": str(renderdoc), "api_version": "1.3.0",
                    "implementation_version": "1", "description": "Isolated capture",
                    "functions": {
                        "vkGetInstanceProcAddr": "VK_LAYER_RENDERDOC_CaptureGetInstanceProcAddr",
                        "vkGetDeviceProcAddr": "VK_LAYER_RENDERDOC_CaptureGetDeviceProcAddr"}}}))
            env["LD_LIBRARY_PATH"] = str(renderdoc.parent) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
            env["VK_ADD_LAYER_PATH"] = str(layers)
            env["VK_INSTANCE_LAYERS"] = "VK_LAYER_RENDERDOC_Capture" + (":" + env["VK_INSTANCE_LAYERS"] if env.get("VK_INSTANCE_LAYERS") else "")
        command = ([] if args.visible else ["xvfb-run", "-a"]) + [str(emulator), "--", str(stage / "eboot.bin")]
        if name == "descriptors_probe":
            stats = os.statvfs(stage)
            # Only flags representable by the native BSD adapter are compared.
            flags = stats.f_flag & (1 | 2 | 8 | 16 | 0x400 | 0x2000)
            (stage / "statvfs-reference.txt").write_text(" ".join(map(str, (
                stats.f_bsize, stats.f_frsize, stats.f_blocks, stats.f_files,
                stats.f_fsid, flags, stats.f_namemax))) + "\n")
        guest_log = profile / "shadPS4/data" / log_name
        def observe():
            guest, valid = read_guest_log(guest_log)
            if not valid:
                return False
            host = (stage / "emulator.log").read_text(errors="replace")
            for path in (profile / "shadPS4/log").glob("*.txt"):
                host += path.read_text(errors="replace")
            if args.immediate_exit is not None:
                complete = marker in guest and process.poll() == args.immediate_exit % 256
                buffered = profile / "shadPS4/data/cordial-unflushed.txt"
                complete = complete and buffered.exists() and buffered.read_bytes() == b""
            else:
                complete = marker in guest and "Exiting with status code 0" in host
                if name == "client_probe" and args.client_activity:
                    complete = complete and "END client Activity teardown" in guest and "END guest process finalizers" in guest
            return complete and "FAIL" not in guest

        observed = False
        host_identity = None
        lock_readbacks = []
        lock_baseline = None
        cleanup_requested = False
        firefox_process = None
        firefox_output = None
        if args.firefox_webbridge:
            web_directory = profile / "shadPS4/data/cordial-web"
            web_directory.mkdir(parents=True, mode=0o700, exist_ok=True)
            web_directory.chmod(0o700)
            firefox_output = (stage / "firefox.log").open("w")
            (stage / "firefox.log").chmod(0o600)
            firefox_process = subprocess.Popen([sys.executable, str(Path(__file__).parent / "firefox/start.py"), "--directory", str(web_directory)], stdout=firefox_output, stderr=subprocess.STDOUT, start_new_session=True)
            browser_deadline = time.monotonic()+45
            while not (web_directory / "browser-ready").exists():
                if firefox_process.poll() is not None or time.monotonic()>=browser_deadline:
                    stop_process_group(firefox_process);firefox_output.close()
                    raise RuntimeError("Firefox verifier did not connect; inspect private firefox.log")
                time.sleep(.1)
        with (stage / "emulator.log").open("w") as output:
            process = subprocess.Popen(command, env=env, stdout=output,
                                       stderr=subprocess.STDOUT, start_new_session=True, umask=0o077 if session_directory else -1)
            deadline = time.monotonic() + args.timeout_seconds
            try:
                while time.monotonic() < deadline:
                    if name=="descriptors_probe" and host_identity is None:
                        host_identity=emulator_identity(process.pid,emulator)
                    if name=="descriptors_probe" and host_identity and guest_log.exists():
                        requests=re.findall(r'^LOCK_CHECK seq=(\d+) delta_kib=(\d+)$',guest_log.read_text(errors="replace"),re.MULTILINE)
                        for seq_text,delta_text in requests[len(lock_readbacks):]:
                            seq,delta=int(seq_text),int(delta_text)
                            status=Path('/proc')/str(host_identity['pid'])/'status'
                            actual=int(re.search(r'^VmLck:\s+(\d+) kB$',status.read_text(),re.MULTILINE)[1])
                            if lock_baseline is None:lock_baseline=actual
                            verified=seq==len(lock_readbacks)+1 and actual==lock_baseline+delta
                            lock_readbacks.append(dict(sequence=seq,delta_kib=delta,baseline_kib=lock_baseline,actual_kib=actual,verified=verified))
                            ack=guest_log.parent/'cordial-lock-ack'
                            temporary=ack.with_suffix('.tmp');temporary.write_text(f"{seq} {0 if verified else -1}\n");temporary.replace(ack)
                    observed = observe()
                    if observed or process.poll() is not None:
                        break
                    if guest_log.exists() and "FAIL" in guest_log.read_text(errors="replace"):
                        break
                    time.sleep(0.1)
            finally:
                # shadPS4 e3ce810 reports guest exit(0) through a fatal-error
                # dialog, which can keep Xvfb alive. Stop only our process group
                # after observing the result, or after the bounded deadline.
                cleanup_requested, cleanup_forced, cleanup_complete = stop_process_group(process)
                if firefox_process is not None:
                    stop_process_group(firefox_process);firefox_output.close()
        passed = (observed or (not cleanup_requested and observe())) and cleanup_complete
        compiler_capture = None
        if name == "shader_pair_probe" and args.shader_pair_capture:
            compiler_capture = {}
            for filename in ("replay-vertex.spv", "replay-fragment.spv", "replay-vertex.psbc", "replay-fragment.psbc"):
                artifact = profile / "shadPS4/data" / filename
                if artifact.is_file():
                    artifact.chmod(0o600)
                    size = artifact.stat().st_size
                    digest = hashlib.sha256(artifact.read_bytes()).hexdigest() if 0 < size <= 4*1024*1024 else None
                    compiler_capture[filename] = dict(bytes=size, sha256=digest)
            passed = passed and len(compiler_capture) == 4 and all(0 < item["bytes"] <= 4*1024*1024 for item in compiler_capture.values())
        identity_verified = None
        if name=="descriptors_probe":
            identity_verified=identity_matches(guest_log.read_text(errors="replace") if guest_log.exists() else "",host_identity)
            passed=passed and identity_verified
            if guest_log.exists() and 'LOCK_CHECK' in guest_log.read_text(errors="replace"):
                passed=passed and len(lock_readbacks)==20 and all(x['verified'] for x in lock_readbacks)
        guest_text, guest_log_utf8_valid = read_guest_log(guest_log)
        passed = passed and guest_log_utf8_valid
        engine_logs=""
        if name=="client_probe" and args.client_activity:
            for engine_log in (profile/"shadPS4/data/cordial-activity/appData/logs").glob("*last.log"):
                engine_logs+=engine_log.read_text(errors="replace")
        results.append(dict(probe=name, diagnostic_only=bool(args.client_gl_diagnostic), client_android_api_diagnostic=args.client_android_api_diagnostic, client_cordial_identity_diagnostic=args.client_cordial_identity_diagnostic,
                            gl_diagnostic=gl_diagnostic_evidence(guest_log.parent) if args.client_gl_diagnostic else None, guest_pass=passed, guest_log_utf8_valid=guest_log_utf8_valid,
                            engine_graphics_context_created=("Initialized EGL context" in engine_logs) if name=="client_probe" else None,
                            engine_gles3_required=("OpenGL ES 3.0 support or higher required" in engine_logs) if name=="client_probe" else None,
                            rendered_frame_verified=False if name=="client_probe" else None,
                            engine_post_settings_returned=("END client Activity callback nativePostClientSettingsLoadedInitialization3" in guest_text) if name=="client_probe" else None,
                            engine_global_init_returned=("END client Activity callback nativeGameGlobalInit" in guest_text) if name=="client_probe" else None,
                            engine_update_adapter_returned=("END client Activity callback nativeUpdateAdapterInit" in guest_text) if name=="client_probe" else None,
                            immediate_exit_status=args.immediate_exit, exit_finalizers_control=args.exit_finalizers_control,
                            host_process_identity=host_identity, identity_matches_host=identity_verified,
                            lock_readbacks=lock_readbacks or None,
                            gpu_readbacks_mode=2 if (name in ("integer_vertex_probe", "gl_probe", "egl_probe", "window_probe", "renderbuffer_probe") or (name=="client_probe" and args.client_gl_diagnostic)) else None,
                            client_started=False if name=="asset_audit" and passed else None,
                            client_activity_requested=args.client_activity if name=="client_probe" else None,
                            activity_init_entered=("BEGIN client Activity initializeNativeCode" in guest_text) if name=="client_probe" else None,
                            activity_init_returned=("END client Activity initializeNativeCode handle=" in guest_text) if name=="client_probe" else None,
                            activity_surface_delivered=("PASS client Activity lifecycle and Surface delivered" in guest_text) if name=="client_probe" else None,
                            timeout_seconds=args.timeout_seconds,
                            runtime_timing_requested=args.client_runtime_timing if name=="client_probe" else None,
                            frame_profile_requested=args.client_frame_profile if name=="client_probe" else None,
                            native_allocation_profile_requested=args.client_native_allocation_profile if name=="client_probe" else None,
                            direct_memory_requested=args.client_direct_memory if name=="client_probe" else None,
                            engine_init_params_returned=("END client engine InitParams" in guest_text) if name=="client_probe" else None,
                            engine_bridge_init_entered=("BEGIN client Activity callback nativeAppBridgeV2InitWithParams" in guest_text) if name=="client_probe" else None,
                            engine_bridge_init_returned=("END client Activity callback nativeAppBridgeV2InitWithParams" in guest_text) if name=="client_probe" else None,
                            engine_lua_started=("END client Activity callback nativeAppBridgeStartLuaAppDM" in guest_text) if name=="client_probe" else None,
                            engine_scheduler_foregrounded=("END client Activity callback setTaskSchedulerBackgroundMode" in guest_text) if name=="client_probe" else None,
                            engine_appbridge_entered=("BEGIN client engine AppBridge start" in guest_text) if name=="client_probe" else None,
                            engine_appbridge_returned=("END client engine AppBridge start" in guest_text) if name=="client_probe" else None,
                            engine_asset_manager_initialized=("END client engine asset-manager initialization" in guest_text) if name=="client_probe" else None,
                            guest_finalizers_completed=("END guest process finalizers" in guest_text) if name=="client_probe" else None,
                            activity_teardown_entered=("BEGIN client Activity teardown" in guest_text) if name=="client_probe" else None,
                            activity_teardown_completed=("END client Activity teardown" in guest_text) if name=="client_probe" else None,
                            activity_observation_completed=("END client main looper observation" in guest_text) if name=="client_probe" else None,
                            egl_presentations_advanced=("OBSERVED client EGL presentations;" in guest_text) if name=="client_probe" else None,
                            client_jni_requested=args.client_jni_onload if name=="client_probe" else None,
                            client_load_completed=("PASS client relocation and constructors returned" in guest_text) if name=="client_probe" else None,
                            jni_onload_entered=("BEGIN client JNI_OnLoad" in guest_text) if name=="client_probe" else None,
                            jni_onload_returned=("END client JNI_OnLoad version=" in guest_text) if name=="client_probe" else None,
                            gameplay_verified=False if name=="client_probe" else None,
                            shader_pair_capture_requested=args.shader_pair_capture,
                            compiler_capture=compiler_capture,
                            renderdoc_library_sha256=renderdoc_hash,
                            emulator_exit=process.returncode,
                            cleanup_requested=cleanup_requested,
                            cleanup_forced=cleanup_forced, cleanup_complete=cleanup_complete,
                            observed_before_cleanup=observed,
                            eboot_sha256=hashlib.sha256((stage / "eboot.bin").read_bytes()).hexdigest(),
                            external_client_data={path.relative_to(bundle).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                                                  for path in sorted(bundle.rglob("*")) if path.is_file()}
                                                 if name == "client_probe" and args.client_external_data else None,
                            guest_libraries={path.name: hashlib.sha256(path.read_bytes()).hexdigest()
                                             for path in sorted(stage.glob("*.so"))},
                            webbridge_requested=args.client_webbridge, firefox_requested=args.firefox_webbridge, client_pad_requested=args.client_pad, vulkan_validation_requested=args.vulkan_validation, emulator_present_mode=args.emulator_present_mode, emulator_vblank_hz=args.emulator_vblank_hz, emulator_videoout_timing=args.emulator_videoout_timing, client_control_requested=args.client_control, client_file_trace_requested=args.client_file_trace, client_tls_trace_requested=args.client_tls_trace, client_jni_call_trace_requested=args.client_jni_call_trace, synthetic_click_requested=args.client_input_click_test, text_dialog_test_requested=args.client_text_dialog_test, text_roundtrip_test_requested=args.client_text_roundtrip_test, visible=args.visible,
                            staged_data={path.name: hashlib.sha256(path.read_bytes()).hexdigest()
                                         for path in sorted([*stage.glob("*.apk"), *stage.glob("*.manifest"), *stage.glob("cordial-uniform-varying-control"), *stage.glob("stack-corrupt"), *stage.glob("fd-readonly"), *stage.glob("client-jni-onload"), *stage.glob("client-activity"), *stage.glob("client-direct-memory"), *stage.glob("client-native-allocation-profile"), *stage.glob("client-frame-profile"), *stage.glob("client-gl-diagnostic"), *stage.glob("client-gl-integer-compatibility"), *stage.glob("client-gl-guarded-dispatch"), *stage.glob("client-gl-version-diagnostic"), *stage.glob("client-observation-seconds"), *stage.glob("client-android-api-diagnostic"), *stage.glob("client-cordial-identity-diagnostic"), *stage.glob("client-pad"), *stage.glob("client-direct-pad"), *stage.glob("client-control"), *stage.glob("client-file-trace"), *stage.glob("client-tls-trace"), *stage.glob("client-jni-call-trace"), *stage.glob("client-webbridge"), *stage.glob("client-text-dialog-test"), *stage.glob("client-text-roundtrip-test"), *stage.glob("client-input-click-test"), *stage.glob("client-settings.json"), *stage.glob("native-flag-names.txt"), *stage.glob("immediate-exit"), *stage.glob("epoll-force-level"), *stage.glob("epoll-bad-data"), *stage.glob("timer-drop-interval"), *stage.glob("properties-empty"), *stage.glob("renderbuffer-skip-clear"), *stage.glob("mipmap-nearest-level"), *stage.glob("mipmap-stale-capture"), *stage.glob("mipmap-skip-generation"), *stage.glob("mipmap-clamp-base"), *stage.glob("renderbuffer-break-alpha"), *stage.glob("renderbuffer-ignore-depth"), *stage.glob("renderbuffer-ignore-stencil")])},
                            log=str(guest_log), command=command))
        checkpoint()
        label="DIAGNOSTIC ONLY " if args.client_gl_diagnostic else ""
        print(f"{name}: {label}{'PASS' if passed else 'FAIL'} (emulator exit {process.returncode})",
              flush=True)
    print(run / "results.json")
    return 0 if all(item["guest_pass"] for item in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
