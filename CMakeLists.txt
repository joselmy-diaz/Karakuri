# Karakuri: juegos 2D (README.md). Lo compila Kintsugi, que incluye esta carpeta
# (KINTSUGI_KARAKURI_DIR). Solo (cmake --preset debug-asan) compila lo que no
# necesita la VM y su prueba, con las cabeceras de Kintsugi. El plugin se abre al primer uso de
# `karakuri` en un script; solo comparte con Trama dos cabeceras.
cmake_minimum_required(VERSION 3.14)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(Karakuri C)
    enable_testing()
    set(KINTSUGI_DIR "$ENV{HOME}/Desktop/Kintsugi" CACHE PATH "Carpeta de Kintsugi")
    set(KINTSUGI_TRAMA_API_DIR "${KINTSUGI_DIR}/include/trama")
endif()

add_library(karakuri_core STATIC src/batch.c src/images.c src/input.c src/timing.c)
set_target_properties(karakuri_core PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
target_include_directories(karakuri_core
    PUBLIC src ${KINTSUGI_TRAMA_API_DIR}
    PRIVATE SYSTEM libs/stb)
target_compile_options(karakuri_core PRIVATE -Wall -Wextra)
target_link_libraries(karakuri_core PUBLIC m)

if(TARGET kintsugi_vm)
add_library(karakuri SHARED src/karakuri_plugin.c)
target_compile_options(karakuri PRIVATE -Wall -Wextra)
target_link_libraries(karakuri PRIVATE karakuri_core kintsugi_vm ${CMAKE_DL_LIBS})
set_target_properties(karakuri PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
install(TARGETS karakuri LIBRARY DESTINATION lib/kintsugi/plugins)
add_dependencies(karakuri trama kintsugictl)
endif()

# Lo que no necesita ventana: pasos fijos, teclas, imágenes y la lista de sprites.
add_executable(KarakuriCoreTests tests/core_test.c)
target_link_libraries(KarakuriCoreTests PRIVATE karakuri_core)
target_compile_options(KarakuriCoreTests PRIVATE -UNDEBUG -Wall -Wextra)
add_test(NAME KarakuriCoreTests COMMAND KarakuriCoreTests)
