#include "disa_converter/footprint.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

disa_converter::FootprintPackageIR package_with_stack(bool plated, std::string shape = "rect") {
  disa_converter::FootprintIR footprint;
  footprint.id = "f1";
  footprint.name = "minimal";
  footprint.value = "minimal";
  footprint.reference = "U1";
  footprint.pad_stacks.push_back({
      .id = "s1",
      .name = "s1",
      .type = plated ? "through-pin" : "np_thru_hole",
      .size = {1.5, 1.5},
      .shape = std::move(shape),
      .drill_size = disa_converter::Point2D{0.8, 0.8},
      .drill_plated = plated,
      .layers = {"*.Cu", "*.Mask"},
  });
  footprint.pads.push_back({
      .id = "p1",
      .number = "1",
      .pad_stack = "s1",
      .type = plated ? "thru_hole" : "np_thru_hole",
      .size = {1.5, 1.5},
      .shape = "rect",
      .drill_size = disa_converter::Point2D{0.8, 0.8},
      .layers = {"*.Cu", "*.Mask"},
  });
  return {.footprints = {std::move(footprint)}};
}

void exports_valid_stack_and_blocks_unsafe_stacks() {
  const auto valid = disa_converter::export_gftp(package_with_stack(true));
  require(valid.ok && valid.content.find("(gpadstack") != std::string::npos,
          "Expected valid through stack export.");

  const auto unplated = disa_converter::export_gftp(package_with_stack(false));
  require(unplated.ok && unplated.content.find("(plating 1)") != std::string::npos,
          "Expected unplated drill export.");

  const auto unsupported = disa_converter::export_gftp(package_with_stack(true, "custom"));
  require(!unsupported.ok && unsupported.diagnostics.front().code == "UNSUPPORTED_GFTP_PADSTACK",
          "Expected unsupported shape guard.");
}

}  // namespace

int main() {
  try {
    exports_valid_stack_and_blocks_unsafe_stacks();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
