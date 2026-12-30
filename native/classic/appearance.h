#ifndef SPROUT_APPEARANCE_H
#define SPROUT_APPEARANCE_H
#include <Multiverse.h>

enum { FirstIcon = 128, IconCount = 14, OutsideIcon = -220, IconColumns = 4 };
void init_appearance(void);
int current_icon(void);
OSErr apply_icon(int choice);
#endif
