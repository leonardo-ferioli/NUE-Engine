// The generated text: the functions one by one, then the files (emitter.h says what goes inside a function).
//
//   <name>_0000.cpp ...     the functions, split by address (Config::chunk_bytes) so that a change rebuilds one file
//   <name>.h                their declarations
//   <name>_table.cpp        <name>_functions, <name>_function_count, <name>_image, <name>_module (X64Module)
//   <name>_files.txt        the .cpp files, one per line, for a build that does not know how many there are
#pragma once
#include "emitter.h"

namespace nue::x64recomp {

class CalleeChanges;                         // recomp/locals.h

class Output {                               // of one function
public:
    std::string text;
    std::vector<std::string> problems;
    unsigned temporaries = 0;                // numbers names that must differ inside the function
    void line(const std::string& s) { text += "    "; text += s; text += '\n'; }
};

// recomp/emit_function.cpp. `changes` null: the registers stay in the context; else they go into C++ variables where that is possible (--fast).
void emit_function(const Program& program, const Function& function, const CalleeChanges* changes, Output& out);

// All the files. What could not be translated goes to `problems`; false, with `error`, only when a file could not be written.
bool write_code(const Program& program, std::vector<std::string>& problems, std::string& error);     // recomp/output.cpp
bool write_if_changed(const std::string& path, const std::string& content, std::string& error);

}  // namespace nue::x64recomp
