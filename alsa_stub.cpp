
#include "stubs/alsa/asoundlib.h"
#include <new>
struct _snd_seq {};
extern "C" int snd_seq_open(snd_seq_t **p,const char*,int,int){*p=new _snd_seq;return 0;}
extern "C" int snd_seq_set_client_name(snd_seq_t*,const char*){return 0;}
extern "C" int snd_seq_create_simple_port(snd_seq_t*,const char*,unsigned int,unsigned int){return 0;}
extern "C" int snd_seq_close(snd_seq_t *p){delete p;return 0;}
extern "C" int snd_seq_event_output_direct(snd_seq_t*,snd_seq_event_t*){return 0;}
