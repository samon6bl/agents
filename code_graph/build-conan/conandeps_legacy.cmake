message(STATUS "Conan: Using CMakeDeps conandeps_legacy.cmake aggregator via include()")
message(STATUS "Conan: It is recommended to use explicit find_package() per dependency instead")

find_package(mgclient)
find_package(nlohmann_json)

set(CONANDEPS_LEGACY  mgclient::mgclient  nlohmann_json::nlohmann_json )