#pragma once
#include <stdint.h>

// 100-page personal stash protocol (no account-wide sharing).
// C->S reuses CCMD_CLICKBUTTON (0x4F): [0x4F][buttonId:u16][param:u32]
// S->C reuses unused opcode 0xAD:       [0xAD][page:u8][maxPages:u8]
constexpr uint8_t PAGED_STASH_COUNT = 100;
constexpr uint16_t PAGED_STASH_BTN_PREV = 0x70;
constexpr uint16_t PAGED_STASH_BTN_NEXT = 0x71;
constexpr uint16_t PAGED_STASH_BTN_JUMP = 0x72;
constexpr uint8_t PAGED_STASH_SCMD_OPCODE = 0xAD;

// Client-side displayed state (updated by S->C 0xAD handler).
namespace D2Client::UI::PagedStashState {
inline uint8_t g_nCurrentPage = 0;
inline uint8_t g_nMaxPages = PAGED_STASH_COUNT;
} // namespace D2Client::UI::PagedStashState
