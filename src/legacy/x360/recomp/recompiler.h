#pragma once

#include "pch.h"
#include "recompiler_config.h"
#include <bitset>

struct RecompilerLocalVariables
{
    bool ctr{};
    bool xer{};
    bool reserved{};
    bool cr[8]{};
    bool r[32]{};
    bool f[32]{};
    bool v[128]{};
    bool env{};
    bool temp{};
    bool vTemp{};
    bool ea{};
};

// Non-volatile registers: r14-r31, f14-f31, v14-v31, v64-v127 (118 bits).
using NvSet = std::bitset<128>;

enum class CSRState
{
    Unknown,
    FPU,
    VMX
};

struct Recompiler
{
    // Enforce In-order Execution of I/O constant for quick comparison
    static constexpr uint32_t c_eieio = 0xAC06007C;
    Image image;
    std::vector<Function> functions;
    std::string out;
    size_t cppFileIndex = 0;
    RecompilerConfig config;
    // Everything the generated code can't do faithfully: printed as a summary at the end, and
    // the generator fails unless allow_unresolved is set.
    std::vector<std::string> problems;
    // Functions whose last instruction falls through into the next one (emitted as a tail call).
    size_t fallThroughs = 0;

    // Functions whose body is a single blr, when elide_empty_functions is set.
    std::unordered_set<size_t> emptyFunctions;
    // Set while a register save/restore helper is being recompiled into its caller
    // (inline_register_thunks); thunkInlineTail when the call was a tail branch (b, or bc without LK).
    bool inliningThunk = false;
    bool thunkInlineTail = false;

    // non_volatile_as_local: functions kept on the context (registers in ctx, not locals), with the
    // non-volatile registers each one names (bit layout in nonvolatile_context.cpp). Calls into one
    // from a local-register function copy those registers to ctx and back.
    std::unordered_map<size_t, NvSet> contextFunctions;
    // The function being emitted is one of contextFunctions.
    bool emittingInContext = false;
    void FindContextFunctions();

    template<class... Args>
    void problem(fmt::format_string<Args...> fmt, Args&&... args)
    {
        problems.push_back(fmt::vformat(fmt.get(), fmt::make_format_args(args...)));
    }

    bool LoadConfig(const std::string_view& configFilePath);

    template<class... Args>
    void print(fmt::format_string<Args...> fmt, Args&&... args)
    {
        fmt::vformat_to(std::back_inserter(out), fmt.get(), fmt::make_format_args(args...));
    }

    template<class... Args>
    void println(fmt::format_string<Args...> fmt, Args&&... args)
    {
        fmt::vformat_to(std::back_inserter(out), fmt.get(), fmt::make_format_args(args...));
        out += '\n';
    }

    void Analyse();

    // Splits functions that were sized past the start of another one; see the definition.
    // Functions sized by analysis (bl targets and the linear scan), and those of them that came from
    // the linear scan (code nobody calls directly). Used by MergeFragments.
    std::unordered_set<size_t> analysedFunctions;
    std::unordered_set<size_t> scanFragments;
    void MergeFragments();
    std::string CalledName(size_t address, const std::string& name) const;
    bool VolatileRegistersToLocals(std::vector<std::string>& texts); // volatile_locals.cpp
    static void WholeRegisters(std::string& text); // whole_registers.cpp
    static void FuseUnalignedVectors(std::string& text, size_t& loads, size_t& stores); // unaligned_vectors.cpp
    void RecompileChunkedByAddress();
    // Functions that came from .pdata (authoritative sizes); used by EmitAnalysis.
    std::unordered_map<size_t, size_t> pdataFunctions; // base -> size from .pdata
    void EmitAnalysis();
    size_t RemoveStaleChunkFiles(const std::set<std::string>& written);
    void SplitStrandedFunctions();

    // TODO: make a RecompileArgs struct instead this is getting messy
    bool Recompile(
        const Function& fn,
        uint32_t base,
        const ppc_insn& insn,
        const uint32_t* data,
        std::unordered_map<uint32_t, RecompilerSwitchTable>::iterator& switchTable,
        RecompilerLocalVariables& localVariables,
        CSRState& csrState);

    bool Recompile(const Function& fn);

    // Returns false when there were problems and allow_unresolved isn't set.
    bool Recompile(const std::filesystem::path& headerFilePath);

    void SaveCurrentOutData(const std::string_view& name = std::string_view());
};
