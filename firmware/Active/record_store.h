#ifndef KG_RECORD_STORE_H
#define KG_RECORD_STORE_H
#include "audit.h"
typedef enum { STORE_NONE, STORE_WORD, STORE_PAGE } StoreOp;
StoreOp record_next(kg_audit *a,unsigned *offset);
void record_complete(kg_audit *a,StoreOp op,bool readback_ok);
#endif
