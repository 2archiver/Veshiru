// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <fmt/format.h>

#include "common/common_types.h"
#include "core/arm/dynarmic/jit_block_journal.h"

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif
#include "dynarmic/interface/A64/a64.h"
#include "dynarmic/interface/exclusive_monitor.h"
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

namespace {

using namespace Dynarmic;
using Core::JitBlockJournal;

struct TemporaryFile {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
                                 fmt::format("veshiru_jit_journal_{:x}", std::random_device{}()) /
                                 "blocks.bin";
    ~TemporaryFile() {
        std::error_code error;
        std::filesystem::remove_all(path.parent_path(), error);
    }
};

std::vector<JitBlockJournal::Block> TakeAll(JitBlockJournal& journal) {
    std::vector<JitBlockJournal::Block> blocks;
    while (const auto block = journal.TakeNext()) {
        blocks.push_back(*block);
    }
    return blocks;
}

constexpr u64 Functions = 2000;
constexpr u64 Base = 0x1000;

/// movz x1, #i; add x0, x0, x1; b next ... svc #0
class Env final : public A64::UserCallbacks {
public:
    A64::Jit* jit{};
    std::atomic<bool> stopped{};
    std::vector<u64> compiled;

    std::optional<std::uint32_t> MemoryReadCode(u64 vaddr) override {
        const u64 index = (vaddr - Base) / 16;
        if (index >= Functions) {
            return 0xD4000001U;
        }
        const std::array<u32, 4> code{0xD2800001U | static_cast<u32>(index & 0xFFFF) << 5,
                                      0x8B010000U, 0x14000002U, 0xD503201FU};
        return code[(vaddr - Base) / 4 % 4];
    }
    void BlockCompiled(u64 descriptor) override {
        compiled.push_back(descriptor);
    }
    u64 MemoryRead(u64, size_t) override {
        return 0;
    }
    A64::Vector MemoryRead128(u64) override {
        return {};
    }
    void MemoryWrite(u64, u64, size_t) override {}
    void MemoryWrite128(u64, A64::Vector) override {}
    void CallSVC(std::uint32_t) override {
        stopped = true;
        jit->HaltExecution();
    }
    void ExceptionRaised(u64, A64::Exception) override {
        stopped = true;
        jit->HaltExecution();
    }
    void AddTicks(u64) override {}
    u64 GetTicksRemaining() override {
        return 0;
    }
    u64 GetCNTPCT() override {
        return 0;
    }
};

struct Cpu {
    Cpu(ExclusiveMonitor& monitor, const std::shared_ptr<A64::SharedCodeCache>& cache, u8 id) {
        A64::UserConfig config{};
        config.callbacks = &env;
        config.global_monitor = &monitor;
        config.processor_id = id;
        config.shared_code_cache = cache;
        config.code_cache_size = 32 * 1024 * 1024;
        config.enable_cycle_counting = false;
        config.fast_dispatch_table_bits = 16;
        config.compact_block_exits = true;
        config.far_code = true;
        config.host_call_return = true;
        jit.emplace(config);
        env.jit = &*jit;
    }

    u64 Run() {
        jit->SetPC(Base);
        jit->SetRegister(0, 0);
        env.stopped = false;
        while (!env.stopped) {
            jit->Run();
        }
        return jit->GetRegister(0);
    }

    Env env;
    std::optional<A64::Jit> jit;
};

constexpr u64 Expected = Functions * (Functions - 1) / 2;

} // Anonymous namespace

TEST_CASE("JitBlockJournal: blocks come back in order, at the code's new address",
          "[core][jit_journal]") {
    const TemporaryFile file;
    const auto path = [&file] { return file.path; };
    constexpr u64 Fpcr = u64{3} << 59;
    {
        JitBlockJournal journal{0x8000'0000, 0x10000, path};
        journal.Note(0x8000'0100, 1);
        journal.Note(0x8000'0010 | Fpcr, 2);
        journal.Note(0x8000'0100, 1);
        journal.Note(0x9000'0000, 3); // another module's
        CHECK_FALSE(journal.TakeNext());
    }
    {
        JitBlockJournal journal{0x4000'0000, 0x10000, path};
        CHECK_FALSE(journal.TakeNext());
        journal.Note(0x4000'0200, 4); // the first block opens the file
        const auto blocks = TakeAll(journal);
        REQUIRE(blocks.size() == 2);
        CHECK(blocks[0].descriptor == 0x4000'0100);
        CHECK(blocks[0].first_word == 1);
        CHECK(blocks[1].descriptor == (0x4000'0010 | Fpcr));
    }
    JitBlockJournal journal{0, 0x10000, path};
    journal.Note(0x100, 1);
    CHECK(TakeAll(journal).size() == 3);
}

TEST_CASE("JitBlockJournal: a damaged list keeps what came before the damage",
          "[core][jit_journal]") {
    const TemporaryFile file;
    const auto path = [&file] { return file.path; };
    {
        JitBlockJournal journal{0, 0x10000, path};
        for (u64 i = 0; i < 100; ++i) {
            journal.Note(i * 4, static_cast<u32>(i));
        }
    }
    std::filesystem::resize_file(file.path, 8 + 16 * 60 + 5);
    {
        JitBlockJournal journal{0, 0x10000, path};
        journal.Note(0x4000, 7);
        CHECK(TakeAll(journal).size() == 60);
    }
    {
        JitBlockJournal journal{0, 0x10000, path};
        journal.Note(0, 0);
        CHECK(TakeAll(journal).size() == 61);
    }
    std::ofstream{file.path, std::ios::binary} << "something else entirely";
    JitBlockJournal journal{0, 0x10000, path};
    journal.Note(0, 0);
    CHECK(TakeAll(journal).empty());
}

TEST_CASE("A64: blocks compiled ahead are not compiled again when the guest needs them",
          "[core][jit_journal]") {
    ExclusiveMonitor monitor{3};
    std::vector<u64> blocks;
    {
        const auto cache = A64::MakeSharedCodeCache();
        if (!cache) {
            SKIP("This build does not share executable memory");
        }
        Cpu cpu{monitor, cache, 0};
        CHECK(cpu.Run() == Expected);
        blocks = cpu.env.compiled;
        CHECK(blocks.size() == Functions + 1);
        CHECK(cpu.Run() == Expected);
        CHECK(cpu.env.compiled.size() == blocks.size());
    }
    SECTION("before it runs") {
        const auto cache = A64::MakeSharedCodeCache();
        Cpu idle{monitor, cache, 0};
        Cpu cpu{monitor, cache, 1};
        for (const u64 block : blocks) {
            REQUIRE(idle.jit->CompileAhead(block));
            REQUIRE(idle.jit->CompileAhead(block));
        }
        CHECK(cpu.Run() == Expected);
        CHECK(cpu.env.compiled.empty());
        CHECK(idle.env.compiled.empty());
    }
    SECTION("while it runs, with invalidations") {
        const auto cache = A64::MakeSharedCodeCache();
        Cpu idle{monitor, cache, 0};
        Cpu cpu{monitor, cache, 1};
        std::atomic<bool> done{};
        std::thread ahead{[&] {
            while (!done) {
                for (const u64 block : blocks) {
                    (void)idle.jit->CompileAhead(block);
                }
            }
        }};
        u64 wrong = 0;
        for (int round = 0; round < 200; ++round) {
            wrong += cpu.Run() != Expected;
            cpu.jit->InvalidateCacheRange(Base + round * 64, 4096);
        }
        done = true;
        ahead.join();
        CHECK(wrong == 0);
    }
}
