#ifndef DESKTOP_H
#define DESKTOP_H

#include "../include/types.h"

void desktop_init(void);
void desktop_run(void);          /* never returns – main event loop */
void desktop_redraw(void);

#endif /* DESKTOP_H */
