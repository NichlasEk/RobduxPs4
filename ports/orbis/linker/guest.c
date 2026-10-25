/* A synthetic Android ELF, not Roblox code. The volatile pointer requires a
 * dynamic relative relocation, and the answer depends on its constructor. */
static int value = 25;
static int *volatile relocated = &value;
static int initialised;
extern int cordial_probe_reenter(void);
extern void cordial_probe_destroyed(void);

__attribute__((constructor)) static void initialise(void) {
    initialised = cordial_probe_reenter() == 42 ? 17 : -100;
}

__attribute__((destructor)) static void finalise(void) {
    cordial_probe_destroyed();
}

__attribute__((visibility("default"))) int cordial_guest_answer(void) {
    return initialised + *relocated;
}
