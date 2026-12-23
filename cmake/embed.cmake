# fpvDESK: files built into the program (the fonts and the HDZero OSD font), so it is one file on Windows and
# needs nothing beside it anywhere. Run as: cmake -DOUT=embedded.cpp -DFILES="name=path|name=path" -P embed.cmake
# Each file becomes   extern const unsigned char fpvdesk_<name>[]; extern const unsigned long fpvdesk_<name>_size;
# SPDX-License-Identifier: GPL-2.0-only
set(code "// made by cmake/embed.cmake: do not edit\n")
string(REPLACE "|" ";" FILES "${FILES}")
foreach(item ${FILES})
  string(REPLACE "=" ";" parts "${item}")
  list(GET parts 0 name)
  list(GET parts 1 path)
  file(READ "${path}" hex HEX)
  string(LENGTH "${hex}" n)
  math(EXPR bytes "${n} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
  string(APPEND code "extern const unsigned char fpvdesk_${name}[] = {\n${hex}0};\n")
  string(APPEND code "extern const unsigned long fpvdesk_${name}_size = ${bytes};\n")
endforeach()
file(WRITE "${OUT}" "${code}")
