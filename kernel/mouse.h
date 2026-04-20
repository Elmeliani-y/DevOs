#ifndef MOUSE_H
#define MOUSE_H

#include "../include/types.h"

typedef struct {
    int32_t x, y;
    int32_t dx, dy;      /* delta since last event */
    bool    left;
    bool    right;
    bool    middle;
} mouse_state_t;

void mouse_init(void);
mouse_state_t mouse_get_state(void);
void mouse_set_bounds(int32_t w, int32_t h);

#endif /* MOUSE_H */
