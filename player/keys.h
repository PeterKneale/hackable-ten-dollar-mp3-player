#ifndef YP3_KEYS_H
#define YP3_KEYS_H
#include <stdint.h>
#define K_UP     0x01u
#define K_DOWN   0x02u
#define K_LEFT   0x04u
#define K_RIGHT  0x08u
#define K_CENTRE 0x10u
int keys_init(void);        /* 0 = ok */
uint32_t keys_read(void);   /* ~3.5 ms: two pad settles and a PMU read */
#endif
