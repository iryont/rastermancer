cmake_minimum_required(VERSION 4.0)
project(rastermancer VERSION 0.1 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# the libraries must run on computers without the runtime of Visual Studio
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded$<$<CONFIG:Debug>:Debug>)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
# lets Visual Studio compile several files at once
set(CMAKE_VS_GLOBALS UseMultiToolTask=true EnforceProcessCountAcrossBuilds=true)

add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/WX;-Wno-microsoft-exception-spec;-Wno-missing-field-initializers;-Wno-missing-designated-field-initializers>")
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE)
include_directories(src ${CMAKE_BINARY_DIR})

set(SDK_DIR "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}")
find_program(FXC fxc HINTS ${SDK_DIR}/x64 REQUIRED)

# compiles functions of a shader file, each one becomes a header with its byte code
function(add_shaders TARGET FILE PROFILE)
    cmake_path(GET FILE PARENT_PATH FOLDER)
    file(GLOB SHADER_FILES ${CMAKE_SOURCE_DIR}/${FOLDER}/*.h ${CMAKE_SOURCE_DIR}/${FOLDER}/*.hlsl ${CMAKE_SOURCE_DIR}/src/core/*.hlsl)
    foreach(NAME ${ARGN})
        set(HEADER ${CMAKE_BINARY_DIR}/shaders/${NAME}.h)
        string(TOUPPER ${NAME}_CODE CONSTANT)
        add_custom_command(OUTPUT ${HEADER} COMMAND ${FXC} /nologo /O3 /WX /I ${CMAKE_SOURCE_DIR}/src /T ${PROFILE} /E ${NAME} /Vn ${CONSTANT} /Fh ${HEADER} ${CMAKE_SOURCE_DIR}/${FILE} DEPENDS ${SHADER_FILES})
        target_sources(${TARGET} PRIVATE ${HEADER})
    endforeach()
endfunction()

# puts the text of a shader file and of those which it includes into a header, for shaders which are compiled while a game runs
function(add_shader_text NAME FILE)
    file(READ ${FILE} TEXT)
    foreach(INCLUDED ${ARGN})
        file(READ ${INCLUDED} INCLUDED_TEXT)
        cmake_path(GET INCLUDED FILENAME INCLUDED_NAME)
        string(REPLACE "#include \"${INCLUDED_NAME}\"" "${INCLUDED_TEXT}" TEXT "${TEXT}")
        string(REPLACE "#include <core/${INCLUDED_NAME}>" "${INCLUDED_TEXT}" TEXT "${TEXT}")
    endforeach()
    string(TOUPPER ${NAME}_TEXT CONSTANT)
    file(CONFIGURE OUTPUT shaders/${NAME}text.h CONTENT "static constexpr std::string_view ${CONSTANT} = R\"hlsl(@TEXT@)hlsl\";\n" @ONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FILE} ${ARGN})
endfunction()

# device, window and settings which all libraries share
add_library(core STATIC
    src/core/config.cpp
    src/core/framerate.cpp
    src/core/pixelformat.cpp
    src/core/renderer.cpp
    src/core/report.cpp
    src/core/screen.cpp
    src/core/shadercompiler.cpp
    src/core/systemhook.cpp
)
add_shaders(core src/core/quad.hlsl vs_5_0 corner)
add_shaders(core src/core/quad.hlsl ps_5_0 fill copy copychanged copydepth readdepthsamples present)
target_link_libraries(core PUBLIC comctl32 d3d11 d3dcompiler dxgi dxguid)
target_compile_definitions(core PRIVATE VERSION="${PROJECT_VERSION}")

add_library(voodoo STATIC
    src/glide/texturefile.cpp
    src/glide/texturememory.cpp
    src/glide/voodoo.cpp
)
add_shaders(voodoo src/glide/glide.hlsl vs_5_0 glidevertex)
add_shaders(voodoo src/glide/glide.hlsl ps_5_0 glidepixel glidedepthpixel glidestipplepixel glidewrittenpixel)
add_shader_text(glide src/glide/glide.hlsl src/glide/glidestate.h src/core/texels.hlsl)
target_link_libraries(voodoo PUBLIC core)

add_library(glide SHARED src/glide/glide.cpp src/glide/glide21.cpp src/glide/glide2utility.cpp src/glide/glide2x.cpp)
target_link_libraries(glide voodoo)

add_library(glide2x SHARED src/glide/glide.cpp src/glide/glide2utility.cpp src/glide/glide2x.cpp)
target_link_libraries(glide2x voodoo)
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    # DOSBox-X uses this library for DOS games and looks for the names of the one with 32 bits, which end with the bytes of the parameters, four for each
    get_target_property(FILES glide2x SOURCES)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FILES})
    foreach(FILE ${FILES})
        file(STRINGS ${FILE} FUNCTIONS REGEX "^GLIDE_API ")
        foreach(FUNCTION ${FUNCTIONS})
            string(REGEX REPLACE ".* __stdcall (.*)\\(.*" "\\1" NAME ${FUNCTION})
            string(REGEX REPLACE ".*\\((.*)\\)" "\\1" PARAMETERS ${FUNCTION})
            string(REGEX MATCHALL "[^,]+" PARAMETERS "${PARAMETERS}")
            list(LENGTH PARAMETERS COUNT)
            math(EXPR SIZE "4 * ${COUNT}")
            target_link_options(glide2x PRIVATE "/EXPORT:_${NAME}@${SIZE}=${NAME}")
        endforeach()
    endforeach()
    install(TARGETS glide2x RUNTIME DESTINATION DOSBox-X)
endif()

add_library(glide3x SHARED src/glide/glide.cpp src/glide/glide3x.cpp)
target_link_libraries(glide3x voodoo)

add_library(direct3d9 STATIC
    src/d3d9/buffer.cpp
    src/d3d9/device.cpp
    src/d3d9/devicedraw.cpp
    src/d3d9/devicestate.cpp
    src/d3d9/direct3d.cpp
    src/d3d9/format.cpp
    src/d3d9/pixels.cpp
    src/d3d9/query.cpp
    src/d3d9/shader.cpp
    src/d3d9/shadertranslator.cpp
    src/d3d9/swapchain.cpp
    src/d3d9/texture.cpp
    src/d3d9/vertexdeclaration.cpp
)
add_shaders(direct3d9 src/d3d9/fixedfunction.hlsl vs_5_0 fixedvertex)
add_shaders(direct3d9 src/d3d9/fixedfunction.hlsl gs_5_0 wideline)
add_shaders(direct3d9 src/d3d9/fixedfunction.hlsl ps_5_0 fixedpixel)
add_shader_text(fixedfunction src/d3d9/fixedfunction.hlsl src/d3d9/common.hlsl src/d3d9/pipelinestate.h src/core/texels.hlsl)
# the translated shaders start with this text
add_shader_text(common src/d3d9/common.hlsl src/d3d9/pipelinestate.h src/core/texels.hlsl)
target_link_libraries(direct3d9 PUBLIC core gdi32)

add_library(d3d9 SHARED src/d3d9/d3d9.cpp src/d3d9/d3d9.def src/core/directx.rc)
target_link_libraries(d3d9 direct3d9)

# no game with 64 bits uses the earlier versions
if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    add_library(ddraw SHARED
        src/ddraw/clipper.cpp
        src/ddraw/ddraw.cpp
        src/ddraw/ddraw.def
        src/core/directx.rc
        src/ddraw/ddrawformat.cpp
        src/ddraw/device7.cpp
        src/ddraw/directdraw.cpp
        src/ddraw/executebuffer.cpp
        src/ddraw/palette.cpp
        src/ddraw/surface7.cpp
        src/ddraw/surfaceinterface.cpp
        src/ddraw/vertexbuffer7.cpp
        src/ddraw/vertexprocessing.cpp
        src/ddraw/viewport3.cpp
    )
    target_link_libraries(ddraw direct3d9)

    add_library(d3d8 SHARED
        src/d3d8/d3d8.cpp
        src/d3d8/d3d8.def
        src/core/directx.rc
        src/d3d8/device8.cpp
        src/d3d8/direct3d8.cpp
        src/d3d8/resource8.cpp
    )
    target_link_libraries(d3d8 direct3d9)

    add_executable(settings WIN32 src/settings/settings.cpp src/settings/settings.rc)
    set_target_properties(settings PROPERTIES OUTPUT_NAME rastermancer-settings)

    # the archive for players, all old games need the libraries with 32 bits
    install(FILES $<TARGET_FILE:glide> $<TARGET_FILE:glide2x> $<TARGET_FILE:glide3x> $<TARGET_FILE:ddraw> $<TARGET_FILE:d3d8> $<TARGET_FILE:d3d9> $<TARGET_FILE:settings> release/rastermancer.ini release/rastermancer.txt DESTINATION .)
    install(FILES LICENSE DESTINATION . RENAME rastermancer-license.txt)
    set(CPACK_PACKAGE_FILE_NAME Rastermancer-${PROJECT_VERSION})
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
    # the library for DOSBox-X comes from the build with 64 bits
    set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};${PROJECT_NAME};ALL;/" "${CMAKE_SOURCE_DIR}/build/x64;${PROJECT_NAME};ALL;/")
    include(CPack)
endif()

enable_testing()

# runs a test program of a library with several settings, given as arguments like Scale=2
function(add_library_test NAME LIBRARY)
    add_executable(${NAME} tests/${NAME}.cpp)
    target_link_libraries(${NAME} ${LIBRARY} delayimp dxguid)
    target_link_options(${NAME} PRIVATE /DELAYLOAD:${LIBRARY}.dll)
    foreach(SETTING ${ARGN})
        add_test(NAME ${NAME}-${SETTING} COMMAND ${NAME} ${SETTING})
        # all of them write their settings to the same file
        set_tests_properties(${NAME}-${SETTING} PROPERTIES RUN_SERIAL TRUE)
    endforeach()
endfunction()

# needs the full screen, which the settings of the other tests turn off
add_executable(screentest tests/screentest.cpp)
set_target_properties(screentest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/screen)
target_link_libraries(screentest core)
add_test(NAME screentest COMMAND screentest)
# the same for the window which takes the place of the full screen
add_executable(windowtest tests/windowtest.cpp)
set_target_properties(windowtest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/window)
file(GENERATE OUTPUT ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/window/$<CONFIG>/rastermancer.ini CONTENT "[Rastermancer]\nFullScreen=0\n")
target_link_libraries(windowtest core)
add_test(NAME windowtest COMMAND windowtest)
add_library_test(glide21test glide Scale=1)
add_library_test(glide2test glide2x Scale=1 Scale=2 Scale=3 Antialiasing=4 ShowFPS=1 MaxFPS=30 MaxFPS=600 Brightness=150)
add_library_test(glide3test glide3x Scale=1 Antialiasing=4)
# the library of Windows shows whether the test itself is right
if(TARGET ddraw)
    add_library_test(ddrawtest ddraw ddraw.dll Scale=1 ShowFPS=1 MaxFPS=100 Brightness=150)
    add_library_test(d3d7test ddraw ddraw.dll Scale=1 Scale=3 Antialiasing=4)
    add_library_test(d3d8test d3d8 d3d8.dll Scale=1 Scale=3 Antialiasing=4 MaxFPS=30)
endif()
add_library_test(d3d9test d3d9 d3d9.dll Scale=1 Scale=3 Antialiasing=4 MaxFPS=30)
