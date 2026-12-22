cmake_minimum_required(VERSION 3.24)
project(lab2_data_search VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(LAB2_BUILD_GUI "Build GLFW / Dear ImGui application" ON)
option(LAB2_BUILD_TESTS "Build GoogleTest tests" ON)
option(LAB2_BUILD_BENCHMARKS "Build experiments" ON)
option(LAB2_SANITIZERS "Enable ASan and UBSan" OFF)

include(FetchContent)
set(TREE_LAB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(TREE_LAB_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(TREE_LAB_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(lab1
    GIT_REPOSITORY https://github.com/monxchrxme/NLS-Lab1-BinSearchTree.git
    GIT_TAG origin/main
    GIT_REMOTE_UPDATE_STRATEGY CHECKOUT)
FetchContent_MakeAvailable(lab1)

# FetchContent updates at configure time. Also refresh the headers on incremental builds.
if(NOT FETCHCONTENT_SOURCE_DIR_LAB1 AND NOT FETCHCONTENT_FULLY_DISCONNECTED
        AND NOT FETCHCONTENT_UPDATES_DISCONNECTED AND NOT FETCHCONTENT_UPDATES_DISCONNECTED_LAB1)
    find_package(Git REQUIRED)
    add_custom_target(update_lab1
        COMMAND Git::Git --git-dir=.git fetch --quiet origin refs/heads/main
        COMMAND Git::Git --git-dir=.git checkout --quiet --detach FETCH_HEAD
        WORKING_DIRECTORY "${lab1_SOURCE_DIR}"
        COMMENT "Updating BST from origin/main"
        VERBATIM)
    add_dependencies(tree_lab update_lab1)
endif()

function(lab2_configure target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(LAB2_SANITIZERS)
            target_compile_definitions(${target} PRIVATE LAB2_WITH_SANITIZERS=1)
            target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=address,undefined)
        endif()
    elseif(LAB2_SANITIZERS)
        message(FATAL_ERROR "LAB2_SANITIZERS requires GCC or Clang")
    endif()
endfunction()

add_library(lab2_core src/product_catalog.cpp src/product_storage.cpp src/experiments.cpp)
target_include_directories(lab2_core PUBLIC include)
target_link_libraries(lab2_core PUBLIC tree_lab)
target_compile_features(lab2_core PUBLIC cxx_std_23)
lab2_configure(lab2_core)

if(LAB2_BUILD_GUI)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG a74efa0d5628b74adc0426af4c5710e287fa7c2c)
    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG f5befd2d29e66809cd1110a152e375a7f1981f06)
    FetchContent_MakeAvailable(glfw imgui)
    find_package(OpenGL REQUIRED)
    add_library(lab2_imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
    target_include_directories(lab2_imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    target_link_libraries(lab2_imgui PUBLIC glfw OpenGL::GL)
    add_executable(lab2_app src/main.cpp src/gui.cpp)
    target_compile_definitions(lab2_app PRIVATE LAB2_RESULTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/results")
    if(APPLE)
        set_target_properties(lab2_app PROPERTIES MACOSX_BUNDLE TRUE
            MACOSX_BUNDLE_GUI_IDENTIFIER "ru.mephi.lab2.catalog"
            MACOSX_BUNDLE_BUNDLE_NAME "Lab 2 Product Catalog")
    endif()
    target_link_libraries(lab2_app PRIVATE lab2_core lab2_imgui)
    lab2_configure(lab2_app)
endif()

if(LAB2_BUILD_TESTS)
    enable_testing()
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG 52eb8108c5bdec04579160ae17225d66034bd723)
    FetchContent_MakeAvailable(googletest)
    add_executable(lab2_tests tests/containers_test.cpp tests/catalog_test.cpp tests/generic_catalog_test.cpp tests/experiments_test.cpp tests/storage_test.cpp)
    target_link_libraries(lab2_tests PRIVATE lab2_core GTest::gtest_main)
    lab2_configure(lab2_tests)
    include(GoogleTest)
    gtest_discover_tests(lab2_tests)
endif()

if(LAB2_BUILD_BENCHMARKS)
    add_executable(lab2_benchmark benchmarks/benchmark.cpp)
    target_link_libraries(lab2_benchmark PRIVATE lab2_core)
    lab2_configure(lab2_benchmark)
endif()
