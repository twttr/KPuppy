/* The audio tracks a Matroska file (.mkv) names in its head: the TV's media server tells only their languages. */
#ifndef KP_MKV_H
#define KP_MKV_H
#include "net.h"
#include <stddef.h>

typedef struct { char name[100], codec[24]; } MkvVoice;
/* In their order in the file. b: its first n bytes. 0: it isn't such a file, or they aren't within those. */
int mkv_voices(const unsigned char *b, size_t n, MkvVoice *v, int most);
/* For job_call(), about the file's address. status 200: body has a line for each, the name, a tab and the codec. */
void mkv_look(Result *r);
#endif
