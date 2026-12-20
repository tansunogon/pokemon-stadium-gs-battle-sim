cmake_minimum_required(VERSION 3.16)
project(pokemon_stadium_gs_battle_sim CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(battle_sim
  src/main.cpp src/data.cpp src/case.cpp
  src/battle.cpp src/actions.cpp src/damage.cpp src/trace.cpp)
target_compile_options(battle_sim PRIVATE -Wall -Wextra)
