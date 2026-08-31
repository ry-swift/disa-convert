#include "../src/disa_xml_payload.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using disa_converter::detail::DisaXmlDocumentKind;
using disa_converter::detail::DisaXmlPayloadProperty;

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

class Lcg {
public:
  std::uint32_t next() {
    state_ = state_ * 1664525U + 1013904223U;
    return state_;
  }

private:
  std::uint32_t state_ = 0x5eed1234U;
};

std::string random_element(Lcg& random, unsigned depth) {
  const auto id = random.next() % 97U;
  std::string xml = "<n" + std::to_string(id) + " a=\"" + std::to_string(random.next() % 1000U) + "\">";
  xml += " t" + std::to_string(random.next() % 1000U) + " &amp; ";
  if ((random.next() & 1U) != 0U) xml += "<![CDATA[c<d>&]]>";
  if ((random.next() & 3U) == 0U) xml += "<!--note-->";
  const auto children = depth == 0U ? 0U : random.next() % 4U;
  for (unsigned i = 0; i < children; ++i) xml += random_element(random, depth - 1U);
  xml += "</n" + std::to_string(id) + ">";
  return xml;
}

void expect_payload_error(const std::vector<DisaXmlPayloadProperty>& properties, const std::string& message) {
  try {
    (void)disa_converter::detail::extract_disa_xml_payload(properties);
  } catch (const disa_converter::detail::DisaXmlPayloadError&) {
    return;
  }
  throw std::runtime_error(message);
}

std::size_t property_index(const std::vector<DisaXmlPayloadProperty>& properties, std::string_view suffix) {
  const auto found = std::find_if(properties.begin(), properties.end(), [suffix](const auto& property) {
    return property.key.size() >= suffix.size() && property.key.ends_with(suffix);
  });
  if (found == properties.end()) throw std::runtime_error("Payload property not found.");
  return static_cast<std::size_t>(found - properties.begin());
}

void round_trips_fixed_and_chunked_documents() {
  const std::string source =
      "<?xml version=\"1.0\"?><r xmlns:q=\"urn:q\"><q:a x=\"1\">A<![CDATA[B]]><!--C--></q:a></r>";
  const auto source_document = disa_converter::detail::parse_disa_xml_document(source);
  const auto properties = disa_converter::detail::make_disa_xml_payload(source_document, DisaXmlDocumentKind::Dsym, 7U);
  auto direct_properties = properties;
  direct_properties.push_back({"ordinary", "ignored"});
  const auto groups = disa_converter::detail::extract_disa_xml_payload(direct_properties);
  require(groups.size() == 1U && groups[0].group == 7U && groups[0].kind == DisaXmlDocumentKind::Dsym,
          "The envelope must retain group and kind.");
  require(properties.front().key.starts_with("__disa_converter_ast_v1__000007__"),
          "Property groups must use six decimal digits.");
  require(disa_converter::detail::disa_xml_canonical_equal(source_document, groups[0].document),
          "Payload extraction must recover the canonical AST.");
  const auto restored = disa_converter::detail::serialize_disa_xml_document(groups[0].document);
  require(disa_converter::detail::disa_xml_canonical_equal(
              source_document, disa_converter::detail::parse_disa_xml_document(restored)),
          "Payload AST must rebuild equivalent XML.");

  const auto large_document = disa_converter::detail::parse_disa_xml_document(
      "<large>" + std::string(80000U, 'x') + "\xE4\xB8\xAD</large>");
  const auto chunks =
      disa_converter::detail::make_disa_xml_payload(large_document, DisaXmlDocumentKind::Dfoo, 9U);
  require(std::count_if(chunks.begin(), chunks.end(), [](const auto& property) {
            return property.key.find("__chunk_") != std::string::npos;
          }) >= 3,
          "Large AST payloads must be split into multiple properties.");
  for (const auto& property : chunks) {
    if (property.key.find("__chunk_") != std::string::npos)
      require(property.value.size() <= 32768U, "No chunk may exceed 32 KiB.");
  }
  const auto large_groups = disa_converter::detail::extract_disa_xml_payload(chunks);
  require(disa_converter::detail::disa_xml_canonical_equal(large_document, large_groups.front().document),
          "Chunk boundaries must not corrupt UTF-8 payload data.");

  auto multiple = disa_converter::detail::make_disa_xml_payload(source_document, DisaXmlDocumentKind::Dsym, 7U);
  const auto earlier = disa_converter::detail::make_disa_xml_payload(source_document, DisaXmlDocumentKind::Dfoo, 2U);
  multiple.insert(multiple.end(), earlier.begin(), earlier.end());
  const auto ordered = disa_converter::detail::extract_disa_xml_payload(multiple);
  require(ordered.size() == 2U && ordered[0].group == 2U && ordered[1].group == 7U,
          "Multiple direct payload groups must be extracted in stable numeric order.");
}

void rejects_tampered_envelopes() {
  const auto document = disa_converter::detail::parse_disa_xml_document("<r><v>payload</v></r>");
  const auto good = disa_converter::detail::make_disa_xml_payload(document, DisaXmlDocumentKind::Dsym, 0U);

  auto changed = good;
  auto& checksum = changed[property_index(changed, "__checksum")].value;
  checksum[0] = checksum[0] == 'f' ? 'e' : 'f';
  expect_payload_error(changed, "Checksum tampering must fail.");

  changed = good;
  changed.push_back(changed.front());
  expect_payload_error(changed, "Duplicate metadata must fail.");

  changed = good;
  changed[property_index(changed, "__kind")].value = "dfoo";
  expect_payload_error(changed, "Envelope and AST kind mismatch must fail.");

  changed = good;
  changed[property_index(changed, "__chunk_count")].value = "2";
  expect_payload_error(changed, "Missing/non-contiguous chunks must fail.");

  changed = good;
  changed[property_index(changed, "__chunk_count")].value = "513";
  expect_payload_error(changed, "The per-group chunk limit must be enforced.");

  changed = good;
  auto& version_key = changed[property_index(changed, "__chunk_000000")].key;
  version_key.replace(version_key.find("v1"), 2U, "v2");
  expect_payload_error(changed, "Unsupported payload versions must fail.");

  changed = good;
  changed[property_index(changed, "__chunk_000000")].value = std::string(32769U, 'x');
  expect_payload_error(changed, "Oversized chunks must fail before parsing.");

  changed = good;
  const auto chunk = property_index(changed, "__chunk_000000");
  changed[chunk].key.replace(changed[chunk].key.size() - 6U, 6U, "000001");
  expect_payload_error(changed, "Chunk numbering must begin at zero and be contiguous.");

  auto wrong_ast_version = disa_converter::detail::encode_disa_xml_ast(document, DisaXmlDocumentKind::Dsym);
  wrong_ast_version.replace(wrong_ast_version.find("(version 1)"), 11U, "(version 2)");
  try {
    (void)disa_converter::detail::decode_disa_xml_ast(wrong_ast_version);
    throw std::runtime_error("The inner AST version must be checked.");
  } catch (const disa_converter::detail::DisaXmlPayloadError&) {
  }

  std::vector<DisaXmlPayloadProperty> too_many_groups;
  for (std::size_t group = 0; group <= 4096U; ++group) {
    auto one = disa_converter::detail::make_disa_xml_payload(document, DisaXmlDocumentKind::Dsym, group);
    too_many_groups.push_back(std::move(one.front()));
  }
  expect_payload_error(too_many_groups, "The payload group limit must be enforced.");
}

void round_trips_one_thousand_deterministic_trees() {
  Lcg random;
  for (unsigned sample = 0; sample < 1000U; ++sample) {
    const auto document = disa_converter::detail::parse_disa_xml_document(random_element(random, 3U));
    require(document.diagnostics.empty(), "Generated XML must remain valid.");
    for (const auto kind : {DisaXmlDocumentKind::Dsym, DisaXmlDocumentKind::Dfoo}) {
      const auto properties = disa_converter::detail::make_disa_xml_payload(document, kind, sample % 4096U);
      const auto extracted = disa_converter::detail::extract_disa_xml_payload(properties);
      require(extracted.size() == 1U && extracted.front().kind == kind &&
                  disa_converter::detail::disa_xml_canonical_equal(document, extracted.front().document),
              "Every generated AST must survive S-expression/chunk extraction.");
      const auto restored = disa_converter::detail::serialize_disa_xml_document(extracted.front().document);
      require(disa_converter::detail::disa_xml_canonical_equal(
                  document, disa_converter::detail::parse_disa_xml_document(restored)),
              "Every generated AST must survive XML reconstruction.");
    }
  }
}

}  // namespace

int main() {
  try {
    round_trips_fixed_and_chunked_documents();
    rejects_tampered_envelopes();
    round_trips_one_thousand_deterministic_trees();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
