#pragma once
// Packed by slot number. A zero length keeps the original hold-to-press chord.
// Each instruction is an opcode and a little-endian count, followed by data
// for Text (US keyboard characters) or Chord (HID keyboard usages).
#define DD_PROGRAM_BYTES 2048
#define DD_PROGRAM_STEPS 32
#define DD_DELAY_MAX 10000
#define DD_DELAY_TOTAL 30000
enum {DD_TEXT=1, DD_DELAY=2, DD_CHORD=3};
typedef struct {
    uint16_t length[DD_LIMIT_MACRO];
    uint8_t data[DD_PROGRAM_BYTES];
} dd_program_bank;

static inline unsigned dd_arg(const uint8_t *op)
{
    return (unsigned)op[1] | ((unsigned)op[2]<<8);
}
static inline bool dd_program_valid(const uint8_t *data,unsigned n)
{
    unsigned steps=0, delay=0;
    if(n>DD_PROGRAM_BYTES)return false;
    while(n){
        if(n<3 || ++steps>DD_PROGRAM_STEPS)return false;
        unsigned op=data[0], arg=dd_arg(data);
        n-=3; data+=3;
        if(!arg)return false;
        if(op==DD_DELAY){
            if(arg>DD_DELAY_MAX || (delay+=arg)>DD_DELAY_TOTAL)return false;
            continue;
        }
        if(arg>n)return false;
        if(op==DD_TEXT){
            for(unsigned i=0;i<arg;i++)if((data[i]<32 || data[i]>126) && data[i]!=9 && data[i]!=10)return false;
        }else if(op==DD_CHORD){
            if(arg>MACRO_LEN)return false;
            for(unsigned i=0;i<arg;i++){
                unsigned k=data[i];
                if(!((k>=4 && k<=115) || (k>=224 && k<=231)) || memchr(data,k,i))return false;
            }
        }else return false;
        n-=arg; data+=arg;
    }
    return true;
}

static inline unsigned dd_program_offset(const dd_program_bank *bank,unsigned slot)
{
    unsigned offset=0;
    for(unsigned i=0;i<slot;i++)offset+=bank->length[i];
    return offset;
}
// Operate on a checked profile copy only. Insertion, replacement and deletion
// keep the pool contiguous. Clear the tail so backups do not retain removed text.
static inline bool dd_program_set(dd_program_bank *bank,unsigned slot,const uint8_t *data,unsigned n)
{
    if(slot>=DD_LIMIT_MACRO || !dd_program_valid(data,n))return false;
    unsigned start=dd_program_offset(bank,slot), end=start+bank->length[slot];
    unsigned total=dd_program_offset(bank,DD_LIMIT_MACRO);
    if(total-bank->length[slot]+n>DD_PROGRAM_BYTES)return false;
    unsigned tail=total-end;
    memmove(bank->data+start+n,bank->data+end,tail);
    if(n)memcpy(bank->data+start,data,n);
    memset(bank->data+start+n+tail,0,DD_PROGRAM_BYTES-start-n-tail);
    bank->length[slot]=n;
    return true;
}
