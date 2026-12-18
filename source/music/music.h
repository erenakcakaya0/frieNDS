#pragma once
#include <stdbool.h>
const char *music_socket(void);
int daemon_main(void);
// one request to the player; starts it when it is not running. out gets the reply (may be NULL)
bool music_cmd(const char *req, char *out, int cap);
