#ifndef FLIMBO_HOSTIO_H
#define FLIMBO_HOSTIO_H
enum { BUILD_DISK = 0, BUILD_TAPE = 1 };
void hostio_install(void);
void hostio_set_build(int build);
#endif
int hostio_at_door(void);   /* Flimbo is standing in a doorway (tape build) */
