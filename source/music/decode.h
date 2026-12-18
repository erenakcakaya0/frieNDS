#pragma once
#include <stdbool.h>
typedef struct Decoder Decoder;
bool dec_supported(const char *path); // by file name: can this file be played here?
Decoder *dec_open(const char *path);  // NULL if it cannot be played
int dec_read(Decoder *d, float *out, int frames); // interleaved float frames, dec_channels() per frame; 0 at the end
int dec_rate(const Decoder *d);
int dec_channels(const Decoder *d);
double dec_length(const Decoder *d); // seconds, 0 when unknown
bool dec_seek(Decoder *d, double sec);
void dec_close(Decoder *d);
