/* Run the owner's identical power-cut vectors through the split-phase writer. */
#include "record_store.h"
static bool split_step(kg_audit *a) {
    unsigned offset=0;StoreOp op=record_next(a,&offset);
    if(op==STORE_NONE)return false;
    bool ok;
    if(op==STORE_PAGE)ok=a->io.erase(a->io.context,a->page);
    else ok=a->io.program(a->io.context,offset,a->image+a->cursor);
    record_complete(a,op,ok);return true;
}
#define kg_audit_step split_step
#include "../test_lab3.c"
