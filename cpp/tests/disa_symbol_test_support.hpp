#pragma once

#include "test_support.hpp"

#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/disa.hpp"
#include "kicad_interop/sexpr.hpp"
#include "kicad_interop/symbol.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

namespace kicad_interop::test {

inline SymbolLibraryAst parse_library(const std::string& source) {
  return parse_symbol_library(parse_s_expr_document(source));
}

inline bool has_diagnostic_code(const DisaSymbolPackage& package, const std::string& code) {
  for (const auto& diagnostic : package.diagnostics) {
    if (diagnostic.code == code && diagnostic.severity == "blocking") return true;
  }
  return false;
}

inline bool has_result_diagnostic_code(const CliResult& result, const std::string& code) {
  for (const auto& diagnostic : result.diagnostics) {
    if (diagnostic.code == code && diagnostic.severity == "blocking") return true;
  }
  return false;
}

inline const Artifact& artifact_with_format(const CliResult& result, const std::string& format_id) {
  for (const auto& artifact : result.artifacts) {
    if (artifact.format_id == format_id) return artifact;
  }
  throw std::runtime_error("Expected artifact format: " + format_id);
}

inline std::size_t pin_count(const SymbolIR& symbol) {
  std::size_t count = 0;
  for (const auto& unit : symbol.units) count += unit.pins.size();
  return count;
}

inline const SymbolUnitIR* find_unit(const SymbolIR& symbol, const std::string& name) {
  for (const auto& unit : symbol.units) {
    if (unit.name == name) return &unit;
  }
  return nullptr;
}

inline bool has_property(const SymbolIR& symbol, const std::string& key, const std::string& value) {
  for (const auto& property : symbol.properties) {
    if (property.key == key && property.value == value) return true;
  }
  return false;
}

inline const PropertyIR* find_property(const SymbolIR& symbol, const std::string& key) {
  for (const auto& property : symbol.properties) {
    if (property.key == key) return &property;
  }
  return nullptr;
}

inline bool near(double actual, double expected) {
  return std::abs(actual - expected) < 1e-9;
}

inline double required_font_size(const PropertyIR* property) {
  require(property != nullptr, "Expected property.");
  require(property->effects && property->effects->font && property->effects->font->size,
          "Expected property font size.");
  return property->effects->font->size->x;
}

inline bool has_pin_text_location(const SymbolLibraryIR& library) {
  for (const auto& symbol : library.symbols) {
    for (const auto& unit : symbol.units) {
      for (const auto& pin : unit.pins) {
        if (pin.name_at || pin.number_at) return true;
      }
    }
  }
  return false;
}

inline void require_symbol_semantics_equal_ignoring_document_metadata(const SymbolLibraryIR& expected,
                                                                      const SymbolLibraryIR& actual,
                                                                      const char* message) {
  SymbolLibraryIR comparable_expected = expected;
  SymbolLibraryIR comparable_actual = actual;
  comparable_expected.generator = comparable_actual.generator;
  comparable_expected.generator_version = comparable_actual.generator_version;
  for (auto& symbol : comparable_expected.symbols) {
    for (auto& property : symbol.properties) {
      property.hidden.reset();
      if (property.effects) property.effects->hidden.reset();
    }
  }
  for (auto& symbol : comparable_actual.symbols) {
    for (auto& property : symbol.properties) {
      property.hidden.reset();
      if (property.effects) property.effects->hidden.reset();
    }
  }
  const auto changes = diff_symbol_library_semantics(comparable_expected, comparable_actual);
  require(changes.empty(), message);
}

inline SymbolLibraryIR gsch_supported_projection(SymbolLibraryIR library) {
  for (auto& symbol : library.symbols) {
    symbol.disa_metadata.reset();
    for (auto& property : symbol.properties) {
      property.hidden.reset();
      if (property.effects) property.effects->hidden.reset();
    }
    for (auto& unit : symbol.units) {
      for (auto& pin : unit.pins) {
        pin.name_at.reset();
        pin.number_at.reset();
      }
    }
  }
  return library;
}

inline void require_gsch_supported_semantics_equal(const SymbolLibraryIR& expected, const SymbolLibraryIR& actual,
                                                   const char* message) {
  auto comparable_expected = gsch_supported_projection(expected);
  auto comparable_actual = gsch_supported_projection(actual);
  comparable_expected.generator = comparable_actual.generator;
  comparable_expected.generator_version = comparable_actual.generator_version;
  const auto changes = diff_symbol_library_semantics(comparable_expected, comparable_actual);
  require(changes.empty(), message);
}

}  // namespace kicad_interop::test
