#ifndef PINK_WINDOWS_H
#define PINK_WINDOWS_H
#include "pink.h"
#include <Multiverse.h>

typedef enum { AskControl, Serving, Paused, SetupFailure } Phase;
typedef struct {
    Phase phase;
    unsigned digits;
    int problem;
} Panel;
extern Panel panel;

bool confirm_start(void);
bool open_windows(void);
void close_windows(void);
void panel_changed(void);
void refresh_windows(void);
void window_event(EventRecord *event);
void primary_action(void);
void reset_keys(void);
int prepare_keys(void);
void code_input(unsigned key);
#endif
