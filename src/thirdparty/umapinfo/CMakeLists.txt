# UMAPINFO parser, from Doom Legacy 1.x (libdoom-umapinfo), C code.
add_library(umapinfo STATIC
  doom_umi_api.c
  doom_umi_keywords.c
  doom_umi_lexer.c
  doom_umi_parser.c
)
target_include_directories(umapinfo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(umapinfo PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
target_compile_definitions(umapinfo PRIVATE ENABLE_UMAPINFO=1 UMI_MEMORY_ALLOC=1)
