#ifndef OLED_STATUS_H
#define OLED_STATUS_H

#include "board_link.h"

void OledStatus_Poll(uint32_t now, const LinkState *state, bool online);

#endif
