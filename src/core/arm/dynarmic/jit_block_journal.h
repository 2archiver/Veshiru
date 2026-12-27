// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_set>
#include <vector>

#include "common/common_types.h"

namespace Core {

/// Which blocks of a game's code the CPU recompiler has compiled, kept between sessions, so that
/// guest cores with nothing to run compile them again at the next launch, before the game gets
/// there: each block compiled on demand holds the guest thread that needs it.
///
/// From Eglantine (8ffeb17af0). There every core has a code cache of its own and compiles every
/// block for itself; Veshiru's cores share one (Dynarmic::A64::SharedCodeCache), so they share the
/// list and each block is compiled ahead once.
class JitBlockJournal {
public:
    struct Block {
        /// Dynarmic's A64 location descriptor: the address and the FPCR bits the code depends on.
        u64 descriptor;
        /// The block's first instruction. Another one at that address: the list is not this code's.
        u32 first_word;
    };

    /// Where the list is kept; an empty path keeps none. Asked when the game compiles its first
    /// block, when its build ID is known.
    using PathSource = std::function<std::filesystem::path()>;

    static constexpr std::size_t MaxBlocks = std::size_t{1} << 20;
    static constexpr u64 AddressMask = (u64{1} << 56) - 1;

    JitBlockJournal(u64 code_base, u64 code_size, PathSource path_source);
    ~JitBlockJournal();

    JitBlockJournal(const JitBlockJournal&) = delete;
    JitBlockJournal& operator=(const JitBlockJournal&) = delete;

    /// A guest thread needed this block and it was compiled for it.
    void Note(u64 descriptor, u32 first_word);

    /// The next block from earlier sessions that no core has taken, in the order the game first
    /// needed them.
    [[nodiscard]] std::optional<Block> TakeNext();

    /// Leaves the rest of the list to be compiled on demand.
    void StopTaking() {
        m_available.store(0, std::memory_order_release);
    }

    void CountCompiledAhead() {
        m_compiled_ahead.fetch_add(1, std::memory_order_relaxed);
    }

    /// Writes the blocks that are not on disk yet.
    void Flush();

private:
    void Open();
    void Load();
    void WriterLoop(std::stop_token token);
    bool Append(Block block);

    const u64 m_code_base;
    const u64 m_code_size;
    const PathSource m_path_source;

    std::once_flag m_open_once;
    std::filesystem::path m_path;
    /// The list has a file that can be written.
    std::atomic<bool> m_keeping{};

    /// Blocks before this index came from the file and never change; TakeNext reads them unlocked.
    std::atomic<std::size_t> m_available{};
    std::atomic<std::size_t> m_next{};
    std::vector<Block> m_loaded;
    std::atomic<std::size_t> m_compiled_ahead{};

    std::mutex m_mutex;
    std::vector<Block> m_unwritten;
    std::unordered_set<u64> m_known;

    std::mutex m_file_mutex;
    bool m_rewrite{};

    std::mutex m_wait_mutex;
    std::condition_variable_any m_wait;
    std::jthread m_writer;
};

} // namespace Core
