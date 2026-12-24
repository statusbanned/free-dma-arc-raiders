// Appended to the build-directory copy of DMALibrary's InputManager.cpp.
// Reuse InitKeyboard's discovery, but read only the selected virtual key without
// its 100 ms polling cache. A failed read must never retain a pressed state.
bool c_keys::ReadKeyState(uint32_t virtual_key_code, bool& down)
{
    down = false;
    if (virtual_key_code >= 256 || gafAsyncKeyStateExport <= 0x7FFFFFFFFFFF || !win_logon_pid || !mem.vHandle)
        return false;
    uint8_t value = 0;
    DWORD got = 0;
    const bool ok = VMMDLL_MemReadEx(mem.vHandle,
        win_logon_pid | VMMDLL_PID_PROCESS_WITH_KERNELMEMORY,
        gafAsyncKeyStateExport + virtual_key_code / 4,
        &value, 1, &got, VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING | VMMDLL_FLAG_NOCACHEPUT) && got == 1;
    down = ok && (value & (1u << ((virtual_key_code % 4) * 2))) != 0;
    return ok;
}

bool c_keys::ReadKeyBitmap(uint8_t* output, unsigned size)
{
    if (!output || size != 64 || gafAsyncKeyStateExport <= 0x7FFFFFFFFFFF || !win_logon_pid || !mem.vHandle)
        return false;
    DWORD got = 0;
    return VMMDLL_MemReadEx(mem.vHandle, win_logon_pid | VMMDLL_PID_PROCESS_WITH_KERNELMEMORY,
        gafAsyncKeyStateExport, output, size, &got,
        VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING | VMMDLL_FLAG_NOCACHEPUT) && got == size;
}
