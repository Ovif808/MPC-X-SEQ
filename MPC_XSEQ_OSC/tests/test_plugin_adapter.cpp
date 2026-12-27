
#include <cassert>
#include <cstdio>
#include <cstring>
extern "C" {
#include "../third_party/open_mpc_wrapper/engine.h"
}
int main() {
    const mpc_engine_t *api=mpc_engine();
    void *p=api->create(nullptr);
    assert(p);
    char b[65536]{};
    api->set_param(p,"track_select","0");
    api->set_param(p,"step_3","1");
    assert(api->get_param(p,"step_3",b,sizeof b)>0 && !strcmp(b,"1"));
    assert(api->get_param(p,"state",b,sizeof b)>0);
    const int stateLen=(int)strlen(b);
    assert(stateLen>8192 && stateLen<65536);
    char state[65536]; std::strcpy(state,b);
    api->set_param(p,"track_select","1");
    api->set_param(p,"step_3","1");
    assert(api->get_param(p,"step_3",b,sizeof b)>0 && !strcmp(b,"1"));
    bool refreshedStep3=false;
    char changedKey[64]{};
    while(mpc_engine_changed && mpc_engine_changed(p,changedKey,sizeof changedKey)) {
        if(!strcmp(changedKey,"step_3")) {
            refreshedStep3=true;
            assert(api->get_param(p,changedKey,b,sizeof b)>0 && !strcmp(b,"1"));
        }
    }
    assert(refreshedStep3);
    api->set_param(p,"state",state);
    api->set_param(p,"track_select","1");
    assert(api->get_param(p,"step_3",b,sizeof b)>0 && !strcmp(b,"0"));
    api->set_param(p,"track_select","0");
    assert(api->get_param(p,"step_3",b,sizeof b)>0 && !strcmp(b,"1"));
    api->set_param(p,"transpose","-12");
    assert(api->get_param(p,"transpose",b,sizeof b)>0 && !strcmp(b,"-12"));
    api->set_param(p,"pattern_chain","A-B-C-D");
    assert(api->get_param(p,"pattern_chain",b,sizeof b)>0 && !strcmp(b,"A-B-C-D"));
    api->set_param(p,"step_select","3");
    api->set_param(p,"velocity","77");
    assert(api->get_param(p,"velocity",b,sizeof b)>0 && !strcmp(b,"77"));
    api->set_param(p,"run","0");
    assert(api->get_param(p,"run",b,sizeof b)>0 && !strcmp(b,"0"));
    api->destroy(p);
    std::puts("MPC X-SEQ adapter/state tests: PASS");
}
