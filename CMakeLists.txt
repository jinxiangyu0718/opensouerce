cmake_minimum_required(VERSION 3.10)
project(opensouerce_cli_tools CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(dedup_sort src/dedup_sort.cpp)
add_executable(filesync   src/filesync.cpp)
add_executable(csvjson    src/csvjson.cpp)
add_executable(regrep     src/regrep.cpp)

# Older GCC (<9) needs an explicit filesystem library link.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0)
  target_link_libraries(filesync stdc++fs)
  target_link_libraries(regrep   stdc++fs)
endif()

install(TARGETS dedup_sort filesync csvjson regrep RUNTIME DESTINATION bin)
