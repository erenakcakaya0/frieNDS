#pragma once
#include <stdbool.h>
typedef struct {
  char title[160], artist[160], album[160];
  char cover[600]; // an image file for the cover: extracted to /tmp, or cover.jpg/folder.jpg next to the song; "" if none
} Tags;
// reads ID3v2/ID3v1 (MP3), FLAC and Ogg comments; falls back to the file and folder names
void tags_read(const char *path, Tags *t, const char *cover_out /* path stem for an embedded picture, NULL = skip */);
