// ESP-IDF 5.1 Bluedroid adapter. A saved peer alone is insufficient.
// Require the current LE connection, known key and live encryption.
#include "stack/btm_api.h"
#include <stdbool.h>
#include <stdint.h>

bool dd_bond_encrypted(uint8_t addr[6])
{
    uint8_t flags=0;
    const uint8_t required=BTM_SEC_FLAG_ENCRYPTED | BTM_SEC_FLAG_LKEY_KNOWN;
    return BTM_IsAclConnectionUp(addr,BT_TRANSPORT_LE) &&
           BTM_GetSecurityFlagsByTransport(addr,&flags,BT_TRANSPORT_LE) &&
           (flags & required)==required;
}
