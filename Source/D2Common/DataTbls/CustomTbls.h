#pragma once
#include <cstdint>
#include <cstddef>
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Common/D2Common.h"

namespace D2Common::DATATBLS::CustomTbls {

// Example custom table row: data\global\excel\customconfig.txt -> customconfig.bin
// Columns: Key (string 32), IntVal (int32), Param1 (int32), Param2 (int32), Param3 (int32), StrVal (string 64)
#pragma pack(push, 1)
struct D2CustomConfigTxt {
    char szKey[32];
    int32_t nIntVal;
    int32_t nParam1;
    int32_t nParam2;
    int32_t nParam3;
    char szStrVal[64];
};
#pragma pack(pop)

// Safe optional TXT->BIN compiler: returns nullptr (without halting) if neither .txt nor .bin exists.
// Any new custom .txt table can be registered in InitCustomTxtFiles() using this helper.
void* __stdcall CompileCustomTxtOptional(
    D2PoolManagerStrc* pMemory,
    const char* szTableName,
    D2BinFieldInputStrc* pBinFieldInput,
    int* pnRecordCount,
    int32_t nRecordSize);

void __stdcall InitCustomTxtFiles(D2PoolManagerStrc* pMemory);
void __stdcall FreeCustomTxtFiles();

// Built-in customconfig.txt -> customconfig.bin query helpers (usable from both D2Client & D2Game/Server)
int __stdcall GetCustomConfigCount();
const D2CustomConfigTxt* __stdcall GetCustomConfigLine(int nIndex);
const D2CustomConfigTxt* __stdcall FindCustomConfig(const char* szKey);
int32_t __stdcall GetCustomConfigInt(const char* szKey, int32_t nDefault);
const char* __stdcall GetCustomConfigStr(const char* szKey, const char* szDefault);

} // namespace D2Common::DATATBLS::CustomTbls
