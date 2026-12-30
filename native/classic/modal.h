#ifndef CLASSIC_MODAL_H
#define CLASSIC_MODAL_H
#include <stdbool.h>
#include <stdint.h>

/* Only at a complete exchange boundary. The normal pump never grants
   access to the parser, tool workspace or TLS state a second time. */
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
