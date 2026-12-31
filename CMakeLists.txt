# Karakuri: juegos 2D (README.md). Se compila con el SDK de Kintsugi, sin su
# código: -DKintsugi_DIR=carpeta de compilación de Kintsugi, o el instalado. El
# plugin se abre al primer uso de `karakuri` en un script; de Trama solo usa
# sus cabeceras para abrir una ventana con una capa (trama_window.h).
cmake_minimum_required(VERSION 3.14)
project(Karakuri C)
enable_testing()

include(cmake/Flags.cmake)

find_package(Kintsugi CONFIG REQUIRED)
if(NOT "${Kintsugi_SANITIZER}" STREQUAL "${KINTSUGI_SANITIZER}")
    message(FATAL_ERROR "El Kintsugi de ${Kintsugi_DIR} lleva el sanitizer '${Kintsugi_SANITIZER}' y Karakuri '${KINTSUGI_SANITIZER}'")
endif()

set(KARAKURI_TRAMA_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../Trama/include" CACHE PATH "Carpeta con trama_window.h, de Trama")
if(NOT EXISTS "${KARAKURI_TRAMA_INCLUDE}/trama_window.h")
    message(FATAL_ERROR "Falta trama_window.h: -DKARAKURI_TRAMA_INCLUDE=carpeta include/ de Trama (${KARAKURI_TRAMA_INCLUDE})")
endif()

add_library(karakuri_core STATIC src/batch.c src/images.c src/input.c src/timing.c)
set_target_properties(karakuri_core PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
target_include_directories(karakuri_core PUBLIC src ${KARAKURI_TRAMA_INCLUDE} PRIVATE SYSTEM libs/stb)
target_compile_options(karakuri_core PRIVATE -Wall -Wextra)
target_link_libraries(karakuri_core PUBLIC Kintsugi::plugin m)

add_library(karakuri SHARED src/karakuri_plugin.c)
target_compile_options(karakuri PRIVATE -Wall -Wextra)
target_link_libraries(karakuri PRIVATE karakuri_core)
set_target_properties(karakuri PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
# El compilador de Kintsugi aprende de este archivo que existe `karakuri`.
configure_file(karakuri.plugin ${CMAKE_BINARY_DIR}/plugins/karakuri.plugin COPYONLY)

# cmake --install lo deja en la carpeta de plugins de ese Kintsugi.
set(KARAKURI_PLUGIN_INSTALL_DIR "${Kintsugi_PLUGINS_DIR}" CACHE PATH "Dónde instalar el plugin")
install(TARGETS karakuri LIBRARY DESTINATION ${KARAKURI_PLUGIN_INSTALL_DIR})
install(FILES karakuri.plugin DESTINATION ${KARAKURI_PLUGIN_INSTALL_DIR})

# Lo que no necesita ventana: pasos fijos, teclas, imágenes y la lista de sprites.
add_executable(KarakuriCoreTests tests/core_test.c)
target_link_libraries(KarakuriCoreTests PRIVATE karakuri_core)
target_compile_options(KarakuriCoreTests PRIVATE -UNDEBUG -Wall -Wextra)
add_test(NAME KarakuriCoreTests COMMAND KarakuriCoreTests)

# Los juegos, con y sin GPU, y los de examples/. Hace falta el plugin de Trama:
# el de su carpeta de compilación con el mismo preset o el instalado en Kintsugi.
get_filename_component(_preset ${CMAKE_BINARY_DIR} NAME)
set(KARAKURI_TRAMA_PLUGINS "${CMAKE_CURRENT_SOURCE_DIR}/../Trama/out/build/${_preset}/plugins" CACHE PATH "Carpeta con el plugin trama, para las pruebas")
if(EXISTS "${KARAKURI_TRAMA_PLUGINS}/libtrama.so" OR EXISTS "${Kintsugi_PLUGINS_DIR}/libtrama.so")
    # run: la lógica y los píxeles. examples: los ejemplos se abren. shapes: worm con
    # redes de otras formas. lab: worm con sus redes cambiadas en marcha, como hace partinIde.
    foreach(_test Games:run Examples:examples Shapes:shapes Lab:worm_lab)
        string(REPLACE ":" ";" _test ${_test})
        list(GET _test 0 _name)
        list(GET _test 1 _script)
        add_test(NAME Karakuri${_name}
            COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/${_script}.sh ${Kintsugi_CTL}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts ${CMAKE_CURRENT_SOURCE_DIR}/examples)
        set_tests_properties(Karakuri${_name} PROPERTIES LABELS "scripts" TIMEOUT 120
            ENVIRONMENT "KINTSUGI_PLUGIN_PATH=${CMAKE_BINARY_DIR}/plugins:${KARAKURI_TRAMA_PLUGINS}"
            FAIL_REGULAR_EXPRESSION "(Address|Leak|Thread|Memory|UndefinedBehavior)Sanitizer")
    endforeach()
else()
    message(STATUS "Sin probar los juegos: falta el plugin de Trama (${KARAKURI_TRAMA_PLUGINS})")
endif()
