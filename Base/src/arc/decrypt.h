#pragma once
#include <cstdint>
#include <string>
#include <vector>

// C++20, Windows x64, BasePanel: ARC Raiders (CL-1479628) live decrypt/name helpers.
// All reads go through MemoryReader (DmaClient, read-only).

namespace arc_live {

bool read_u64(std::uint64_t address, std::uint64_t& out);
bool read_u32(std::uint64_t address, std::uint32_t& out);
bool read_u16(std::uint64_t address, std::uint16_t& out);
bool read_u8(std::uint64_t address, std::uint8_t& out);
bool read_bytes(std::uint64_t address, void* out, std::size_t size);

bool is_user_pointer(std::uint64_t p);

// Computes GObjects.Address from the CL-1479628 static .data inputs.
// Returns 0 if the inputs are unreadable or fail sanity checks.
std::uint64_t decrypt_gobjects_address();
void adopt_gobjects_address(std::uint64_t address);
void forget_gobjects_address();
bool read_gobjects_info(std::uint64_t& objects_chunks, std::uint32_t& num_elements);

// UObject helper fields (encrypted 4-slot header, CL-1479628).
std::uint32_t object_slot_index(std::uint64_t object);
std::uint64_t object_class(std::uint64_t object);
std::string object_name(std::uint64_t object);
std::string class_name(std::uint64_t object);

// GNames/FName resolver (encrypted name pool, CL-1479628).
std::string fname_string(std::uint32_t index);
// Scatter-batched FName/object-name/class resolution for many objects at once
// (one to three DMA transactions instead of several serial reads per object).
void fname_strings_batch(const std::vector<std::uint32_t>& indices,
    std::vector<std::string>& out);
void object_classes_batch(const std::vector<std::uint64_t>& objects,
    std::vector<std::uint64_t>& classes);
void object_names_batch(const std::vector<std::uint64_t>& objects,
    std::vector<std::string>& names);

// FObfuscatedString at APlayerState::PlayerNamePrivate (0x470).
// Returns UTF-8 (non-ASCII names are encoded, unlike the old byte-only decoder).
std::string decode_player_name_raw(const std::uint16_t* chars, std::size_t count);
std::string decode_player_name(std::uint64_t player_state, std::uint64_t field_offset = 0x470);

void reset_caches();

} // namespace arc_live
