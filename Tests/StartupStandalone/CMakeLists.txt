cmake_minimum_required(VERSION 3.19)
project(RenegadeStartupPreflight LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "The native Studio startup preflight requires Windows.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(CTest)
include("${CMAKE_CURRENT_LIST_DIR}/../StartupHandshakeTests.cmake")
