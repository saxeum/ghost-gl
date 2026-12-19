#pragma once

#include <string_view>

namespace zordak {

inline constexpr std::string_view kSpecimenText =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ\n"
    "abcdefghijklmnopqrstuvwxyz\n"
    "0123456789\n"
    "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~\n"
    "\n"
    "#include <iostream>\n"
    "int main() {\n"
    "  std::cout << \"Hello, world!\" << std::endl;\n"
    "  return 0;\n"
    "}\n";

}  // namespace zordak
