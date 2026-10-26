#pragma once
#include <stdint.h>
#include <stddef.h>
#include <time.h>
struct kevent { uintptr_t ident; short filter; unsigned short flags; unsigned fflags; intptr_t data; void* udata; };
#define EVFILT_READ (-1)
#define EVFILT_WRITE (-2)
#define EVFILT_TIMER (-7)
#define EVFILT_USER (-11)
#define EV_ADD 1
#define EV_DELETE 2
#define EV_ENABLE 4
#define EV_DISABLE 8
#define EV_ONESHOT 0x10
#define EV_CLEAR 0x20
#define EV_RECEIPT 0x40
#define EV_ERROR 0x4000
#define EV_EOF 0x8000
#define NOTE_TRIGGER 0x01000000
#define EV_SET(p,i,f,g,h,d,u) do { *(p)=(struct kevent){(uintptr_t)(i),(f),(g),(h),(d),(u)}; } while(0)
int kqueue(void);
int kevent(int,const struct kevent*,int,struct kevent*,int,const struct timespec*);
