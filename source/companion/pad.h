// Gamepad buttons straight from evdev, without taking them from other programs (the game keeps getting them).
#pragma once
#include <stdbool.h>
int pad_open(void);                  // (re)scans /dev/input for gamepads, returns how many were found
bool pad_next(int *code, int *value); // next button event: evdev key code, value 1 down / 0 up / 2 repeat
bool pad_held(int code);
bool pad_grab(bool on);              // take the buttons from other programs (overlays); false if not possible
void pad_close(void);
// codes used by frieNDS (linux/input-event-codes.h); the D-pad also arrives as these from the hat axes
enum { PAD_A = 0x130, PAD_B = 0x131, PAD_X = 0x133, PAD_Y = 0x134, PAD_L1 = 0x136, PAD_R1 = 0x137, PAD_L2 = 0x138,
       PAD_R2 = 0x139, PAD_SELECT = 0x13a, PAD_START = 0x13b, PAD_MODE = 0x13c, PAD_L3 = 0x13d, PAD_R3 = 0x13e,
       PAD_UP = 0x220, PAD_DOWN = 0x221, PAD_LEFT = 0x222, PAD_RIGHT = 0x223 };
