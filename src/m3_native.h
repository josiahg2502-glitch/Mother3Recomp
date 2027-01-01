#pragma once
#include <cstddef>
#include <cstdint>

// The build holds machine code made from the English v1.3 cartridge. The original and the other
// translations share nearly all of it: what they left alone runs natively too, the rest is interpreted.
namespace m3native {
// Compares the loaded ROM with the fingerprints and sets the runtime's filter. False where too little matches.
bool attach(const std::uint8_t* rom, std::size_t size);
// The engine the HD view and the extras reach into is the one they were written for.
bool same_engine(const std::uint8_t* rom, std::size_t size);
}
