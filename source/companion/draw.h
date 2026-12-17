#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef uint32_t Color; // 0xRRGGBBAA
extern uint32_t *fb;    // 0xAARRGGBB, FW x FH
extern int FW, FH;
extern float S;         // layout is designed at 640x480 and scaled by S
void fb_init(int w, int h);
void fb_clear(Color c);
void rect(float x, float y, float w, float h, Color c);
void rrect(float x, float y, float w, float h, float r, Color c);
void card(float x, float y, float w, float h, float r, Color fill, Color line);
bool fonts_load(const char *medium, const char *bold);
float text_w(float size, bool bold, const char *s);
float text(float x, float y, float size, bool bold, Color c, const char *s, int align);
float text_fit(float x, float y, float size, bool bold, Color c, const char *s, float maxw, int align);
void image(const uint32_t *px, int w, int h, float x, float y, float dw, float dh);
