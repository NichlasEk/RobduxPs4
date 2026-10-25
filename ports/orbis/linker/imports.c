/* Link-time declarations only. The probes supply these symbols through the
 * loader's virtual library; this file is never staged beside the guest. */
int cordial_probe_reenter(void) { return -1; }
void cordial_probe_destroyed(void) {}
