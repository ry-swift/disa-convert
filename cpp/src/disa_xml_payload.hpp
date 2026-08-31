#pragma once

#include "disa_xml_document.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter::detail {

enum class DisaXmlDocumentKind { Dsym, Dfoo };

struct DisaXmlPayloadProperty {
  std::string key;
  std::string value;
};

struct DisaXmlPayloadGroup {
  std::size_t group = 0;
  DisaXmlDocumentKind kind = DisaXmlDocumentKind::Dsym;
  DisaXmlDocument document;
};

class DisaXmlPayloadError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

std::string encode_disa_xml_ast(const DisaXmlDocument& document, DisaXmlDocumentKind kind);
DisaXmlPayloadGroup decode_disa_xml_ast(std::string_view source);
std::vector<DisaXmlPayloadProperty> make_disa_xml_payload(const DisaXmlDocument& document,
                                                          DisaXmlDocumentKind kind, std::size_t group);
std::vector<DisaXmlPayloadGroup> extract_disa_xml_payload(
    const std::vector<DisaXmlPayloadProperty>& properties);

}  // namespace disa_converter::detail
