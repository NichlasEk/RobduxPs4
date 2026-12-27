#pragma once
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
int cordial_gl_start(FILE* log);
typedef enum { CORDIAL_FRAMES_STANDARD, CORDIAL_FRAMES_FAST, CORDIAL_FRAMES_FAST_PLUS } CordialFrameMode;
void cordial_gl_game_frames(CordialFrameMode mode);
void cordial_gl_startup_progress(int enabled,int session_cache);
int cordial_gl_disk_shader_cache(int enabled);
void cordial_gl_loading_bound(void);
void cordial_gl_integer_compatibility(int enabled); /* Production shader dialect only; does not enable API tracing. */
void cordial_gl_guarded_dispatch(int enabled); /* Preserve frame/resource ownership without diagnostic I/O. */
void cordial_gl_version_diagnostic(int enabled); /* Replay GLES3 query values only; no conformance claim or tracing. */
int cordial_gl_stop(void);
int cordial_gl_geometry(int* width,int* height);
int cordial_gl_bind(int active);
int cordial_gl_reset(void);
int cordial_gl_present(void);
int cordial_gl_defer_flip(int enabled); /* Internal experiment; drains on mode change. */
int cordial_gl_defer_flip_state(void); /* Native swapchain mode; -1 if unavailable. */
int cordial_gl_pipeline(int enabled); /* Internal opt-in; ordered drain on mode changes. */
int cordial_gl_overlap_probe(FILE*,void (*draw)(unsigned,unsigned,unsigned)); /* Standalone fixture, no game policy change. */
int cordial_gl_read_frame(void*,size_t);
/* Internal probe: wait before resource mutation; not a public GLES sync API. */
int cordial_gl_dispatch_cache(int enabled); /* Internal A/B control; returns prior policy. */
int cordial_gl_submit_pending(void);
int cordial_gl_wait_pending(unsigned long long timeout); /* 0 complete, 1 timeout, -1 error */
unsigned cordial_gl_present_count(void);
struct PS4GLRecordingResources;
/* Read-only native fixture: current recording or its submitted owner. */
const struct PS4GLRecordingResources *cordial_gl_frame_resources(void);
int cordial_gl_diagnostic(int override_version); /* Explicit standalone experiment: 0 trace, 1 GLES3, 2 integer dialect. */
void* cordial_gl_proc(const char* name);
#ifdef __cplusplus
}
#endif
