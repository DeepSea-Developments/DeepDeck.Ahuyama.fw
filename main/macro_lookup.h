#pragma once
// Include after server_nvs.h. A persisted ID can outlive deletion or reordering.
// Only copy what was stored. Dynamic key arrays need not have a terminator.
static inline size_t macro_snapshot(dd_macros_lst_t list, uint16_t code,
                                    uint16_t out[MACRO_LEN])
{
    if (!list.item || code < MACRO_BASE_VAL || code > MACRO_HOLD_MAX_VAL)
        return 0;
    for (size_t i = 0; i < list.size; ++i)
    {
        const dd_macros *entry = &list.item[i];
        if (entry->keycode != code)
            continue;
        size_t n = entry->key_len;
        if (!entry->key || n == 0 || n > MACRO_LEN || n + 2 > REPORT_LEN)
            return 0;
        memcpy(out, entry->key, n * sizeof(out[0]));
        return n;
    }
    return 0;
}
