#ifndef TASKBAR_H
#define TASKBAR_H

#include "../include/types.h"

#define TASKBAR_H_PX  28
#define DOCK_H_PX     96

void taskbar_init(void);
void taskbar_draw(void);
void taskbar_handle_click(int32_t x, int32_t y);

#endif /* TASKBAR_H */
