#pragma once
#include <stdbool.h>
void control_init(void);
bool control_poll(char *buf);
void control_reply(const char *text);
