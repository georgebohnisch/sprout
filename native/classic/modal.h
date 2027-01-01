#ifndef CLASSIC_MODAL_H
#define CLASSIC_MODAL_H
#include <stdbool.h>
#include <stdint.h>

/* Yield after dispatch has unwound. The system task may finish a pending
   acknowledgement, but never reenters a tool, the parser or TLS. */
void idle_pump(int ticks);
void modal_wait(bool active);
bool menu_pending(void);
void menu_poll(void);
bool modal_due(void);
void modal_poll(void *unused);
extern bool modal_service;
uint32_t modal_elapsed(void);
bool click_released(bool stopping);

#endif
