// `traces` of the configuration: what earlier runs had to interpret.
#pragma once

#include "config/config.hpp"

namespace nue::legacy::sm83::recomp {

// Reads the files of `config->traces` into its entries (EntryFrom::trace) and its ram_code. Several traces are one: an operand that was another one in another run changes. False with a message.
bool read_traces(Config* config, std::string* error);

}  // namespace nue::legacy::sm83::recomp
