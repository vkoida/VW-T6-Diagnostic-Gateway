#pragma once
#include <stdint.h>
void sessionRoutes();
bool sessionBusy();
bool sessionPoll(uint32_t now);
void sessionCancel();
