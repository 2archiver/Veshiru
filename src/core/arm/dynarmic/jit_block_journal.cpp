// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/arm/dynarmic/jit_block_journal.h"

#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <system_error>
#include <utility>

#include "common/cityhash.h"
#include "common/logging.h"
#include "common/thread.h"

namespace Core {

namespace {

constexpr std::array<char, 8> Magic{'V', 'S', 'H', 'J', 'I', 'T', 'B', '1'};
constexpr auto WriteInterval = std::chrono::seconds{10};

struct Record {
    /// As in Block, with the address relative to the game's code: games load at another address
    /// every time.
    u64 descriptor;
    u32 first_word;
    u32 check;
};
static_assert(sizeof(Record) == 16);

u32 Check(const Record& record) {
    std::array<char, 12> bytes;
    std::memcpy(bytes.data(), &record.descriptor, sizeof(record.descriptor));
    std::memcpy(bytes.data() + sizeof(record.descriptor), &record.first_word,
                sizeof(record.first_word));
    return static_cast<u32>(Common::CityHash64(bytes.data(), bytes.size()));
}

} // Anonymous namespace

JitBlockJournal::JitBlockJournal(u64 code_base, u64 code_size, PathSource path_source)
    : m_code_base{code_base}, m_code_size{code_size}, m_path_source{std::move(path_source)} {}

JitBlockJournal::~JitBlockJournal() {
    if (m_writer.joinable()) {
        m_writer.request_stop();
        m_writer.join();
    }
    Flush();
    if (!m_loaded.empty()) {
        LOG_INFO(Core_ARM, "JIT journal: {} of {} known blocks were compiled ahead of the game",
                 m_compiled_ahead.load(std::memory_order_relaxed), m_loaded.size());
    }
}

void JitBlockJournal::Note(u64 descriptor, u32 first_word) {
    const u64 address = descriptor & AddressMask;
    if (address < m_code_base || address - m_code_base >= m_code_size) {
        return;
    }
    std::call_once(m_open_once, [this] { Open(); });
    if (!m_keeping.load(std::memory_order_acquire)) {
        return;
    }
    std::scoped_lock lock{m_mutex};
    if (Append({descriptor, first_word})) {
        m_unwritten.push_back({descriptor, first_word});
    }
}

std::optional<JitBlockJournal::Block> JitBlockJournal::TakeNext() {
    const std::size_t available = m_available.load(std::memory_order_acquire);
    if (m_next.load(std::memory_order_relaxed) >= available) {
        return std::nullopt;
    }
    const std::size_t index = m_next.fetch_add(1, std::memory_order_relaxed);
    if (index >= available) {
        return std::nullopt;
    }
    return m_loaded[index];
}

bool JitBlockJournal::Append(Block block) {
    return m_known.size() < MaxBlocks && m_known.insert(block.descriptor).second;
}

void JitBlockJournal::Open() {
    auto path = m_path_source ? m_path_source() : std::filesystem::path{};
    if (path.empty()) {
        return;
    }
    m_path = std::move(path);
    Load();
    m_keeping.store(true, std::memory_order_release);
    m_writer = std::jthread{[this](std::stop_token token) { WriterLoop(token); }};
}

void JitBlockJournal::Load() {
    std::scoped_lock file_lock{m_file_mutex};
    std::ifstream in{m_path, std::ios::binary};
    if (!in) {
        m_rewrite = true;
        return;
    }
    std::array<char, 8> magic{};
    in.read(magic.data(), magic.size());
    m_rewrite = !in || magic != Magic;
    std::scoped_lock lock{m_mutex};
    while (!m_rewrite && m_loaded.size() < MaxBlocks) {
        Record record{};
        in.read(reinterpret_cast<char*>(&record), sizeof(record));
        if (in.gcount() == 0) {
            break;
        }
        const u64 offset = record.descriptor & AddressMask;
        if (in.gcount() != sizeof(record) || record.check != Check(record) ||
            offset >= m_code_size) {
            // Cut short by a crash, or not this game's: what came before it is still good.
            m_rewrite = true;
            break;
        }
        const Block block{(record.descriptor & ~AddressMask) | (m_code_base + offset),
                          record.first_word};
        if (Append(block)) {
            m_loaded.push_back(block);
        }
    }
    if (m_rewrite) {
        m_unwritten = m_loaded;
    }
    m_available.store(m_loaded.size(), std::memory_order_release);
    LOG_INFO(Core_ARM, "JIT journal: {} blocks known from earlier sessions", m_loaded.size());
}

void JitBlockJournal::Flush() {
    std::scoped_lock file_lock{m_file_mutex};
    if (!m_keeping.load(std::memory_order_acquire)) {
        return;
    }
    std::vector<Block> blocks;
    {
        std::scoped_lock lock{m_mutex};
        blocks.swap(m_unwritten);
    }
    if (blocks.empty()) {
        return;
    }
    std::vector<Record> records;
    records.reserve(blocks.size());
    for (const Block& block : blocks) {
        Record record{(block.descriptor & ~AddressMask) |
                          ((block.descriptor & AddressMask) - m_code_base),
                      block.first_word, 0};
        record.check = Check(record);
        records.push_back(record);
    }
    std::error_code error;
    std::filesystem::create_directories(m_path.parent_path(), error);
    std::ofstream out{m_path, std::ios::binary | (m_rewrite ? std::ios::trunc : std::ios::app)};
    if (m_rewrite) {
        out.write(Magic.data(), Magic.size());
    }
    out.write(reinterpret_cast<const char*>(records.data()),
              static_cast<std::streamsize>(records.size() * sizeof(Record)));
    out.close();
    if (!out) {
        LOG_WARNING(Core_ARM, "JIT journal: could not write the block list; keeping none");
        m_keeping.store(false, std::memory_order_release);
        return;
    }
    m_rewrite = false;
}

void JitBlockJournal::WriterLoop(std::stop_token token) {
    Common::SetCurrentThreadName("JitJournal");
    while (!token.stop_requested()) {
        {
            std::unique_lock lock{m_wait_mutex};
            m_wait.wait_for(lock, token, WriteInterval, [] { return false; });
        }
        Flush();
    }
}

} // namespace Core
