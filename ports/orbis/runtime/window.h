#pragma once
#ifdef __cplusplus
extern "C" {
#endif
// Platform-owner reference. Backend identity and geometry are immutable.
void* cordial_window_create(int width,int height,void* owner);
int cordial_window_acquire(void* window);
void cordial_window_release(void* window);
int cordial_window_width(void* window);
int cordial_window_height(void* window);
unsigned cordial_window_references(void* window);
void* cordial_window_owner(void* window);
#ifdef __cplusplus
}
#endif
