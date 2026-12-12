#pragma once
#include <cstddef>
#include <cstdint>

namespace edb {
// EDB v15 COMMANDS.DRV (released BOOT v15-20261210) installs this
// 58-byte BASIC command dispatch table at $7ECB..$7F04. The final
// bytes overlap the legacy AutoSequence command/activation addresses.
// Match the actual installation sequence, not arbitrary command values
// or a fixed BASIC interpreter PC. All guest RAM stores still execute.
constexpr std::uint16_t command_table_start = 0x7ecb;
constexpr std::uint8_t command_table[] = {
    0xf6,0x36,0xe5,0xf0,0xe6,0x88,0xe5,0x45,
    0xe6,0xcf,0xe6,0xf4,0xeb,0xf5,0xea,0x49,
    0xe8,0x82,0xed,0xe5,0xed,0xed,0xed,0x58,
    0xef,0x3f,0xe3,0xd4,0xe3,0xe6,0xf8,0xd2,
    0xf9,0x25,0xe7,0x61,0xe7,0x65,0xf3,0x9d,
    0xe6,0x76,0xe6,0x74,0xf9,0xb9,0x7e,0x00,
    0x7e,0x13,0x7e,0x4f,0x7e,0x66,0x7e,0x85,
    0x7e,0x8b
};
constexpr std::uint16_t command_table_end = command_table_start + sizeof(command_table)-1;
static_assert(command_table_end == 0x7f04, "EDB v15 installer range");
class CommandInstallGuard {
    std::size_t next_ = 0;
    unsigned bank_ = 0;
    std::uint16_t pc_ = 0;
public:
    void reset() { next_ = 0; }
    bool active() const { return next_ != 0; }
    bool observe(std::uint16_t address, std::uint8_t data,
                 unsigned bank, std::uint16_t pc, bool signature) {
        if (address < command_table_start || address > command_table_end)
            return false;
        if (!signature) { reset(); return false; }
        if (address == command_table_start) {
            next_ = data == command_table[0] ? 1 : 0;
            bank_ = bank; pc_ = pc;
            return false;
        }
        if (!active()) return false;
        if (bank != bank_ || pc != pc_ ||
            address != command_table_start + next_ ||
            data != command_table[next_]) {
            reset();
            return false;
        }
        ++next_;
        if (next_ == sizeof(command_table)) reset();
        // Require the entire preceding installer prefix before hiding
        // any of the overlapping writes from cartridge observers.
        return address >= 0x7f00;
    }
};
}
