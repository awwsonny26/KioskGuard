/* Compile the established record codec in this translation unit so that
 * asynchronous writes use exactly the same CRC, commit marker and layout. */
#include "../App/audit.c"
#include "record_store.h"
StoreOp record_next(kg_audit *a,unsigned *offset) {
    if(a->failed || (!a->busy && !a->dirty))return STORE_NONE;
    if(!a->busy) {encode(a);a->dirty=false;a->busy=true;a->cursor=0;}
    *offset=a->page*KG_AUDIT_PAGE;
    if(a->erase_needed)return STORE_PAGE;
    *offset+=a->slot*KG_AUDIT_RECORD+a->cursor;
    return STORE_WORD;
}
void record_complete(kg_audit *a,StoreOp op,bool ok) {
    if(!ok){a->failed=true;++a->failures;return;}
    if(op==STORE_PAGE){a->erase_needed=false;return;}
    if(op!=STORE_WORD)return;
    a->cursor+=8;
    if(a->cursor!=KG_AUDIT_RECORD)return;
    a->committed=a->generation;a->found=true;a->busy=false;
    if(++a->slot==KG_AUDIT_PAGE/KG_AUDIT_RECORD){a->slot=0;a->page^=1U;a->erase_needed=true;}
}
