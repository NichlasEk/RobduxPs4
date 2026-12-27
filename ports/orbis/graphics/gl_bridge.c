#include "gl_bridge.h"
#include "../runtime/menu_profile.h"
#include "flip-defer.h"
#include "ps4gl/ps4gl-snapshot-pool.h"
#include "ps4gl.h"
#include "ps4gl-buffer-memory.h"
#include "ps4gl-glsl.h"
#include "ps4gl-display.h"
#include "ps4gl-frame.h"
#include "ps4gl-pipeline.h"
#include "ps4gl-recording.h"
#include "ps4gl-loading-view.h"
#include "vk_ps4_log.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <pthread.h>
static PS4GLDisplayOwner display;
static PS4GLPipeline pipeline={.queued=-1};
static unsigned loading_frames,loading_done;
static unsigned menu_profile,extended_texture_cache;
static unsigned loading_count;
static uint64_t loading_previous;
static int loading_enabled=-1,startup_loading;
static const char* loading_phase="PREPARING GRAPHICS";
static const char* loading_last_phase;
static unsigned loading_last_count;
void cordial_gl_startup_progress(int enabled,int session_cache){
    startup_loading=!!enabled;
    ps4glGLSLSetSessionCache(session_cache);
}
int cordial_gl_disk_shader_cache(int enabled){return ps4glGLSLSetDiskCache(enabled);}
void cordial_gl_integer_compatibility(int enabled){
    ps4glLegacyIntegerCompatibility(enabled);
}
static void diagnostic_write(const char* format,...);
/* Guard at the call site so normal dispatch also skips the trace arguments,
 * including the two current-context queries after each GLES call. */
#define diagnostic_log(...) do { if(diagnostic_fd>=0)diagnostic_write(__VA_ARGS__); } while(0)
static void loading_progress(unsigned completed);
static void loading_pump(void){loading_progress(0);}
void cordial_gl_loading_bound(void){
    if(startup_loading)loading_progress(0);
}
#define frames (pipeline.slots[pipeline.current])
#define presented_frames (ps4glPipelinePresents(&pipeline)-loading_frames)
static PS4GLContext* context;
static unsigned pipeline_saved_owned;
static FILE* frame_profile;
static uint64_t next_policy_poll,policy_polls;
static unsigned frame_times_only,runtime_timing,runtime_benchmark;
static FILE* frame_log;
static int game_frame_request,game_frame_applied;
/* The activity thread only publishes intent. The EGL owner changes rendering
 * policy after a swap, and reapplies it to a replacement display on rejoin. */
void cordial_gl_game_frames(CordialFrameMode mode){
    __atomic_store_n(&game_frame_request,(int)mode,__ATOMIC_RELEASE);
}
static unsigned diagnostic_raw_issued;
static unsigned diagnostic_dispatch_cache=1;
static unsigned guarded_dispatch;
static int diagnostic_fd=-1;
void cordial_gl_guarded_dispatch(int enabled){
    guarded_dispatch=enabled!=0;
}
static uint64_t profile_start;
static unsigned profile_frames,profile_records;
static unsigned omit_until_frame;
static uint64_t omit_until_time;
static void diagnostic_draw_sources(unsigned name){
    const char* paths[]={"/data/cordial-draw-vertex.glsl","/data/cordial-draw-fragment.glsl"};
    for(unsigned stage=0;stage<2;++stage){
        unlink(paths[stage]);
        unsigned shader=context->programs[name-1].attached[stage];size_t saved=0;
        for(unsigned i=0;i<context->shader_capacity;++i){
            const PS4GLShader* s=&context->shaders[i];
            if(s->name!=shader || !s->compiled_source)continue;
            size_t size=strlen(s->compiled_source);
            if(size<=256u*1024u){
                int fd=open(paths[stage],O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
                if(fd>=0){while(saved<size){ssize_t n=write(fd,s->compiled_source+saved,size-saved);if(n>0)saved+=n;else if(n<0&&errno==EINTR)continue;else break;}close(fd);}
            }
            break;
        }
        fprintf(frame_profile,"DRAW_SOURCE program=%u stage=%u bytes=%zu\n",name,stage,saved);
    }
}
/* One selected API draw, bounded local diagnostics only. Never sample engine
 * memory or invent GPU-only texture contents from an invalid CPU shadow. */
static void diagnostic_upload(PS4GLContext* ctx,const PS4GLProgram* p,const void* data,size_t bytes,size_t vertex_bytes,GLenum type,GLsizei count,GLint first){
    int saved_errno=errno;
    int fd=open("/data/cordial-draw-data.txt",O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
    FILE* out=fd>=0?fdopen(fd,"w"):NULL;if(!out){if(fd>=0)close(fd);errno=saved_errno;return;}
    fprintf(out,"DRAW program=%u ordinal=%u framebuffer=%u count=%d stride=%u vertex_bytes=%zu\n",ctx->program,ctx->diagnostic_sample_ordinal,ctx->framebuffer,count,p->vertex_stride,vertex_bytes);
    unsigned offset=0;for(unsigned a=0;a<4;++a)offset+=p->components[a]*4;
    if(p->components[4]>=2 && p->input_types[4]==GL_FLOAT && p->vertex_stride){
        for(unsigned n=0;n<(unsigned)count && n<16;++n){
            uint32_t index=(uint32_t)first+n;
            if(type){unsigned width=type==GL_UNSIGNED_SHORT?2:type==GL_UNSIGNED_INT?4:0;size_t at=vertex_bytes+(size_t)n*width;
                if(!width || at>bytes || width>bytes-at)break;index=0;memcpy(&index,(const char*)data+at,width);}
            size_t at=(size_t)index*p->vertex_stride+offset;
            if(at>vertex_bytes || 8>vertex_bytes-at)break;
            float uv[2];memcpy(uv,(const char*)data+at,8);fprintf(out,"UV element=%u index=%u u=%.9g v=%.9g\n",n,index,uv[0],uv[1]);
        }
    }else fprintf(out,"UV attribute4 unavailable\n");
    size_t budget=32u*1024u*1024u;
    for(unsigned slot=0;slot<PS4GL_MAX_SAMPLERS;++slot){
        char path[96];snprintf(path,sizeof(path),"/data/cordial-draw-texture-%u.rgba",slot);unlink(path);
        if(!(p->sampler_mask&(1u<<slot)))continue;
        unsigned unit=(unsigned)p->sampler_units[slot];
        if((p->volume_sampler_mask|p->cube_sampler_mask|p->rectangle_sampler_mask|p->one_dimensional_sampler_mask)&(1u<<slot)){fprintf(out,"TEXTURE slot=%u unit=%u non2d=1\n",slot,unit);continue;}
        const PS4GLTexture* t=ps4glTextureAtUnit(ctx,unit);if(!t)continue;
        size_t size=t->width>0&&t->height>0?(size_t)t->width*t->height*4:0,done=0;
        if(t->cpu_contents_defined && t->pixels && size && size<=budget){
            int image=open(path,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
            if(image>=0){while(done<size){ssize_t n=write(image,t->pixels+done,size-done);if(n>0)done+=n;else if(n<0&&errno==EINTR)continue;else break;}close(image);}budget-=size;
        }
        fprintf(out,"TEXTURE slot=%u unit=%u name=%u width=%d height=%d format=%x filter=%x cpu_defined=%u target=%u bytes=%zu\n",slot,unit,t->name,t->width,t->height,t->internal_format,t->min_filter,t->cpu_contents_defined,t->render_target,done);
    }
    fclose(out);errno=saved_errno;
}
/* Explicit debug omission, only in opt-in profiling. Requests are consumed once;
 * the lease expires after at most120 presentations or60 seconds. Zero restores.
 * Normal validation, resource ownership and upload paths remain unchanged. */
static void diagnostic_draw_isolation(void){
    if(!context)return;
    int changed=0;unsigned requested=context->diagnostic_omit_program, duration=0;
    if(requested && (!context->timing.enabled || presented_frames>=omit_until_frame || ps4glProfileClock()>=omit_until_time)){
        requested=0;changed=1;
    }
    if(frame_profile && context->timing.enabled){
        FILE* request=fopen("/data/cordial-draw-omit","r");
        if(request){
            unsigned name=0,count=0,sample=0;char extra;
            char line[96]={0};int fields=0;
            if(fgets(line,sizeof(line),request) && fgetc(request)==EOF){
                fields=sscanf(line,"%u %u %u %c",&name,&count,&sample,&extra);
                if(fields==2 && sscanf(line,"%u %u %c",&name,&count,&extra)!=2)fields=4;
            }
            fclose(request);unlink("/data/cordial-draw-omit");
            if((fields==2 || fields==3) && sample<4096 && ((!name && !count) || (name && name<=context->program_capacity && context->programs[name-1].allocated && count>=1 && count<=120))){
                requested=name;duration=count;changed=1;context->diagnostic_sample_ordinal=sample;
                if(name){unlink("/data/cordial-draw-data.txt");diagnostic_draw_sources(name);}
            }else {fprintf(frame_profile,"DRAW_OMIT rejected\n");fflush(frame_profile);}
        }
    }
    if(changed){
        if(frame_profile){fprintf(frame_profile,"DRAW_OMIT program=%u frames=%u previous=%u omitted=%llu\n",requested,duration,context->diagnostic_omit_program,(unsigned long long)context->diagnostic_omitted_draws);fflush(frame_profile);}
        context->diagnostic_omit_program=requested;context->diagnostic_omitted_draws=0;
        omit_until_frame=presented_frames+duration;omit_until_time=ps4glProfileClock()+60000000u;
    }
}
static void reset_upload_profile(void){
    context->upload_probe_draws=context->upload_probe_bytes=context->upload_probe_checked=context->upload_probe_checked_bytes=context->upload_probe_matches=context->upload_probe_match_bytes=0;
}
static const char* const phase_names[]={"draw","pack","uniforms","begin","submit","wait","present","retire","readback","gl","texture_lookup","texture","texture_wait","descriptor_alloc","uniform_upload","retire_cache","retire_descriptors","retire_textures","retire_records","retire_pages","retire_targets","upload_probe","acquire","acquire_wait","command_end","queue_submit","query_complete","present_submit","queue_present","buffer_map","buffer_unmap","pack_invalidation","texture_persistent_lookup","texture_frame_lookup","flip_submit","flip_event_wait","flip_status","flip_to_complete","flip_wakeup","api_draw","api_buffer","api_uniform","api_texture","api_sync","api_other","pack_lookup","pack_allocate","pack_execute","pack_copy","pack_bind","pack_prefix","pack_exact","pack_constant","pack_convert","pack_float","pack_narrow_norm","pack_narrow_scaled","pack_narrow_integer","pack_wide_norm","pack_wide_scaled","pack_wide_integer","pack_divisor","uniform_preflight","uniform_sources","uniform_layout","uniform_pack","descriptor_write","descriptor_bind","uniform_reserve","uniform_copy","texture_decode"};
_Static_assert(sizeof(phase_names)/sizeof(phase_names[0])==PS4GL_TIME_COUNT,"frame timing names match phases");
static void report_phases(int boundaries){
    for(unsigned i=0;i<PS4GL_TIME_COUNT;++i){
        if(boundaries && !ps4glFrameBoundaryPhase(i))continue;
        fprintf(frame_profile," %s_us=%llu %s_calls=%llu",phase_names[i],(unsigned long long)context->timing.us[i],phase_names[i],(unsigned long long)context->timing.calls[i]);
        context->timing.us[i]=context->timing.calls[i]=0;
    }
}
static void finish_frame_report(uint64_t now){
    fputc('\n',frame_profile);fflush(frame_profile);
    profile_start=now;profile_frames=presented_frames;++profile_records;
    if(profile_records==4096)context->timing.enabled=context->timing.frame_boundaries=0;
}
static void report_frame_times(void){
    if(!frame_profile || !context || profile_records>=4096)return;
    unsigned count=presented_frames-profile_frames;
    if(!count)return;
    static uint64_t timestamps[30];
    uint64_t now=ps4glProfileClock();
    if(count<=30)timestamps[count-1]=now;
    if(count<30 && (!menu_profile || now-profile_start<1000000))return;
    fprintf(frame_profile,"FRAME_TIMING end_frame=%u frames=%u elapsed_us=%llu",presented_frames,presented_frames-profile_frames,(unsigned long long)(now-profile_start));
    /* Draining the pipeline may present outside this call. Omit intervals
     * from discontinuous windows, retaining their aggregate timing. */
    int contiguous=count<=30;
    for(unsigned i=0;contiguous && i<count;++i)
        contiguous=timestamps[i]>(i ? timestamps[i-1] : profile_start);
    if(contiguous){
        uint64_t previous=profile_start;
        for(unsigned i=0;i<count;++i){
            fprintf(frame_profile," interval_%u_us=%llu",i,(unsigned long long)(timestamps[i]-previous));
            previous=timestamps[i];
        }
    }
    fprintf(frame_profile," monotonic_end_us=%llu thread=%llu",(unsigned long long)cordial_menu_profile_clock(),(unsigned long long)(uintptr_t)pthread_self());
    fprintf(frame_profile," frame_times_only=%u issued_draws=%llu",frame_times_only,(unsigned long long)context->issued_draws);
    if(frame_times_only){
        fprintf(frame_profile," cpu_packed_recycle=%u cpu_packed_page_pool=%u cpu_packed_allocations=%llu cpu_packed_reuses=%llu",
                context->cpu_packed_recycle,context->cpu_packed_page_pool,
                (unsigned long long)context->cpu_packed_allocations,(unsigned long long)context->cpu_packed_reuses);
        fprintf(frame_profile," gpu_packed_fit=%u gpu_packed_suffix=%u index_range_cache=%u policy_poll_batched=%u index_range_hits=%llu index_range_saved=%llu",
                context->gpu_packed_fit,context->gpu_packed_suffix,context->index_range_cache,next_policy_poll!=0,
                (unsigned long long)context->index_range_hits,(unsigned long long)context->index_range_saved);
        fprintf(frame_profile," frame_pipeline=%u deferred_flip=%d gpu_packed_uploads=%llu gpu_packed_fallbacks=%llu",
                pipeline.enabled,cordial_gl_defer_flip_state(),(unsigned long long)context->gpu_packed_uploads,(unsigned long long)context->gpu_packed_fallbacks);
        if(context->timing.frame_boundaries){
            report_phases(1);
            fprintf(frame_profile," async_sync=%u async_fences=%llu async_guards=%llu",
                    context->diagnostic_async_sync,(unsigned long long)context->async_sync_fences,
                    (unsigned long long)context->async_sync_guards);
        }
        finish_frame_report(now);return;
    }
    fprintf(frame_profile," cpu_packed_large=%u cpu_packed_page_pool=%u cpu_packed_slot_evictions=%llu cpu_packed_budget_evictions=%llu",
            context->cpu_packed_large,context->cpu_packed_page_pool,(unsigned long long)context->cpu_packed_slot_evictions,(unsigned long long)context->cpu_packed_budget_evictions);
    for(unsigned i=0;i<4;++i)
        fprintf(frame_profile," cpu_packed_alloc_bin%u=%llu",i,(unsigned long long)context->cpu_packed_size_allocations[i]);
    report_phases(0);
    fprintf(frame_profile," upload_draws=%llu upload_bytes=%llu upload_checked=%llu upload_checked_bytes=%llu upload_matches=%llu upload_match_bytes=%llu",(unsigned long long)context->upload_probe_draws,(unsigned long long)context->upload_probe_bytes,(unsigned long long)context->upload_probe_checked,(unsigned long long)context->upload_probe_checked_bytes,(unsigned long long)context->upload_probe_matches,(unsigned long long)context->upload_probe_match_bytes);
    reset_upload_profile();
    fprintf(frame_profile," pack_invalidation_scan=%u pack_invalidation_scans=%llu pack_invalidation_skips=%llu",context->pack_invalidation_scan,(unsigned long long)context->pack_invalidation_scans,(unsigned long long)context->pack_invalidation_skips);
    fprintf(frame_profile," texture_lookup_scan=%u texture_persistent_probes=%llu texture_frame_probes=%llu texture_persistent_hint_hits=%llu texture_frame_hint_hits=%llu",context->texture_lookup_scan,(unsigned long long)context->texture_persistent_probes,(unsigned long long)context->texture_frame_probes,(unsigned long long)context->texture_persistent_hint_hits,(unsigned long long)context->texture_frame_hint_hits);
    fprintf(frame_profile," texture_frame_index=%u texture_frame_index_build_probes=%llu",context->texture_frame_index,(unsigned long long)context->texture_frame_index_build_probes);
    fprintf(frame_profile," last_flip_argument=%lld",(long long)context->last_flip_argument);
    fprintf(frame_profile," present_trace_errors=%llu fence_ready=%llu fence_pending=%llu fence_status_errors=%llu",(unsigned long long)context->present_trace_errors,(unsigned long long)context->fence_ready_before_wait,(unsigned long long)context->fence_pending_before_wait,(unsigned long long)context->fence_status_errors);
    fprintf(frame_profile," dispatch_cache=%u dispatch_lookups=%llu",__atomic_load_n(&diagnostic_dispatch_cache,__ATOMIC_RELAXED),(unsigned long long)context->diagnostic_dispatch_lookups);
    fprintf(frame_profile," async_sync=%u async_fences=%llu async_guards=%llu",context->diagnostic_async_sync,(unsigned long long)context->async_sync_fences,(unsigned long long)context->async_sync_guards);
    fprintf(frame_profile," api_timing=%u",!context->timing.suppress_api_time);
    fprintf(frame_profile," map_staging_transient=%u map_staging_bytes=%zu map_staging_allocations=%llu map_staging_reuses=%llu",context->map_staging_transient,context->map_staging_bytes,(unsigned long long)context->map_staging_allocations,(unsigned long long)context->map_staging_reuses);
    fprintf(frame_profile," descriptor_keep_first=%u",context->descriptor_cache_keep_first);
    fprintf(frame_profile," descriptor_limit=%u descriptor_entries=%u descriptor_reuses=%llu descriptor_misses=%llu descriptor_evictions=%llu",context->descriptor_cache_limit,context->descriptor_cache_count,(unsigned long long)context->descriptor_cache_reuses,(unsigned long long)context->descriptor_cache_misses,(unsigned long long)context->descriptor_cache_evictions);
    fprintf(frame_profile," uniform_detail=%u",context->timing.detail_uniform);
    fprintf(frame_profile," native_vertex_fetch=%u native_vertex_bytes=%llu",context->native_vertex_fetch,(unsigned long long)context->native_vertex_bytes);
    fprintf(frame_profile," pack_detail=%u",context->timing.detail_pack);
    for(unsigned i=0;i<8;++i)fprintf(frame_profile," %s_bytes=%llu %s_missing_rows=%llu",
      phase_names[PS4GL_TIME_PACK_FLOAT+i],(unsigned long long)context->pack_conversion_bytes[i],
      phase_names[PS4GL_TIME_PACK_FLOAT+i],(unsigned long long)context->pack_conversion_missing_rows[i]);
    fprintf(frame_profile," pack_typed=%u pack_typed_bytes=%llu",context->pack_typed,(unsigned long long)context->pack_typed_bytes);
    fprintf(frame_profile," pack_unorm8=%u pack_unorm8_bytes=%llu",context->pack_unorm8,(unsigned long long)context->pack_unorm8_bytes);
    fprintf(frame_profile," pack_scalar=%u pack_exact_bytes=%llu",context->pack_scalar,(unsigned long long)context->pack_exact_bytes);
    fprintf(frame_profile," pack_skip_prefix_zero=%u pack_full_prefix=%u pack_prefix_bytes=%llu",context->pack_skip_prefix_zero,context->pack_full_prefix,(unsigned long long)context->pack_prefix_bytes);
    fprintf(frame_profile," cpu_packed_recycle=%u cpu_packed_allocations=%llu cpu_packed_reuses=%llu pack_cache_pool_bytes=%zu",context->cpu_packed_recycle,(unsigned long long)context->cpu_packed_allocations,(unsigned long long)context->cpu_packed_reuses,context->pack_cache_pool_bytes);
    fprintf(frame_profile," policy_poll_batched=%u policy_polls=%llu",next_policy_poll!=0,(unsigned long long)policy_polls);
    fprintf(frame_profile," gpu_packed_suffix=%u index_range_cache=%u gpu_packed_skipped_bytes=%llu index_range_hits=%llu index_range_scanned=%llu index_range_saved=%llu",
            context->gpu_packed_suffix,context->index_range_cache,(unsigned long long)context->gpu_packed_skipped_bytes,
            (unsigned long long)context->index_range_hits,(unsigned long long)context->index_range_scanned,(unsigned long long)context->index_range_saved);
    fprintf(frame_profile," gpu_packed_fit=%u gpu_packed_fit_reuses=%llu gpu_packed_reuploads=%llu",
            context->gpu_packed_fit,(unsigned long long)context->gpu_packed_fit_reuses,(unsigned long long)context->gpu_packed_reuploads);
    fprintf(frame_profile," gpu_packed_recycle=%u gpu_packed_reuses=%llu",context->gpu_packed_recycle,(unsigned long long)context->gpu_packed_reuses);
    fprintf(frame_profile," gpu_packed=%u gpu_packed_bytes=%zu gpu_packed_hits=%llu gpu_packed_uploads=%llu gpu_packed_hit_bytes=%llu gpu_packed_upload_bytes=%llu gpu_packed_fallbacks=%llu",context->gpu_packed_cache_enabled,context->gpu_packed_bytes,(unsigned long long)context->gpu_packed_hits,(unsigned long long)context->gpu_packed_uploads,(unsigned long long)context->gpu_packed_hit_bytes,(unsigned long long)context->gpu_packed_upload_bytes,(unsigned long long)context->gpu_packed_fallbacks);
    fprintf(frame_profile," pack_cache=%u pack_cache_bytes=%zu pack_cache_hits=%llu pack_cache_misses=%llu pack_cache_hit_bytes=%llu pack_cache_invalidations=%llu",context->pack_cache_enabled,context->pack_cache_bytes,(unsigned long long)context->pack_cache_hits,(unsigned long long)context->pack_cache_misses,(unsigned long long)context->pack_cache_hit_bytes,(unsigned long long)context->pack_cache_invalidations);
    fprintf(frame_profile," snapshot_pool=%u snapshot_record_allocations=%llu snapshot_record_reuses=%llu snapshot_pool_bytes=%zu",context->snapshot_pool_enabled,(unsigned long long)context->snapshot_record_allocations,(unsigned long long)context->snapshot_record_reuses,(size_t)(context->snapshot_pool_capacity[0]+context->snapshot_pool_capacity[1])*sizeof(PS4GLSnapshot));
    fprintf(frame_profile," upload_pages_large=%u",context->upload_pages_large);
    fprintf(frame_profile," upload_pages_transient=%u upload_pages=%u upload_reserved_bytes=%zu upload_page_creates=%llu upload_page_reuses=%llu",context->upload_pages_transient,context->recording.upload_page_count,context->upload_memory_bytes,(unsigned long long)context->upload_page_creates,(unsigned long long)context->upload_page_reuses);
    unsigned texture_entries=0,texture_unused=0;size_t texture_unused_bytes=0;
    for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS;++i)if(context->texture_cache[i].sampler){
        ++texture_entries;
        if(context->texture_cache_epoch-context->texture_cache_used[i]>1){++texture_unused;texture_unused_bytes+=context->texture_cache[i].allocation_bytes;}
    }
    fprintf(frame_profile," frame_pipeline=%u deferred_flip=%d",pipeline.enabled,cordial_gl_defer_flip_state());
    fprintf(frame_profile," texture_owned_transitions=%u texture_owned_barriers=%llu",context->texture_owned_transitions,(unsigned long long)context->texture_owned_barriers);
    fprintf(frame_profile," texture_sampler_variants=%u volume_slice_major=%u",context->texture_sampler_variants,context->volume_slice_major);
    fprintf(frame_profile," texture_entries=%u texture_cache_bytes=%zu texture_unused=%u texture_unused_bytes=%zu texture_cache_hits=%llu texture_builds=%llu texture_reuses=%llu texture_budget_rejects=%llu texture_slot_rejects=%llu",texture_entries,context->texture_cache_bytes,texture_unused,texture_unused_bytes,(unsigned long long)context->texture_profile_hits,(unsigned long long)context->texture_profile_builds,(unsigned long long)context->texture_profile_reuses,(unsigned long long)context->texture_profile_budget_rejects,(unsigned long long)context->texture_profile_slot_rejects);
    fprintf(frame_profile," texture_extended=%u texture_rejected_bytes=%llu texture_largest_reject=%llu",context->texture_cache_extended,(unsigned long long)context->texture_profile_rejected_bytes,(unsigned long long)context->texture_profile_largest_reject);
    fprintf(frame_profile," texture_large=%u texture_keep_first=%u texture_evictions=%llu",context->texture_cache_large,context->texture_cache_keep_first,(unsigned long long)context->texture_profile_evictions);
    finish_frame_report(now);
}
static int begin_frame(PS4GLContext* ctx) {
    (void)ctx;
    int result=ps4glFrameBegin(&frames);
    if (result == 0 && !loading_done) {
        loading_done = 1;
        extern void cordial_allocator_serialization(int);
        cordial_allocator_serialization(0);
        diagnostic_log("LOADING_DONE shaders=%u frames=%u\n", loading_count, loading_frames);
    }
    ps4glPipelineObserve(&pipeline);
    return result == 0;
}
static int finish_commands(PS4GLContext* ctx){
    if(ctx!=context || frames.failed || ps4glPipelineFinish(&pipeline))return 0;
    return !ctx->command;
}
static int insert_sync(PS4GLContext* ctx,uint64_t* serial){
    if(ctx!=context || frames.failed || ps4glPipelineSubmit(&pipeline,pipeline.current))return 0;
    *serial=pipeline.serial;return 1;
}
static int wait_sync(PS4GLContext* ctx,uint64_t serial,uint64_t timeout){
    if(ctx!=context || frames.failed)return -1;
    VkResult result=ps4glPipelineWait(&pipeline,serial,0);
    if(result==VK_SUCCESS)return 0;
    if(result!=VK_TIMEOUT)return -1;
    if(!timeout)return 1;
    result=ps4glPipelineWait(&pipeline,serial,timeout);
    return result==VK_SUCCESS?2:result==VK_TIMEOUT?1:-1;
}
/* Every non-sync diagnostic entry point must complete pending work before it
 * can mutate/delete resources. GetError only consumes CPU error state. */
static int diagnostic_pending_guard(void){
    if(frames.state!=3)return 1;
    if(context)++context->async_sync_guards;
    if(!context || !finish_commands(context)){
        if(context && !context->error)context->error=GL_INVALID_OPERATION;
        return 0;
    }
    return 1;
}
static int sync_texture(PS4GLContext* ctx,PS4GLTexture* texture){
    if(!texture->render_target || texture->cpu_contents_defined)return 1;
    if(!finish_commands(ctx))return 0;
    if(ctx->command || !ctx->capture_texture)return 0;
    size_t bytes=(size_t)texture->width*texture->height*4;
    unsigned char* pixels=bytes?ps4glBufferAlloc(bytes):NULL;
    if(!pixels)return 0;
    if(!ctx->capture_texture(ctx,texture,pixels)){ps4glBufferFree(pixels);return 0;}
    ps4glBufferFree(texture->pixels);texture->pixels=pixels;texture->cpu_contents_defined=GL_TRUE;
    return 1;
}
static void read_pixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* out) {
    PS4GL_PROFILE(context?&context->timing:NULL,PS4GL_TIME_READBACK);
    // GLES readback is synchronous: complete queued draws before the inherited
    // backend's completed-frame readback path. Keep snapshots until presentation.
    if (!finish_commands(context)) {
        if (context && !context->error) context->error = GL_INVALID_OPERATION;
        return;
    }
    glReadPixels(x, y, w, h, format, type, out);
}
static void clear_depth_float(GLfloat depth) {
    glClearDepth((double)depth);
}
static void get_float(GLenum pname, GLfloat* values) {
    /* The inherited desktop subset omits the GLES depth-clear query. */
    if (context && pname == 0x0B73 && values) *values = context->clear_depth;
    else glGetFloatv(pname, values);
}
static void texture_parameter_float(GLenum target, GLenum pname, GLfloat value) {
    /* GLES2 texture parameters are enums. Reject non-enums before a float-to-int
       conversion: NaN and out-of-range guest values must not cause C UB. */
    if (!(value >= 0 && value <= 65535) || value != (GLfloat)(GLint)value) {
        if (context && !context->error) context->error = GL_INVALID_ENUM;
        return;
    }
    glTexParameteri(target, pname, (GLint)value);
}
static void texture_parameter_vector(GLenum target, GLenum pname, const GLfloat* values) {
    texture_parameter_float(target, pname, values[0]);
}
static void configure_vertex_storage(void) {
    context->pack_skip_prefix_zero=access("/data/cordial-pack-zero-prefix",F_OK)!=0;
    /* Live profiling has its own controls. Normal draws reuse only idle CPU
     * allocations, charged at page capacity against the existing 64 MiB. */
    unsigned reuse=(!frame_profile || menu_profile || runtime_timing) &&
        access("/data/cordial-cpu-packed-recycle-disable",F_OK)!=0;
    context->cpu_packed_recycle=reuse;
    context->cpu_packed_page_pool=reuse;
}
int cordial_gl_start(FILE* log) {
    frame_log=log;game_frame_applied=CORDIAL_FRAMES_STANDARD;
    loading_frames=loading_done=loading_count=0;
    loading_previous=0;loading_enabled=-1;loading_phase="PREPARING GRAPHICS";
    loading_last_phase=NULL;loading_last_count=0;
    /* The driver trace records every command and reached 75 MiB in the physical
     * menu run. Keep it an explicit diagnostic: production compatibility must
     * not silently turn per-command tracing back on. */
    if(access("/app0/client-vulkan-diagnostic",F_OK)==0)
        vk_ps4_log_open("/data/cordial-vulkan.log");
    extern void cordial_allocator_serialization(int);
    cordial_allocator_serialization(1);
    fprintf(log,"BEGIN native Vulkan display\n");
    if (ps4glDisplayInit(&display)) { fprintf(log,"FAIL display %d\n",display.last_result); return 1; }
    fprintf(log,"PASS native Vulkan display %ux%u\n",display.width,display.height);
    if (ps4glFrameInit(&frames,display.device,display.queue,display.swap,display.pass,
                      display.images,display.targets,display.width,display.height)) return 2;
    memcpy(frames.depth_images,display.depth_images,sizeof(frames.depth_images));
    context=calloc(1,sizeof(*context));
    if (!context || !ps4glInit(context,display.width,display.height) || !ps4glGLSLInitialize()) return 3;
    if(startup_loading || access("/data/cordial-shader-worker",F_OK)==0)
        fprintf(log,"SHADER_WORKER started=%d\n",ps4glGLSLStartWorker(loading_pump));
    /* Native access missed a packaged marker on physical PS4; use the same
     * readable-file check as the existing startup markers. */
    FILE* menu_marker=fopen("/app0/client-menu-profile","r");
    menu_profile=menu_marker!=NULL;if(menu_marker)fclose(menu_marker);
    FILE* extended=fopen("/app0/client-texture-cache-128","r");
    extended_texture_cache=extended!=NULL;if(extended)fclose(extended);
    if(extended_texture_cache){
        context->texture_cache_large=1;
        context->texture_cache_extended=1;
        context->texture_lookup_scan=access("/data/cordial-texture-lookup-scan",F_OK)==0;
        context->texture_sampler_variants=access("/data/cordial-texture-sampler-variants-disable",F_OK)!=0;
        fprintf(log,"TEXTURE_CACHE budget_mib=128 lookup_scan=%u sampler_variants=%u\n",
                context->texture_lookup_scan,context->texture_sampler_variants);
    }
    runtime_timing=runtime_benchmark=frame_times_only=0;
    if(menu_profile || access("/app0/client-frame-profile",F_OK)==0){
        frame_profile=fopen("/data/cordial-frame-times.log","w");
        if(menu_profile && !frame_profile){fprintf(log,"FAIL menu graphics profile log errno=%d\n",errno);return 4;}
        if(menu_profile)fprintf(log,"MENU_PROFILE graphics enabled\n");
        frame_times_only=0;next_policy_poll=policy_polls=0;
        context->timing.enabled=frame_profile!=NULL;context->timing.suppress_api_time=menu_profile;profile_start=ps4glProfileClock();profile_frames=profile_records=0;
        if(frame_profile){fprintf(frame_profile,"FLIP_INITIAL native=%d\n",cordial_gl_defer_flip_state());fflush(frame_profile);}
    }else{
        /* access(F_OK) missed this file on a physical Orbis launch. Opening
         * the marker directly also lets empty markers retain their meaning. */
        FILE* marker=fopen("/data/cordial-runtime-timing","r");
        if(marker){
            char line[32];
            int benchmark=fgets(line,sizeof(line),marker) && !strcmp(line,"benchmark\n");
            fclose(marker);
            frame_profile=fopen("/data/cordial-runtime-timing.log","w");
            if(frame_profile){
                runtime_timing=frame_times_only=context->timing.frame_boundaries=1;
                runtime_benchmark=benchmark;
                next_policy_poll=0;
                profile_start=ps4glProfileClock();profile_frames=profile_records=0;
            }
            fprintf(log,"RUNTIME_TIMING enabled=%u benchmark=%u log_errno=%d\n",
                    runtime_timing,runtime_benchmark,frame_profile?0:errno);
        }else fprintf(log,"RUNTIME_TIMING enabled=0 marker_errno=%d\n",errno);
    }
    configure_vertex_storage();
    fprintf(log,"VERTEX_PREFIX_ZERO_POLICY skip=%u\n",context->pack_skip_prefix_zero);
    fprintf(log,"CPU_PACKED_RECYCLE enabled=%u page_pool=%u\n",context->cpu_packed_recycle,context->cpu_packed_page_pool);
    context->default_depth_stencil=1;
    context->diagnostic_upload=diagnostic_upload; context->begin_frame=begin_frame; context->sync_texture=sync_texture; context->finish_commands=finish_commands; context->insert_sync=insert_sync; context->wait_sync=wait_sync;
    ps4glMakeCurrent(context);
    ps4glConfigureVertexDevice(display.physical,display.device);
    ps4glConfigureShaderCompiler(display.pass,ps4glCompileLegacyGLSL,ps4glLinkLegacyGLSL);
    cordial_gl_loading_bound();
    return 0;
}
int cordial_gl_bind(int active) {
    if (!active && !finish_commands(context)) return 1;
    ps4glMakeCurrent(active ? context : NULL);
    return 0;
}
int cordial_gl_read_frame(void* pixels,size_t bytes){
    PS4GL_PROFILE(context?&context->timing:NULL,PS4GL_TIME_READBACK);
    PS4GLFrameOwner *source=&frames;
    if(!source->state && pipeline.queued>=0)source=&pipeline.slots[pipeline.queued];
    if(!context || !source->state || !pixels || bytes<(size_t)source->width*source->height*4)return 0;
    if(!finish_commands(context))return 0;
    return ps4glReadNativeImage(context,source->images[source->image],source->width,source->height,pixels);
}
/* Standalone fixture only: both images are submitted before waiting on either rendering fence.
 * This does not enable overlap in the game scheduler. */
int cordial_gl_overlap_probe(FILE *log,void (*draw)(unsigned,unsigned,unsigned)){
    if(!context || ps4glFramePresent(&frames))return 1;
    PS4GLFrameOwner second={0};unsigned char *pixels=NULL;int result=1;
    if(ps4glFrameInit(&second,display.device,display.queue,display.swap,display.pass,
        display.images,display.targets,display.width,display.height))return 1;
    memcpy(second.depth_images,display.depth_images,sizeof(second.depth_images));
    frames.allow_overlap=second.allow_overlap=1;
    glBindFramebuffer(GL_FRAMEBUFFER,0);glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);
    if(ps4glFrameBegin(&frames))goto done;
    glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    if(draw)draw(display.width,display.height,0);
    if(context->error || ps4glFrameSubmitPending(&frames))goto done;
    if(frames.state!=3 || ps4glFrameBegin(&second))goto done;
    glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    if(draw)draw(display.width,display.height,1);
    if(context->error || ps4glFrameSubmitPending(&second))goto done;
    if(context->detached_recordings!=2 || frames.image==second.image)goto done;
    if(draw && (!frames.resources.snapshot_count || !second.resources.snapshot_count))goto done;
    for(unsigned a=0;a<frames.resources.upload_page_count;++a)
        for(unsigned b=0;b<second.resources.upload_page_count;++b)
            if(frames.resources.upload_pages[a].buffer==second.resources.upload_pages[b].buffer)goto done;
    for(unsigned a=0;a<frames.resources.snapshot_count;++a)
        for(unsigned b=0;b<second.resources.snapshot_count;++b)
            if(frames.resources.snapshots[a].pool && frames.resources.snapshots[a].pool==second.resources.snapshots[b].pool)goto done;
    fprintf(log,"OVERLAP two queued owners images=%u,%u detached=%u snapshots=%u,%u pages=%u,%u\n",frames.image,second.image,context->detached_recordings,frames.resources.snapshot_count,second.resources.snapshot_count,frames.resources.upload_page_count,second.resources.upload_page_count);
    if(ps4glFrameWait(&frames,5000000000ULL)!=VK_SUCCESS ||
       ps4glFrameWait(&second,5000000000ULL)!=VK_SUCCESS)goto done;
    size_t bytes=(size_t)display.width*display.height*4;
    pixels=ps4glBufferAlloc(bytes);if(!pixels)goto done;
    for(unsigned i=0;i<2;++i){
        PS4GLFrameOwner *owner=i?&second:&frames;
        if(!ps4glReadNativeImage(context,owner->images[owner->image],display.width,display.height,pixels))goto done;
        const unsigned char *p=pixels+((size_t)(display.height/2)*display.width+display.width/2)*4;
        fprintf(log,"OVERLAP image=%u rgba=%u,%u,%u,%u\n",owner->image,p[0],p[1],p[2],p[3]);
        if(p[0]!=(i?0:255) || p[1] || p[2]!=(i?255:0) || p[3]!=255)goto done;
    }
    if(ps4glFramePresent(&frames) || context->detached_recordings!=1 ||
       ps4glFramePresent(&second) || context->detached_recordings)goto done;
    result=0;
done:
    ps4glBufferFree(pixels);
    if(result){
        fprintf(log,"FAIL overlap owner probe state=%u,%u detached=%u error=%x\n",frames.state,second.state,context->detached_recordings,context->error);
        if(ps4glFrameQuiesce(&frames) || ps4glFrameQuiesce(&second))return 1;
    }
    if(ps4glFrameDestroy(&second))return 1;
    if(!ps4glMoveRecordingResources(&context->recording,&frames.resources))return 1;
    frames.allow_overlap=0;
    if(!result)fprintf(log,"PASS native two-owner submission, independent pixels/fences and retirement\n");return result;
}
/* Internal opt-in control; drains in presentation order before changing mode. */
int cordial_gl_pipeline(int enabled){
    enabled=enabled!=0;
    if(!context || context->active_query)return 1;
    if((unsigned)enabled==pipeline.enabled)return 0;
    if(ps4glPipelineDrain(&pipeline))return 1;
    PS4GLFrameOwner *other=&pipeline.slots[pipeline.current^1u];
    if(enabled){
        if(!other->device){
            if(ps4glFrameInit(other,display.device,display.queue,display.swap,display.pass,
                display.images,display.targets,display.width,display.height))return 1;
            memcpy(other->depth_images,display.depth_images,sizeof(other->depth_images));
        }
        pipeline_saved_owned=context->texture_owned_transitions;
        frames.allow_overlap=other->allow_overlap=1;
        pipeline.enabled=1;context->texture_owned_transitions=1;
    }else{
        if(other->resources.upload_page_count)ps4glDiscardRecordingResources(context,&other->resources);
        if(frames.resources.upload_page_count && !ps4glMoveRecordingResources(&context->recording,&frames.resources))return 1;
        frames.allow_overlap=other->allow_overlap=0;
        pipeline.enabled=0;context->texture_owned_transitions=pipeline_saved_owned;
    }
    return 0;
}
int cordial_gl_defer_flip(int enabled){
    if(!context || cordialSwapchainDeferredFlip(display.swap,enabled!=0)!=VK_SUCCESS)return 1;
    return 0;
}
/* EGL can destroy and recreate the display when joining a game. A cached
 * bridge flag survived that transition and suppressed enabling the new swapchain. */
int cordial_gl_defer_flip_state(void){return cordialSwapchainDeferredFlipState(display.swap);}
/* Reuse the ordered drain on both transitions. A raw procedure bypasses
 * the pending-command guards, so only guarded calls may use two owners. */
static int apply_frame_mode(unsigned overlap,unsigned defer){
    if(!guarded_dispatch || diagnostic_raw_issued)overlap=0;
    if(overlap==pipeline.enabled && (int)defer==cordial_gl_defer_flip_state())return 0;
    if(overlap!=pipeline.enabled && cordial_gl_pipeline(overlap))return 1;
    if((int)defer!=cordial_gl_defer_flip_state() && cordial_gl_defer_flip(defer))return 1;
    context->diagnostic_async_sync=overlap;
    if(runtime_timing){
        /* A drain can present the last queued image between two sample windows. */
        memset(context->timing.us,0,sizeof(context->timing.us));
        memset(context->timing.calls,0,sizeof(context->timing.calls));
        profile_start=ps4glProfileClock();profile_frames=presented_frames;
    }
    return 0;
}
static int apply_game_frames(void){
    int requested=__atomic_load_n(&game_frame_request,__ATOMIC_ACQUIRE);
    if(context->active_query)return 0;
    if(requested==CORDIAL_FRAMES_FAST_PLUS && (!guarded_dispatch || diagnostic_raw_issued))
        requested=CORDIAL_FRAMES_FAST;
    if(game_frame_applied==requested)return 0;
    if(apply_frame_mode(requested==CORDIAL_FRAMES_FAST_PLUS,requested!=CORDIAL_FRAMES_STANDARD))return 1;
    game_frame_applied=requested;
    fprintf(frame_log,"GAME_FRAMES mode=%d frame_pipeline=%u deferred_flip=%d async_sync=%u\n",
            requested,pipeline.enabled,cordial_gl_defer_flip_state(),context->diagnostic_async_sync);
    return 0;
}
/* Only an explicit benchmark reads this file, once per report. */
static int runtime_mode(void){
    unsigned overlap=0,defer=0;
    if(profile_records<4096){
        FILE* choice=fopen("/data/cordial-runtime-mode","r");
        if(choice){
            char line[32];
            if(fgets(line,sizeof(line),choice)){
                overlap=!strcmp(line,"pipeline\n") || !strcmp(line,"both\n");
                defer=!strcmp(line,"flip\n") || !strcmp(line,"both\n");
            }
            fclose(choice);
        }
    }
    if(context->active_query)return 0;
    return apply_frame_mode(overlap,defer);
}
static void diagnostic_frame(void);
int cordial_gl_present(void) {
    diagnostic_frame();
    unsigned before=presented_frames;
    int result=ps4glPipelinePresent(&pipeline);
    if(result)return result;
    if(before!=presented_frames){
        unsigned previous=profile_records;
        report_frame_times();
        if(runtime_benchmark){
            if((previous!=profile_records || (profile_records==4096 && (pipeline.enabled || cordial_gl_defer_flip_state()==1))) && runtime_mode())return 1;
        }else if((!frame_profile || runtime_timing) && apply_game_frames())return 1;
    }
    /* This measurement must not apply the older live rendering-policy switches. */
    if(menu_profile || runtime_timing)return result;
    diagnostic_draw_isolation();
    if(frame_profile && context){
        if(next_policy_poll && ps4glProfileClock()<next_policy_poll)return result;
        ++policy_polls;
        next_policy_poll=access("/data/cordial-batch-policy-poll",F_OK)==0 ? ps4glProfileClock()+200000 : 0;
        unsigned times_only=access("/data/cordial-frame-times-only",F_OK)==0;
        if(frame_times_only!=times_only){
            frame_times_only=times_only;
            context->timing.enabled=!times_only && profile_records<4096;
            memset(context->timing.us,0,sizeof(context->timing.us));memset(context->timing.calls,0,sizeof(context->timing.calls));
            context->upload_sample_count=0;context->upload_sample_frame_bytes=0;
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned enabled=access("/data/cordial-frame-pipeline",F_OK)==0;
        if(enabled!=pipeline.enabled){
            if(cordial_gl_pipeline(enabled))return 1;
            fprintf(frame_profile,"FRAME_PIPELINE enabled=%u\n",enabled);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned defer=pipeline.enabled && access("/data/cordial-defer-flip",F_OK)==0;
        if((int)defer!=cordial_gl_defer_flip_state()){
            if(cordial_gl_defer_flip(defer))return 1;
            fprintf(frame_profile,"DEFERRED_FLIP enabled=%u\n",defer);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned async_sync=diagnostic_fd>=0 && !diagnostic_raw_issued && (pipeline.enabled || access("/data/cordial-async-sync",F_OK)==0);
        if(async_sync!=context->diagnostic_async_sync){
            context->diagnostic_async_sync=async_sync;
            fprintf(frame_profile,"ASYNC_SYNC enabled=%u raw_issued=%u\n",async_sync,diagnostic_raw_issued);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned dispatch_cache=access("/data/cordial-dispatch-cache-disable",F_OK)!=0;
        if(dispatch_cache!=__atomic_load_n(&diagnostic_dispatch_cache,__ATOMIC_RELAXED)){
            __atomic_store_n(&diagnostic_dispatch_cache,dispatch_cache,__ATOMIC_RELAXED);
            fprintf(frame_profile,"DISPATCH_CACHE enabled=%u\n",dispatch_cache);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned cpu_recycle=access("/data/cordial-cpu-packed-recycle",F_OK)==0;
        unsigned cpu_large=cpu_recycle && access("/data/cordial-cpu-packed-96m",F_OK)==0;
        unsigned page_pool=cpu_recycle && access("/data/cordial-cpu-packed-page-pool",F_OK)==0;
        if(cpu_large!=context->cpu_packed_large || page_pool!=context->cpu_packed_page_pool){
            ps4glClearPackedCache(context);
            context->cpu_packed_large=cpu_large;context->cpu_packed_page_pool=page_pool;
            memset(context->timing.us,0,sizeof(context->timing.us));memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        if(cpu_recycle!=context->cpu_packed_recycle){
            context->cpu_packed_recycle=cpu_recycle;
            if(!cpu_recycle)ps4glClearPackedPool(context);
            fprintf(frame_profile,"CPU_PACKED_RECYCLE enabled=%u\n",cpu_recycle);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned recycle=access("/data/cordial-gpu-packed-recycle",F_OK)==0;
        context->gpu_packed_suffix=access("/data/cordial-gpu-packed-suffix",F_OK)==0;
        context->index_range_cache=access("/data/cordial-index-range-cache",F_OK)==0;
        context->gpu_packed_fit=recycle && access("/data/cordial-gpu-packed-fit",F_OK)==0;
        if(recycle!=context->gpu_packed_recycle){
            context->gpu_packed_recycle=recycle;
            if(context->retire_packed_vertices)context->retire_packed_vertices(context,0);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned gpu_packed=access("/data/cordial-gpu-packed-cache",F_OK)==0;
        if(gpu_packed!=context->gpu_packed_cache_enabled){
            context->gpu_packed_cache_enabled=gpu_packed;
            if(context->retire_packed_vertices)context->retire_packed_vertices(context,!gpu_packed);
            fprintf(frame_profile,"GPU_PACKED_CACHE_POLICY enabled=%u\n",gpu_packed);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned native_vertex=access("/data/cordial-native-vertex-fetch",F_OK)==0;
        if(native_vertex!=context->native_vertex_fetch){
            ps4glClearPackedCache(context);context->native_vertex_fetch=native_vertex;
            fprintf(frame_profile,"NATIVE_VERTEX_FETCH enabled=%u\n",native_vertex);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned packed_cache=access("/data/cordial-packed-cache-disable",F_OK)!=0;
        if(packed_cache!=context->pack_cache_enabled){
            ps4glClearPackedCache(context);context->pack_cache_enabled=packed_cache;
            fprintf(frame_profile,"PACKED_CACHE_POLICY enabled=%u\n",packed_cache);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned snapshot_pool=access("/data/cordial-snapshot-pool",F_OK)==0;
        if(snapshot_pool!=context->snapshot_pool_enabled){
            context->snapshot_pool_enabled=snapshot_pool;
            if(!snapshot_pool)ps4glClearSnapshotPool(context);
            fprintf(frame_profile,"SNAPSHOT_POOL enabled=%u\n",snapshot_pool);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned transient_pages=access("/data/cordial-upload-pages-retain",F_OK)!=0;
        if(transient_pages!=context->upload_pages_transient){
            context->upload_pages_transient=transient_pages;
            fprintf(frame_profile,"UPLOAD_PAGE_POLICY transient=%u\n",transient_pages);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned large_pages=access("/data/cordial-upload-pages-large",F_OK)==0;
        if(large_pages!=context->upload_pages_large){
            context->upload_pages_large=large_pages;
            fprintf(frame_profile,"UPLOAD_PAGE_SIZE large=%u\n",large_pages);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned skip_prefix_zero=access("/data/cordial-pack-zero-prefix",F_OK)!=0;
        if(skip_prefix_zero!=context->pack_skip_prefix_zero){
            ps4glClearPackedCache(context);context->pack_skip_prefix_zero=skip_prefix_zero;
            fprintf(frame_profile,"VERTEX_PREFIX_ZERO_POLICY skip=%u\n",skip_prefix_zero);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned full_prefix=access("/data/cordial-pack-full-prefix",F_OK)==0;
        if(full_prefix!=context->pack_full_prefix){
            context->pack_full_prefix=full_prefix;
            fprintf(frame_profile,"VERTEX_PREFIX_POLICY full=%u\n",full_prefix);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned texture_frame_index=access("/data/cordial-texture-frame-index-disable",F_OK)!=0;
        if(texture_frame_index!=context->texture_frame_index){
            context->texture_frame_index=texture_frame_index;
            fprintf(frame_profile,"TEXTURE_FRAME_INDEX enabled=%u\n",texture_frame_index);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned texture_lookup_scan=access("/data/cordial-texture-lookup-hints",F_OK)!=0 || access("/data/cordial-texture-lookup-scan",F_OK)==0;
        if(texture_lookup_scan!=context->texture_lookup_scan){
            context->texture_lookup_scan=texture_lookup_scan;
            fprintf(frame_profile,"TEXTURE_LOOKUP_SCAN enabled=%u\n",texture_lookup_scan);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned invalidation_scan=access("/data/cordial-pack-invalidation-scan",F_OK)==0;
        if(invalidation_scan!=context->pack_invalidation_scan){
            context->pack_invalidation_scan=invalidation_scan;
            fprintf(frame_profile,"PACK_INVALIDATION_SCAN enabled=%u\n",invalidation_scan);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned transient_maps=access("/data/cordial-map-staging-transient",F_OK)==0;
        if(transient_maps!=context->map_staging_transient){
            context->map_staging_transient=transient_maps;
            if(transient_maps)ps4glClearMapStaging(context);
            fprintf(frame_profile,"MAP_STAGING_TRANSIENT enabled=%u\n",transient_maps);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned no_api_time=access("/data/cordial-profile-no-api-time",F_OK)==0;
        if(no_api_time!=context->timing.suppress_api_time){
            context->timing.suppress_api_time=no_api_time;
            fprintf(frame_profile,"API_TIMING enabled=%u\n",!no_api_time);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned uniform_detail=access("/data/cordial-profile-uniform-detail",F_OK)==0;
        if(uniform_detail!=context->timing.detail_uniform){
            context->timing.detail_uniform=uniform_detail;
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned slice_major=access("/data/cordial-volume-slice-major-disable",F_OK)!=0;
        if(slice_major!=context->volume_slice_major){
            context->volume_slice_major=slice_major;
            fprintf(frame_profile,"VOLUME_SLICE_MAJOR enabled=%u\n",slice_major);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned sampler_variants=access("/data/cordial-texture-sampler-variants",F_OK)==0;
        if(sampler_variants!=context->texture_sampler_variants){
            context->texture_sampler_variants=sampler_variants;
            fprintf(frame_profile,"TEXTURE_SAMPLER_VARIANTS enabled=%u\n",sampler_variants);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned texture_build_trace=access("/data/cordial-trace-texture-builds",F_OK)==0;
        if(texture_build_trace!=context->texture_build_trace){
            context->texture_build_trace=texture_build_trace;
            context->texture_build_trace_remaining=texture_build_trace?64:0;
            fprintf(frame_profile,"TEXTURE_BUILD_TRACE enabled=%u limit=64\n",texture_build_trace);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned pack_detail=access("/data/cordial-profile-pack-detail",F_OK)==0;
        if(pack_detail!=context->timing.detail_pack){
            context->timing.detail_pack=pack_detail;
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned typed=access("/data/cordial-pack-typed",F_OK)==0;
        if(typed!=context->pack_typed){
            ps4glClearPackedCache(context);context->pack_typed=typed;
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned unorm8=access("/data/cordial-pack-unorm8-disable",F_OK)!=0;
        if(unorm8!=context->pack_unorm8){
            ps4glClearPackedCache(context);context->pack_unorm8=unorm8;
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned scalar=access("/data/cordial-pack-scalar",F_OK)==0;
        if(scalar!=context->pack_scalar){
            context->pack_scalar=scalar;
            fprintf(frame_profile,"VERTEX_PACK_POLICY scalar=%u\n",scalar);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned extended=access("/data/cordial-texture-cache-128",F_OK)==0;
        if(extended!=context->texture_cache_extended){
            context->texture_cache_extended=extended;
            fprintf(frame_profile,"TEXTURE_CACHE_EXTENDED enabled=%u\n",extended);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned large=access("/data/cordial-texture-cache-compact",F_OK)!=0;
        if(large!=context->texture_cache_large){
            context->texture_cache_large=large;
            fprintf(frame_profile,"TEXTURE_CACHE_BUDGET large=%u\n",large);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned keep_first=access("/data/cordial-texture-cache-keep-first",F_OK)==0;
        if(keep_first!=context->texture_cache_keep_first){
            context->texture_cache_keep_first=keep_first;
            fprintf(frame_profile,"TEXTURE_CACHE_POLICY keep_first=%u\n",keep_first);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned keep_descriptors=access("/data/cordial-descriptor-cache-keep-first",F_OK)==0;
        if(keep_descriptors!=context->descriptor_cache_keep_first){
            context->descriptor_cache_keep_first=keep_descriptors;
            fprintf(frame_profile,"DESCRIPTOR_CACHE_POLICY keep_first=%u\n",keep_descriptors);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned limit=access("/data/cordial-descriptor-cache-compact",F_OK)==0?128:PS4GL_DESCRIPTOR_CACHE_SLOTS;
        if(limit!=context->descriptor_cache_limit){
            context->descriptor_cache_limit=limit;
            fprintf(frame_profile,"DESCRIPTOR_CACHE_LIMIT limit=%u\n",limit);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned disabled=access("/data/cordial-descriptor-cache-disabled",F_OK)==0;
        if(disabled!=context->descriptor_cache_disabled){
            context->descriptor_cache_disabled=disabled;
            fprintf(frame_profile,"DESCRIPTOR_CACHE_MODE disabled=%u\n",disabled);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();
            profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned owned=pipeline.enabled || access("/data/cordial-texture-owned-transitions",F_OK)==0;
        if(owned!=context->texture_owned_transitions){
            context->texture_owned_transitions=owned;
            fprintf(frame_profile,"TEXTURE_OWNED_TRANSITIONS enabled=%u\n",owned);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
        unsigned transient=access("/data/cordial-texture-upload-transient",F_OK)==0;
        if(transient!=context->texture_upload_transient){
            context->texture_upload_transient=transient;
            fprintf(frame_profile,"TEXTURE_UPLOAD_MODE transient=%u\n",transient);fflush(frame_profile);
            memset(context->timing.us,0,sizeof(context->timing.us));
            memset(context->timing.calls,0,sizeof(context->timing.calls));
            reset_upload_profile();
            profile_start=ps4glProfileClock();profile_frames=presented_frames;
        }
    }
    return result;
}
/* Internal probe entry points only; not registered as GLES procedures. Caller
 * must wait before mutating resources. Production GL fences remain synchronous. */
/* Function targets are fixed for this process; cache only the resolved code
 * address, never GL results, context data or resource handles. */
int cordial_gl_dispatch_cache(int enabled) {
    return __atomic_exchange_n(&diagnostic_dispatch_cache,enabled!=0,__ATOMIC_RELAXED);
}
int cordial_gl_submit_pending(void) { return ps4glPipelineSubmit(&pipeline,pipeline.current); }
int cordial_gl_wait_pending(unsigned long long timeout) {
    ps4glPipelineObserve(&pipeline);
    VkResult result=ps4glPipelineWait(&pipeline,pipeline.serial,timeout);
    return result==VK_SUCCESS?0:result==VK_TIMEOUT?1:-1;
}
unsigned cordial_gl_present_count(void) { return presented_frames; }
const PS4GLRecordingResources *cordial_gl_frame_resources(void) { return frames.resources_detached ? &frames.resources : context ? &context->recording : NULL; }
int cordial_gl_reset(void) {
    if(cordialSwapchainDrainFlip(display.swap)!=VK_SUCCESS)return 1;
    if(pipeline.enabled && ps4glPipelineDrain(&pipeline))return 1;
    if(cordialSwapchainDrainFlip(display.swap)!=VK_SUCCESS)return 1;
    for(unsigned i=0;i<2;++i)if(pipeline.slots[i].device){
        if(ps4glFrameQuiesce(&pipeline.slots[i]))return 1;
        if(pipeline.slots[i].allow_overlap && pipeline.slots[i].resources.upload_page_count)ps4glDiscardRecordingResources(context,&pipeline.slots[i].resources);
        pipeline.slots[i].allow_overlap=0;
    }
    ps4glPipelineObserve(&pipeline);pipeline.enabled=0;pipeline.queued=-1;
    /* Reset drains the queue and keeps the existing swapchain. */
    game_frame_applied=cordial_gl_defer_flip_state()==1 ? CORDIAL_FRAMES_FAST : CORDIAL_FRAMES_STANDARD;
    ps4glReleaseVertexSnapshots(context);
    ps4glDestroyFramebuffers(context); ps4glDestroyRenderbuffers(context); ps4glDestroyTextures(context); ps4glDestroyBuffers(context);
    ps4glDestroyPrograms(display.device,context);
    if (!ps4glInit(context,display.width,display.height)) return 1;
    next_policy_poll=0;
    configure_vertex_storage();
    if(extended_texture_cache){
        context->texture_cache_large=1;
        context->texture_cache_extended=1;
        context->texture_lookup_scan=access("/data/cordial-texture-lookup-scan",F_OK)==0;
        context->texture_sampler_variants=access("/data/cordial-texture-sampler-variants-disable",F_OK)!=0;
    }
    context->timing.enabled=frame_profile!=NULL && !frame_times_only && profile_records<4096;
    context->timing.frame_boundaries=runtime_timing && profile_records<4096;
    profile_start=ps4glProfileClock();profile_frames=presented_frames;
    context->default_depth_stencil=1; context->diagnostic_upload=diagnostic_upload; context->begin_frame=begin_frame; context->sync_texture=sync_texture; context->finish_commands=finish_commands; context->insert_sync=insert_sync; context->wait_sync=wait_sync;
    ps4glMakeCurrent(context);
    ps4glConfigureVertexDevice(display.physical,display.device);
    ps4glConfigureShaderCompiler(display.pass,ps4glCompileLegacyGLSL,ps4glLinkLegacyGLSL);
    ps4glMakeCurrent(NULL);
    return 0;
}
int cordial_gl_geometry(int* width,int* height) {
    if(!context || !display.ready || !width || !height)return 1;
    *width=(int)display.width;*height=(int)display.height;return 0;
}
int cordial_gl_stop(void) {
    extern void cordial_allocator_serialization(int);
    if(ps4glPipelineDrain(&pipeline))return 1;
    if(cordialSwapchainDrainFlip(display.swap)!=VK_SUCCESS)return 1;
    for(unsigned i=0;i<2;++i)if(pipeline.slots[i].device && ps4glFrameDestroy(&pipeline.slots[i]))return 2;
    ps4glReleaseVertexSnapshots(context);
    ps4glDestroyFramebuffers(context); ps4glDestroyRenderbuffers(context); ps4glDestroyTextures(context); ps4glDestroyBuffers(context);
    ps4glDestroyPrograms(display.device,context);
    ps4glMakeCurrent(NULL); ps4glGLSLFinalize(); cordial_allocator_serialization(0); free(context); context=NULL;
    if (ps4glDisplayDestroy(&display)) return 3;
    pipeline=(PS4GLPipeline){.queued=-1};pipeline_saved_owned=0;
    if(frame_profile){fclose(frame_profile);frame_profile=NULL;}
    frame_log=NULL;
    vk_ps4_log_close();
    return 0;
}
static void* cordial_gl_raw_proc(const char* name) {
    if (!strcmp(name,"glClearDepthf")) return (void*)&clear_depth_float;
    if (!strcmp(name,"glGetFloatv")) return (void*)&get_float;
    if (!strcmp(name,"glTexParameterf")) return (void*)&texture_parameter_float;
    if (!strcmp(name,"glTexParameterfv")) return (void*)&texture_parameter_vector;
    if (!strcmp(name,"glReadPixels")) return (void*)&read_pixels;
    return (void*)ps4glGetProcAddress(name);
}

/* Private raw-fd trace avoids the shared FILE used by concurrent JNI logging.
 * Configure once before publishing providers. First failed shader sources are
 * captured separately in private diagnostic files, never in normal mode. */
static int diagnostic_link_fd=-1,diagnostic_override;
void cordial_gl_version_diagnostic(int enabled){
    diagnostic_override=enabled!=0;
}
static unsigned diagnostic_links;
static unsigned char diagnostic_lock;
static unsigned diagnostic_lines;
static unsigned char diagnostic_saturated;
enum { diagnostic_record_limit=262144 };
static void diagnostic_write(const char* format,...){
    if(diagnostic_fd<0 || __atomic_load_n(&diagnostic_saturated,__ATOMIC_ACQUIRE))return;
    int saved=errno;char buffer[1024];va_list args;va_start(args,format);
    int length=vsnprintf(buffer,sizeof(buffer),format,args);va_end(args);
    if(length<0){errno=saved;return;}
    if(length>=(int)sizeof(buffer))length=sizeof(buffer)-1;
    while(__atomic_test_and_set(&diagnostic_lock,__ATOMIC_ACQUIRE)){}
    if(diagnostic_lines<diagnostic_record_limit){
        ++diagnostic_lines;
        size_t offset=0;
        while(offset<(size_t)length){ssize_t n=write(diagnostic_fd,buffer+offset,length-offset);if(n>0)offset+=n;else if(n<0&&errno==EINTR)continue;else break;}
    }else if(!__atomic_load_n(&diagnostic_saturated,__ATOMIC_RELAXED)){
        const char limit[]="TRACE_LIMIT reached\n";write(diagnostic_fd,limit,sizeof(limit)-1);
        __atomic_store_n(&diagnostic_saturated,1,__ATOMIC_RELEASE);
    }
    __atomic_clear(&diagnostic_lock,__ATOMIC_RELEASE);errno=saved;
}
static void diagnostic_frame(void){
    if(diagnostic_fd<0 || !frames.state)return;
    // A joined-scene trace must not be consumed entirely by startup/UI calls.
    // The explicit diagnostic marker rearms the bounded log without truncating it.
    if(unlink("/data/cordial-gl-trace-reset")==0){
        while(__atomic_test_and_set(&diagnostic_lock,__ATOMIC_ACQUIRE)){}
        diagnostic_lines=0;
        __atomic_store_n(&diagnostic_saturated,0,__ATOMIC_RELEASE);
        __atomic_clear(&diagnostic_lock,__ATOMIC_RELEASE);
        diagnostic_log("TRACE_REARM frame=%llu\n",(unsigned long long)presented_frames);
    }
    int requested=unlink("/data/cordial-frame-request")==0;
    if(!requested && presented_frames>=4 && presented_frames!=7 && presented_frames!=15 && presented_frames!=31)return;
    if(!finish_commands(context))return;
    size_t pixels=(size_t)frames.width*frames.height;
    unsigned char* data=malloc(pixels*4);
    if(!data)return;
    if(cordial_gl_read_frame(data,pixels*4)){
        char path[96];
        if(requested)snprintf(path,sizeof(path),"/data/cordial-frame-latest.tmp");
        else snprintf(path,sizeof(path),"/data/cordial-frame-%u.ppm",presented_frames);
        int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0600);
        if(fd>=0){
            char header[64];int n=snprintf(header,sizeof(header),"P6\n%d %d\n255\n",frames.width,frames.height);
            /* Readback is native top-left row order; PPM has the same order. */
            for(size_t i=0;i<pixels;++i)memmove(data+i*3,data+i*4,3);
            int ok=write(fd,header,n)==n;size_t offset=0;
            while(ok && offset<pixels*3){ssize_t w=write(fd,data+offset,pixels*3-offset);if(w>0)offset+=w;else if(w<0&&errno==EINTR)continue;else ok=0;}
            close(fd);if(!ok)unlink(path);
            else if(requested)rename(path,"/data/cordial-frame-latest.ppm");
        }
    }
    free(data);
}
int cordial_gl_diagnostic(int override_version){
    if(diagnostic_fd>=0 || (override_version<0||override_version>2))return 1;
    diagnostic_fd=open("/data/cordial-gl-diagnostic.log",O_WRONLY|O_CREAT|O_TRUNC,0600);
    if(diagnostic_fd<0)return 1;
    diagnostic_link_fd=open("/data/cordial-program-links.log",O_WRONLY|O_CREAT|O_TRUNC,0600);
    diagnostic_override=override_version;
    ps4glLegacyIntegerCompatibility(override_version==2);
    diagnostic_log("DIAGNOSTIC version_override=%d GLES3_support_verified=0\n",override_version);
    return 0;
}
/* The loading view owns a fresh startup image. Only the graphics owner may
 * render it, and acquisition by the first client draw permanently stops it. */
static void loading_rect(void* target,int x,int y,int w,int h,unsigned rgb){
    (void)target;
    VkClearAttachment attachment={.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT,.colorAttachment=0,
        .clearValue.color.float32={(float)((rgb>>16)&255)/255,(float)((rgb>>8)&255)/255,
                                  (float)(rgb&255)/255,1}};
    VkClearRect rect={.rect={{x,y},{w,h}},.baseArrayLayer=0,.layerCount=1};
    vkCmdClearAttachments(frames.command,1,&attachment,1,&rect);
}
static void loading_progress(unsigned completed){
    loading_count+=completed;
    if(loading_done||!context||context->framebuffer)return;
    if(loading_enabled<0)loading_enabled=startup_loading || access("/data/cordial-loading-progress",F_OK)==0;
    if(!loading_enabled||context->command||frames.state||pipeline.queued>=0)return;
    uint64_t now=ps4glProfileClock();
    if(loading_previous && now-loading_previous<125000)return;
    loading_previous=now;
    if(ps4glFrameBegin(&frames))return;
    if(context->command!=frames.command||!context->managed_frame)return;
    if(context->prepare_target && !context->prepare_target(context))return;
    ps4glLoadingView(loading_rect,NULL,display.width,display.height,loading_phase,loading_count,now);
    unsigned before=ps4glPipelinePresents(&pipeline);
    if(!ps4glPipelineDrain(&pipeline)){
        loading_frames+=ps4glPipelinePresents(&pipeline)-before;
        loading_last_phase=loading_phase;
        loading_last_count=loading_count;
        diagnostic_log("LOADING shaders=%u frames=%u\n",loading_count,loading_frames);
    }
}
static void loading_before_compile(void){loading_phase="PROCESSING SHADERS";}
static void loading_before_link(void){loading_phase="LINKING GRAPHICS";}
static void loading_after_link(void){
    static const char waiting[]="WAITING FOR FIRST FRAME";
    loading_phase=waiting;
    if(startup_loading && (loading_last_phase!=waiting || loading_last_count!=loading_count))
        loading_previous=0;
    loading_progress(0);
}
static void diagnostic_shader(GLuint name){
    loading_progress(1);
    static unsigned captured;
    static size_t failure_capture_bytes;
    static unsigned snapshot_count;
    static size_t snapshot_bytes;
    PS4GLContext* context=ps4glCurrentContext();
    if(!context)return;
    for(unsigned i=0;i<context->shader_capacity;++i){
        PS4GLShader* shader=&context->shaders[i];
        if(shader->name!=name || !shader->source)continue;
        PS4GLCompilerStats stats;ps4glGLSLGetStats(&stats);
        diagnostic_log("SHADER_CACHE hits=%llu misses=%llu writes=%llu write_errors=%llu preprocesses=%llu compiles=%llu links=%llu\n",
            (unsigned long long)stats.hits,(unsigned long long)stats.misses,(unsigned long long)stats.writes,
            (unsigned long long)stats.write_errors,(unsigned long long)stats.preprocesses,
            (unsigned long long)stats.compiles,(unsigned long long)stats.links);
        diagnostic_log("SHADER_COMPILE name=%u stage=0x%x compiled=%d source_bytes=%llu\n",name,shader->type,shader->compiled,(unsigned long long)strlen(shader->source));
        /* Explicit local diagnostic opt-in. Never enabled by a package marker.
         * The harness creates this private directory in its isolated profile. */
        if(snapshot_count<2048 && access("/data/cordial-capture-shaders",F_OK)==0){
            size_t bytes=strlen(shader->source);
            if(bytes<=256u*1024u && snapshot_bytes+bytes<=64u*1024u*1024u){
                char path[160];
                snprintf(path,sizeof(path),"/data/cordial-shader-capture/%04u-%u.%s",snapshot_count++,name,
                         shader->type==GL_FRAGMENT_SHADER?"frag":"vert");
                int saved=errno,fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);size_t done=0;
                if(fd>=0){
                    while(done<bytes){ssize_t n=write(fd,shader->source+done,bytes-done);if(n>0)done+=n;else if(n<0&&errno==EINTR)continue;else break;}
                    close(fd);if(done!=bytes)unlink(path);
                }
                snapshot_bytes+=bytes;errno=saved;
            }
        }
        if(shader->compiled)return;
        /* Private diagnostic artifacts only; bounded aggregate capture lets us
         * correlate later compiler failures with the client's named errors. */
        size_t failed_size=strlen(shader->source);
        if(failed_size<=256u*1024u && failure_capture_bytes+failed_size<=16u*1024u*1024u){
            char failed_path[96];snprintf(failed_path,sizeof(failed_path),"/data/cordial-gl-failed-%u.glsl",name);
            int saved_errno=errno,failed_fd=open(failed_path,O_WRONLY|O_CREAT|O_TRUNC,0600);size_t done=0;
            if(failed_fd>=0){while(done<failed_size){ssize_t n=write(failed_fd,shader->source+done,failed_size-done);if(n>0)done+=n;else if(n<0&&errno==EINTR)continue;else break;}close(failed_fd);}
            failure_capture_bytes+=failed_size;
            diagnostic_log("SHADER_FAILURE name=%u bytes=%llu saved=%d reason=%.256s\n",name,(unsigned long long)failed_size,done==failed_size,shader->log);
            errno=saved_errno;
        }
        unsigned bit=shader->type==GL_FRAGMENT_SHADER?1:2;
        if(captured&bit)return;
        const char* path=bit==1?"/data/cordial-gl-first-fragment.glsl":"/data/cordial-gl-first-vertex.glsl";
        int saved=errno,fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0600);
        size_t size=strlen(shader->source),offset=0;
        if(fd>=0){while(offset<size){ssize_t n=write(fd,shader->source+offset,size-offset);if(n>0)offset+=n;else if(n<0&&errno==EINTR)continue;else break;}close(fd);}
        if(offset==size)captured|=bit;
        diagnostic_log("FAILED_SHADER_CAPTURE stage=%u bytes=%llu saved=%d reason=%.256s\n",bit,(unsigned long long)size,offset==size,shader->log);
        errno=saved;return;
    }
}
/* Link failures do not set GL error. Inspect the owned program directly so
 * diagnostics preserve sticky errors and distinguish compilation from import. */
static void diagnostic_program(GLuint name){
    PS4GLContext* ctx=ps4glCurrentContext();
    if(!ctx || !name || name>ctx->program_capacity)return;
    PS4GLProgram* program=&ctx->programs[name-1];
    if(!program->allocated)return;
    diagnostic_log("PROGRAM_LINK name=%u linked=%d vertex=%u fragment=%u bindings=%u reason=%.1024s\n",
                   name,program->pipeline!=0,program->attached[0],program->attached[1],program->binding_count,program->log);
    /* Capture the actual link inputs while still owned by this context. A later
     * datamodel switch destroys it, so a crash dump cannot reliably recover them.
     * Like failed compile sources, these bounded artifacts stay private/local. */
    static size_t link_capture_bytes;
    if(!program->pipeline && diagnostic_link_fd>=0){
        int saved_error=errno;
        for(unsigned stage=0;stage<2;++stage){
            for(unsigned i=0;i<ctx->shader_capacity;++i){
                PS4GLShader* shader=&ctx->shaders[i];
                if(shader->name!=program->attached[stage] || !shader->source)continue;
                size_t size=strlen(shader->source);
                if(size>256u*1024u || link_capture_bytes+size>16u*1024u*1024u)break;
                char path[96];snprintf(path,sizeof(path),"/data/cordial-link-failed-%u-%u.glsl",name,stage);
                int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0600);size_t done=0;
                if(fd>=0){while(done<size){ssize_t n=write(fd,shader->source+done,size-done);if(n>0)done+=n;else if(n<0&&errno==EINTR)continue;else break;}close(fd);if(done!=size)unlink(path);}
                link_capture_bytes+=size;break;
            }
        }
        errno=saved_error;
    }
    /* Routine per-draw tracing can fill before a later page opens. Keep a
     * separately bounded link history without changing program/error state. */
    if(diagnostic_link_fd<0)return;
    int saved=errno;char line[1400];
    int length=snprintf(line,sizeof(line),"PROGRAM_LINK name=%u linked=%d vertex=%u fragment=%u bindings=%u reason=%.1024s\n",
                        name,program->pipeline!=0,program->attached[0],program->attached[1],program->binding_count,program->log);
    while(__atomic_test_and_set(&diagnostic_lock,__ATOMIC_ACQUIRE)){}
    if(diagnostic_links<4096 && length>0){
        ++diagnostic_links;size_t size=(size_t)length<sizeof(line)?(size_t)length:sizeof(line)-1,offset=0;
        while(offset<size){ssize_t n=write(diagnostic_link_fd,line+offset,size-offset);if(n>0)offset+=n;else if(n<0&&errno==EINTR)continue;else break;}
        if(diagnostic_links==4096){const char end[]="LINK_TRACE_LIMIT reached\n";write(diagnostic_link_fd,end,sizeof(end)-1);}
    }
    __atomic_clear(&diagnostic_lock,__ATOMIC_RELEASE);errno=saved;
}
#include "gl_diagnostic_wrappers.inc"
static void loading_compile(GLuint shader){
    loading_before_compile();
    glCompileShader(shader);
    loading_progress(1);
}
static void loading_link(GLuint program){
    loading_before_link();
    glLinkProgram(program);
    loading_after_link();
}
static void guarded_compile(GLuint shader){
    if(diagnostic_pending_guard())loading_compile(shader);
}
static void guarded_link(GLuint program){
    if(diagnostic_pending_guard())loading_link(program);
}
void* cordial_gl_proc(const char* name){
    if(!name)return NULL;
    void* raw=cordial_gl_raw_proc(name);
    /* The old trace switch also selected the client's version-query path.
     * Preserve that explicit experiment independently of tracing and guards. */
    if(diagnostic_fd<0 && diagnostic_override && raw &&
       (!strcmp(name,"glGetString") || !strcmp(name,"glGetIntegerv")))
        return diagnostic_proc(name);
    if(diagnostic_fd<0 && !guarded_dispatch){
        if(raw)diagnostic_raw_issued=1;
        if(startup_loading && raw){
            if(!strcmp(name,"glCompileShader"))return (void*)&loading_compile;
            if(!strcmp(name,"glLinkProgram"))return (void*)&loading_link;
        }
        return raw;
    }
    if(diagnostic_fd<0 && guarded_dispatch && raw){
        if(!strcmp(name,"glCompileShader"))return (void*)&guarded_compile;
        if(!strcmp(name,"glLinkProgram"))return (void*)&guarded_link;
    }
    void* traced=raw?diagnostic_proc(name):NULL;
    if(diagnostic_fd>=0)
        diagnostic_log("LOOKUP %s available=%d traced=%d\n",name,raw!=NULL,traced!=NULL);
    if(raw && !traced){
        diagnostic_raw_issued=1;
        if(context)context->diagnostic_async_sync=0;
        if(!diagnostic_pending_guard())return NULL;
    }
    return traced?traced:raw;
}
