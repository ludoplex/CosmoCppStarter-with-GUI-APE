# quantviz: one Cosmopolitan APE (x86-64 + aarch64; Linux, Windows, BSDs, macOS loader).
#   cmake -S quantviz -B build/quantviz -G Ninja -DCMAKE_TOOLCHAIN_FILE=quantviz/cmake/cosmocc.cmake
#   cmake --build build/quantviz
cmake_minimum_required(VERSION 3.16)
project(quantviz C)

if(NOT CMAKE_C_COMPILER MATCHES "cosmocc")
  message(FATAL_ERROR "quantviz is built with cosmocc: pass -DCMAKE_TOOLCHAIN_FILE=${CMAKE_CURRENT_SOURCE_DIR}/cmake/cosmocc.cmake")
endif()

set(CS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cosmo-sokol)
set(CMAKE_C_STANDARD 11)

add_executable(quantviz
  src/main.c src/gguf.c src/qformat.c src/stats.c src/cli.c
  # cosmo-sokol: every OS backend is compiled in; sokol_cosmo.c picks one at run time
  ${CS}/shims/sokol/sokol_linux.c   ${CS}/shims/linux/gl.c   ${CS}/shims/linux/x11.c
  ${CS}/shims/sokol/sokol_windows.c ${CS}/nvapi/nvapi.c      ${CS}/win32_tweaks.c
  ${CS}/shims/sokol/sokol_macos.c   ${CS}/shims/macos/objc_runtime.c
  ${CS}/shims/sokol/sokol_shared.c  ${CS}/shims/sokol/sokol_cosmo.c)
set_target_properties(quantviz PROPERTIES OUTPUT_NAME quantviz.com)
target_include_directories(quantviz PRIVATE ${CS}/deps/sokol ${CS}/deps/nuklear ${CS} src)
target_compile_options(quantviz PRIVATE -mcosmo -Wall -Wno-unused-function -Wno-missing-braces)
target_link_options(quantviz PRIVATE -mcosmo)
target_link_libraries(quantviz PRIVATE m)

# per-backend header shims (each backend sees only its own OS headers)
set_source_files_properties(${CS}/shims/sokol/sokol_linux.c ${CS}/shims/linux/gl.c ${CS}/shims/linux/x11.c
  PROPERTIES COMPILE_OPTIONS "-I${CS}/shims/linux")
set_source_files_properties(${CS}/shims/sokol/sokol_windows.c ${CS}/nvapi/nvapi.c ${CS}/win32_tweaks.c
  PROPERTIES COMPILE_OPTIONS "-I${CS}/shims/win32;-I${COSMOCC}/include/libc/nt")
set_source_files_properties(${CS}/shims/sokol/sokol_macos.c ${CS}/shims/macos/objc_runtime.c
  PROPERTIES COMPILE_OPTIONS "-I${CS}/shims/macos")

# licences and README go into the APE's PKZIP section, readable at /zip/
set(ZIPDIR ${CMAKE_CURRENT_BINARY_DIR}/zipdir)
# the zip payload is appended after linking, so relink when it changes
set_target_properties(quantviz PROPERTIES LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
add_custom_command(TARGET quantviz POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${ZIPDIR} ${CMAKE_CURRENT_BINARY_DIR}/payload.zip
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ZIPDIR}/licenses
  COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/README.md ${ZIPDIR}/README.md
  COMMAND ${CMAKE_COMMAND} -E copy ${CS}/LICENSE ${ZIPDIR}/licenses/cosmo-sokol.txt
  COMMAND ${CMAKE_COMMAND} -E copy ${CS}/deps/sokol/LICENSE ${ZIPDIR}/licenses/sokol.txt
  COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/third_party/ggml-tables/README.cosmo ${ZIPDIR}/licenses/ggml-tables.txt
  COMMAND ${CMAKE_COMMAND} -E chdir ${ZIPDIR} ${CMAKE_COMMAND} -E tar cf ${CMAKE_CURRENT_BINARY_DIR}/payload.zip --format=zip .
  COMMAND ${COSMO_ZIPCOPY} ${CMAKE_CURRENT_BINARY_DIR}/payload.zip $<TARGET_FILE:quantviz>
  VERBATIM)
