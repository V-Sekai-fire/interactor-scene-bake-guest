# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)
project(scene_bake LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(RISCV_64I ON CACHE BOOL "" FORCE)
set(RISCV_32I OFF CACHE BOOL "" FORCE)
set(RISCV_EXT_V OFF CACHE BOOL "" FORCE)
set(RISCV_BINARY_TRANSLATION ON CACHE BOOL "" FORCE)
set(RISCV_LIBTCC OFF CACHE BOOL "" FORCE)
add_subdirectory(${LIBRISCV}/lib libriscv EXCLUDE_FROM_ALL)
target_sources(riscv PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/arena.cpp)
# libriscv uses timespec and free without their headers, which LLVM's C++ library does not bring along.
target_compile_options(riscv PUBLIC "SHELL:$<$<COMPILE_LANGUAGE:CXX>:-include ctime -include cstdlib>")
add_executable(scene-translate translate.cpp)
target_link_libraries(scene-translate PRIVATE riscv ${CMAKE_DL_LIBS})
# The folder scene-translate wrote the guest's C to.
if(TRANSLATED)
	file(GLOB parts CONFIGURE_DEPENDS ${TRANSLATED}/*.c)
	set_source_files_properties(${parts} PROPERTIES COMPILE_OPTIONS "-std=gnu11;-w;-fno-strict-aliasing;-ffp-contract=off;-Xclang;-O1")
	add_executable(scene-bake host.cpp ${parts})
	target_include_directories(scene-bake SYSTEM PRIVATE ${VULKAN_HEADERS})
	target_link_libraries(scene-bake PRIVATE riscv ${CMAKE_DL_LIBS})
endif()
