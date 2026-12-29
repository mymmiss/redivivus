#include "Source/D2Common/DataTbls/CustomTbls.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Hell/D2Hell.h"
#include "Source/Fog/Fog.h"
#include "Source/D2Common/D2Common.globals.h"
#include <string.h>
#include <stdio.h>

#ifndef D2_FREE_POOL_AT
#define D2_FREE_POOL_AT(pPool, p, szFile, nLine) Fog::Memory::FreeServerMemory((pPool), (p), (szFile), (nLine), 0)
#endif

namespace D2Common::DATATBLS::CustomTbls {

static D2CustomConfigTxt* s_pTxtCustomConfig = nullptr;
static int s_nTxtCustomConfigCount = 0;

static bool sCheckTableFileExists(D2PoolManagerStrc* pMemory, const char* szTableName, const char* szExt) {
    uint32_t nSize = 0;
    void* pProbe = DataTbls::ArchiveLoadDataTables(
        pMemory,
        const_cast<char*>(szTableName),
        const_cast<char*>(szExt),
        &nSize,
        const_cast<char*>(".\\DATATBLS\\CustomTbls.cpp"),
        __LINE__);
    if (!pProbe) {
        return false;
    }
    D2_FREE_POOL_AT(pMemory, pProbe, ".\\DATATBLS\\CustomTbls.cpp", __LINE__);
    return true;
}

void* __stdcall CompileCustomTxtOptional(
    D2PoolManagerStrc* pMemory,
    const char* szTableName,
    D2BinFieldInputStrc* pBinFieldInput,
    int* pnRecordCount,
    int32_t nRecordSize)
{
    if (pnRecordCount) {
        *pnRecordCount = 0;
    }
    if (!szTableName || !pBinFieldInput || nRecordSize <= 0) {
        return nullptr;
    }

    const bool bUseTxt = (MonsterTbls::sgtDataTables.bUseTxt != 0);
    if (bUseTxt) {
        if (!sCheckTableFileExists(pMemory, szTableName, ".txt")) {
            return nullptr;
        }
    } else {
        if (!sCheckTableFileExists(pMemory, szTableName, ".bin")) {
            return nullptr;
        }
    }

    return DataTbls::CompileTxt(
        pMemory,
        const_cast<char*>(szTableName),
        pBinFieldInput,
        pnRecordCount,
        nRecordSize);
}

void __stdcall InitCustomTxtFiles(D2PoolManagerStrc* pMemory) {
    // 1) Example custom table: data\global\excel\customconfig.txt -> customconfig.bin
    D2BinFieldInputStrc aCustomConfigFields[] = {
        { "Key",    FIELDTYPE_ASCII, 31, offsetof(D2CustomConfigTxt, szKey),    0 },
        { "IntVal", FIELDTYPE_INT,    0, offsetof(D2CustomConfigTxt, nIntVal),  0 },
        { "Param1", FIELDTYPE_INT,    0, offsetof(D2CustomConfigTxt, nParam1),  0 },
        { "Param2", FIELDTYPE_INT,    0, offsetof(D2CustomConfigTxt, nParam2),  0 },
        { "Param3", FIELDTYPE_INT,    0, offsetof(D2CustomConfigTxt, nParam3),  0 },
        { "StrVal", FIELDTYPE_ASCII, 63, offsetof(D2CustomConfigTxt, szStrVal), 0 },
        { "end",    FIELDTYPE_END,     0, 0,                                     0 }
    };

    s_pTxtCustomConfig = static_cast<D2CustomConfigTxt*>(
        CompileCustomTxtOptional(
            pMemory,
            "customconfig",
            aCustomConfigFields,
            &s_nTxtCustomConfigCount,
            static_cast<int32_t>(sizeof(D2CustomConfigTxt))));

    // Add additional custom .txt -> .bin tables below following the same pattern.
}

void __stdcall FreeCustomTxtFiles() {
    if (s_pTxtCustomConfig) {
        DataTbls::UnloadBin(s_pTxtCustomConfig);
        s_pTxtCustomConfig = nullptr;
        s_nTxtCustomConfigCount = 0;
    }
}

int __stdcall GetCustomConfigCount() {
    return s_nTxtCustomConfigCount;
}

const D2CustomConfigTxt* __stdcall GetCustomConfigLine(int nIndex) {
    if (!s_pTxtCustomConfig || nIndex < 0 || nIndex >= s_nTxtCustomConfigCount) {
        return nullptr;
    }
    return &s_pTxtCustomConfig[nIndex];
}

const D2CustomConfigTxt* __stdcall FindCustomConfig(const char* szKey) {
    if (!s_pTxtCustomConfig || !szKey || !szKey[0]) {
        return nullptr;
    }
    for (int i = 0; i < s_nTxtCustomConfigCount; ++i) {
        if (_stricmp(s_pTxtCustomConfig[i].szKey, szKey) == 0) {
            return &s_pTxtCustomConfig[i];
        }
    }
    return nullptr;
}

int32_t __stdcall GetCustomConfigInt(const char* szKey, int32_t nDefault) {
    const D2CustomConfigTxt* pRow = FindCustomConfig(szKey);
    return pRow ? pRow->nIntVal : nDefault;
}

const char* __stdcall GetCustomConfigStr(const char* szKey, const char* szDefault) {
    const D2CustomConfigTxt* pRow = FindCustomConfig(szKey);
    return (pRow && pRow->szStrVal[0]) ? pRow->szStrVal : szDefault;
}

} // namespace D2Common::DATATBLS::CustomTbls
