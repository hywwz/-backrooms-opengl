cmake_minimum_required(VERSION 3.16)
project(backrooms C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glfw-3.4)

add_executable(backrooms
    src/main.cpp
    third_party/src/glad.c
)
target_include_directories(backrooms PRIVATE
    src
    third_party/include
    third_party/glm
)
target_link_libraries(backrooms PRIVATE glfw opengl32)
if(WIN32)
    target_link_libraries(backrooms PRIVATE imm32 winmm)
endif()

add_custom_command(TARGET backrooms POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:backrooms>/shaders
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:backrooms>/screenshots
)

# MinGW 构建时把正确的运行时 DLL 放到 exe 旁，避免加载到 PATH 里旧版 libstdc++
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    get_filename_component(GCC_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(dll libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        add_custom_command(TARGET backrooms POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${GCC_BIN_DIR}/${dll}" $<TARGET_FILE_DIR:backrooms>/)
    endforeach()
endif()