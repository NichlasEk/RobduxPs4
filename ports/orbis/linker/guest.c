/* A synthetic Android ELF, not Roblox code. The volatile pointer requires a
 * dynamic relative relocation, and the answer depends on its constructor. */
static int value = 25;
static int *volatile relocated = &value;
static int initialised;
extern int cordial_probe_reenter(void);

__attribute__((constructor)) static void initialise(void) {
    initialised = cordial_probe_reenter() == 42 ? 17 : -100;
}

__attribute__((visibility("default"))) int cordial_guest_answer(void) {
    return initialised + *relocated;
}
