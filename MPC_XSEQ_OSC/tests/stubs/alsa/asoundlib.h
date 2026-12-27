
#pragma once
#include <stdint.h>
typedef struct _snd_seq snd_seq_t;
typedef struct { int type; struct { int channel, note, velocity, param, value; } data; } snd_seq_event_t;
#define SND_SEQ_OPEN_OUTPUT 1
#define SND_SEQ_PORT_CAP_READ 1
#define SND_SEQ_PORT_CAP_SUBS_READ 2
#define SND_SEQ_PORT_TYPE_MIDI_GENERIC 1
#define SND_SEQ_PORT_TYPE_APPLICATION 2
#ifdef __cplusplus
extern "C" {
#endif
int snd_seq_open(snd_seq_t**,const char*,int,int);
int snd_seq_set_client_name(snd_seq_t*,const char*);
int snd_seq_create_simple_port(snd_seq_t*,const char*,unsigned int,unsigned int);
int snd_seq_close(snd_seq_t*);
int snd_seq_event_output_direct(snd_seq_t*,snd_seq_event_t*);
#ifdef __cplusplus
}
#endif
static inline void snd_seq_ev_clear(snd_seq_event_t *e){*e={};}
static inline void snd_seq_ev_set_source(snd_seq_event_t*,int){}
static inline void snd_seq_ev_set_subs(snd_seq_event_t*){}
static inline void snd_seq_ev_set_direct(snd_seq_event_t*){}
static inline void snd_seq_ev_set_controller(snd_seq_event_t *e,int c,int p,int v){e->data.channel=c;e->data.param=p;e->data.value=v;}
static inline void snd_seq_ev_set_noteon(snd_seq_event_t *e,int c,int n,int v){e->data.channel=c;e->data.note=n;e->data.velocity=v;}
static inline void snd_seq_ev_set_noteoff(snd_seq_event_t *e,int c,int n,int v){e->data.channel=c;e->data.note=n;e->data.velocity=v;}
