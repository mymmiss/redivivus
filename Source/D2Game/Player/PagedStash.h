#pragma once
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include <unordered_map>
#include <vector>
#include <ctype.h>

#include "Source/D2Headers/PagedStash.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Game/Player/PlayerSave.h"

#ifndef INVENTORY_PAGE_STASH
#define INVENTORY_PAGE_STASH 4
#endif

namespace D2Game::PLAYER::PagedStash {

struct StashBook {
    bool loaded = false;
    uint8_t curPage = 0;
    std::vector<uint8_t> pages[PAGED_STASH_COUNT];
};

inline std::unordered_map<std::string, StashBook>& GetBooks() {
    static std::unordered_map<std::string, StashBook> s_books;
    return s_books;
}

inline std::string NormalizeName(const char* szName) {
    std::string out;
    if (!szName) return out;
    for (const char* p = szName; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (isalnum(c) || c == '_' || c == '-') {
            out.push_back((char)tolower(c));
        }
    }
    return out;
}

inline std::string GetPlayerKey(::UNIT* pPlayer) {
    if (!pPlayer) return "";
    D2UnitDataPlayerStrc* pData = D2Common::Units::UnitGetPlayerInfo(pPlayer);
    if (!pData) return "";
    return NormalizeName(pData->szCharName);
}

inline std::string GetStashFilePath(const std::string& key) {
    CreateDirectoryA("stash", nullptr);
    return std::string("stash\\") + key + ".d2p";
}

inline void LoadBookFromDisk(const std::string& key, StashBook& book) {
    if (book.loaded || key.empty()) return;
    book.loaded = true;
    FILE* f = fopen(GetStashFilePath(key).c_str(), "rb");
    if (!f) return;
    char magic[4] = {};
    uint16_t curPage = 0;
    uint16_t count = 0;
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "TS01", 4) != 0 ||
        fread(&curPage, 2, 1, f) != 1 || fread(&count, 2, 1, f) != 1) {
        fclose(f);
        return;
    }
    if (curPage >= PAGED_STASH_COUNT) curPage = 0;
    book.curPage = (uint8_t)curPage;
    const uint32_t nToRead = count < PAGED_STASH_COUNT ? count : PAGED_STASH_COUNT;
    for (uint32_t i = 0; i < nToRead; ++i) {
        uint32_t sz = 0;
        if (fread(&sz, 4, 1, f) != 1) break;
        if (sz > 0 && sz < 4 * 1024 * 1024) {
            book.pages[i].resize(sz);
            if (fread(book.pages[i].data(), 1, sz, f) != sz) {
                book.pages[i].clear();
                break;
            }
        } else {
            book.pages[i].clear();
        }
    }
    fclose(f);
}

inline void SaveBookToDisk(const std::string& key, const StashBook& book) {
    if (key.empty()) return;
    FILE* f = fopen(GetStashFilePath(key).c_str(), "wb");
    if (!f) return;
    const char magic[4] = {'T', 'S', '0', '1'};
    const uint16_t curPage = book.curPage;
    const uint16_t count = PAGED_STASH_COUNT;
    fwrite(magic, 1, 4, f);
    fwrite(&curPage, 2, 1, f);
    fwrite(&count, 2, 1, f);
    for (uint32_t i = 0; i < PAGED_STASH_COUNT; ++i) {
        const uint32_t sz = (uint32_t)book.pages[i].size();
        fwrite(&sz, 4, 1, f);
        if (sz > 0) {
            fwrite(book.pages[i].data(), 1, sz, f);
        }
    }
    fclose(f);
}

inline void SnapshotLivePage(::UNIT* pPlayer, StashBook& book) {
    if (!pPlayer || !pPlayer->pInventory) return;
    std::vector<uint8_t> buf;
    buf.push_back('J');
    buf.push_back('M');
    buf.push_back(0);
    buf.push_back(0);
    uint16_t nItems = 0;
    uint8_t tmp[8192];
    for (::UNIT* pItem = D2Common::INVENTORY::Inventory::GetFirstItem(pPlayer->pInventory);
         pItem;
         pItem = D2Common::INVENTORY::Inventory::GetNextItem(pItem)) {
        if (D2Common::ITEMS::Items::GetContainingInventoryPage(pItem) != INVENTORY_PAGE_STASH) {
            continue;
        }
        int32_t nLen = D2Common::ITEMS::Items::SerializeItem(pItem, tmp, sizeof(tmp), (D2StatListExStrc*)1, 1, 0);
        if (nLen > 0) {
            buf.insert(buf.end(), tmp, tmp + nLen);
            ++nItems;
        }
    }
    if (nItems == 0) {
        book.pages[book.curPage].clear();
        fprintf(stderr, "[paged-stash] snapshot page=%u items=0\n", (unsigned)book.curPage);
        fflush(stderr);
        return;
    }
    buf[2] = (uint8_t)(nItems & 0xFF);
    buf[3] = (uint8_t)((nItems >> 8) & 0xFF);
    fprintf(stderr, "[paged-stash] snapshot page=%u items=%u bytes=%zu\n", (unsigned)book.curPage, (unsigned)nItems, buf.size());
    fflush(stderr);
    book.pages[book.curPage].swap(buf);
}

inline void ClearLivePage(::SGAMEDATA* pGame, ::UNIT* pPlayer, SCLIENT* pClient) {
    if (!pPlayer || !pPlayer->pInventory) return;
    std::vector<::UNIT*> toRemove;
    for (::UNIT* pItem = D2Common::INVENTORY::Inventory::GetFirstItem(pPlayer->pInventory);
         pItem;
         pItem = D2Common::INVENTORY::Inventory::GetNextItem(pItem)) {
        if (D2Common::ITEMS::Items::GetContainingInventoryPage(pItem) == INVENTORY_PAGE_STASH) {
            toRemove.push_back(pItem);
        }
    }
    for (::UNIT* pItem : toRemove) {
        if (pClient) {
            // SCMD_REMOVEUNIT (0x0A) removes the item cleanly from client memory.
            // (SendRemoveItemFromContainer sends action 5, which puts the item on the cursor!)
            GAME::SCmd::SendRemoveUnit(pClient, 0x0A, UNIT_ITEM, pItem->dwId);
        }
        D2Common::INVENTORY::Inventory::RemoveItem(pPlayer->pInventory, pItem);
        UNIT::SUnit::FreeServerUnit(pGame, pItem);
    }
    fprintf(stderr, "[paged-stash] clear removed=%zu\n", toRemove.size());
    fflush(stderr);
}

inline void RestoreLivePage(::SGAMEDATA* pGame, ::UNIT* pPlayer, SCLIENT* pClient, const std::vector<uint8_t>& blob) {
    if (blob.size() < 4 || blob[0] != 'J' || blob[1] != 'M') return;
    uint32_t nBytesConsumed = 0;
    // Format 0x60 is 1.10-1.14d item list format (PlrSaveRestoreItemsFromStream is only for legacy 0x47).
    int nRc = PlayerSave::PlrSaveLoadItemListFromStream(pGame, pPlayer, (uint8_t*)blob.data(), 0x60, (int32_t)blob.size(), 0, &nBytesConsumed);
    fprintf(stderr, "[paged-stash] restore bytes=%zu rc=%d consumed=%u\n", blob.size(), nRc, nBytesConsumed);
    fflush(stderr);
    if (!pClient || !pPlayer->pInventory) return;
    for (::UNIT* pItem = D2Common::INVENTORY::Inventory::GetFirstItem(pPlayer->pInventory);
         pItem;
         pItem = D2Common::INVENTORY::Inventory::GetNextItem(pItem)) {
        if (D2Common::ITEMS::Items::GetContainingInventoryPage(pItem) == INVENTORY_PAGE_STASH) {
            // Action 4 (PutInContainer) must use SCMD 0x9C (SendItemPutInContainer), NOT 0x9D!
            GAME::SCmd::SendItemPutInContainer(pClient, pPlayer, pItem, (eD2ItemFlag)0);
        }
    }
}

inline void SyncClient(::UNIT* pPlayer, StashBook& book) {
    SCLIENT* pClient = UNIT::SUnit::UnitGetClientDebug(pPlayer, ".\\PLAYER\\PagedStash.h", __LINE__);
    if (pClient) {
        GAME::SCmd::SendPagedStashSync(pClient, book.curPage, PAGED_STASH_COUNT);
    }
}

inline void OnPlayerOpenStash(::UNIT* pPlayer) {
    std::string key = GetPlayerKey(pPlayer);
    if (key.empty()) return;
    StashBook& book = GetBooks()[key];
    LoadBookFromDisk(key, book);
    fprintf(stderr, "[paged-stash] open key=%s curPage=%u\n", key.c_str(), (unsigned)book.curPage);
    fflush(stderr);
    SyncClient(pPlayer, book);
}

inline void OnPlayerSave(::UNIT* pPlayer) {
    std::string key = GetPlayerKey(pPlayer);
    if (key.empty()) return;
    StashBook& book = GetBooks()[key];
    LoadBookFromDisk(key, book);
    fprintf(stderr, "[paged-stash] save key=%s curPage=%u\n", key.c_str(), (unsigned)book.curPage);
    fflush(stderr);
    SnapshotLivePage(pPlayer, book);
    SaveBookToDisk(key, book);
}

inline void SwitchPage(::SGAMEDATA* pGame, ::UNIT* pPlayer, int targetPage) {
    if (!pGame || !pPlayer || !pPlayer->pInventory) return;
    std::string key = GetPlayerKey(pPlayer);
    if (key.empty()) return;
    StashBook& book = GetBooks()[key];
    LoadBookFromDisk(key, book);

    int wrapped = targetPage % PAGED_STASH_COUNT;
    if (wrapped < 0) wrapped += PAGED_STASH_COUNT;
    if ((uint8_t)wrapped == book.curPage) {
        SyncClient(pPlayer, book);
        return;
    }

    SCLIENT* pClient = UNIT::SUnit::UnitGetClientDebug(pPlayer, ".\\PLAYER\\PagedStash.h", __LINE__);
    SnapshotLivePage(pPlayer, book);
    ClearLivePage(pGame, pPlayer, pClient);
    book.curPage = (uint8_t)wrapped;
    RestoreLivePage(pGame, pPlayer, pClient, book.pages[book.curPage]);
    SaveBookToDisk(key, book);
    SyncClient(pPlayer, book);
}

inline void HandleButton(::SGAMEDATA* pGame, ::UNIT* pPlayer, uint16_t nButtonId, uint32_t nParam) {
    std::string key = GetPlayerKey(pPlayer);
    if (key.empty()) return;
    StashBook& book = GetBooks()[key];
    LoadBookFromDisk(key, book);
    if (nButtonId == PAGED_STASH_BTN_PREV) {
        SwitchPage(pGame, pPlayer, (int)book.curPage - 1);
    } else if (nButtonId == PAGED_STASH_BTN_NEXT) {
        SwitchPage(pGame, pPlayer, (int)book.curPage + 1);
    } else if (nButtonId == PAGED_STASH_BTN_JUMP) {
        SwitchPage(pGame, pPlayer, (int)nParam);
    }
}

} // namespace D2Game::PLAYER::PagedStash
