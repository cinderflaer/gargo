/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ProfilerCodeAddressService.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "platform.h"
#include "mozilla/StackWalk.h"

using namespace mozilla;

#if defined(XP_LINUX) || defined(XP_FREEBSD)
static char* SearchSymbolTable(SymbolTable& aTable, uint32_t aOffset) {
  size_t index;
  bool exact =
      BinarySearch(aTable.mAddrs, 0, aTable.mAddrs.Length(), aOffset, &index);

  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_pcas_zero_inexact(static_cast<uint64_t>(index), exact ? 1 : 0) != 0) {
  #else
  if (index == 0 && !exact) {
  #endif
    // Our offset is before the first symbol in the table; no result.
    return nullptr;
  }

  // Extract the (mangled) symbol name out of the string table.
  auto strings = reinterpret_cast<char*>(aTable.mBuffer.Elements());
  nsCString symbol;
  symbol.Append(strings + aTable.mIndex[index - 1],
                aTable.mIndex[index] - aTable.mIndex[index - 1]);

  // First try demangling as a Rust identifier.
  char demangled[1024];
  if (!profiler_demangle_rust(symbol.get(), demangled, std::size(demangled))) {
    // Then as a C++ identifier.
    DemangleSymbol(symbol.get(), demangled, std::size(demangled));
  }
  demangled[std::size(demangled) - 1] = '\0';

  // Use the mangled name if we didn't successfully demangle.
#ifdef MOZ_FIREBLOOD_GECKO
  return strdup(fb_mod_profcode_has_demangled(
                    static_cast<uint8_t>(demangled[0])) != 0
                    ? demangled
                    : symbol.get());
#else
  return strdup(demangled[0] != '\0' ? demangled : symbol.get());
#endif
}
#endif

bool ProfilerCodeAddressService::GetFunction(const void* aPc,
                                             nsACString& aResult) {
  Entry& entry = GetEntry(aPc);

#if defined(XP_LINUX) || defined(XP_FREEBSD)
  // On Linux, most symbols will not be found by the MozDescribeCodeAddress call
  // that GetEntry does.  So we read the symbol table directly from the ELF
  // image.

  // SymbolTable currently assumes library offsets will not be larger than
  // 4 GiB.
  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_pcas_u32_no_fn(static_cast<uint64_t>(entry.mLOffset), entry.mFunction ? 1 : 0) != 0) {
  #else
  if (entry.mLOffset <= 0xFFFFFFFF && !entry.mFunction) {
  #endif
    auto p = mSymbolTables.lookupForAdd(entry.mLibrary);
    if (!p) {
      if (!mSymbolTables.add(p, entry.mLibrary, SymbolTable())) {
        MOZ_CRASH("ProfilerCodeAddressService OOM");
      }
      profiler_get_symbol_table(entry.mLibrary, nullptr, &p->value());
    }
    entry.mFunction =
        SearchSymbolTable(p->value(), static_cast<uint32_t>(entry.mLOffset));
  }
#endif

  if (!entry.mFunction || entry.mFunction[0] == '\0') {
    return false;
  }

  aResult = nsDependentCString(entry.mFunction);
  return true;
}
