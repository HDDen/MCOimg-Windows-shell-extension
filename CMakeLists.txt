cmake_minimum_required(VERSION 3.15)
project(MCOimgWindows VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/permissive-> $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
else()
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:CXX>:-Wextra> $<$<COMPILE_LANGUAGE:CXX>:-Wpedantic>)
endif()
add_library(mcoimg_support STATIC
  src/rendering/scaling.cpp src/input/bounded_stream.cpp src/decoder/bit_reader.cpp)
target_include_directories(mcoimg_support PUBLIC src)
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/decoder/generated/palette_tables.h")
  message(FATAL_ERROR "Missing frozen palette tables; restore the checked-in header or use tools/generate_palette_tables.py with an explicitly selected application reference")
endif()
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/decoder/generated/mcotxt_tables.h")
  message(FATAL_ERROR "Missing frozen MCOtxt tables; restore the checked-in header or use the application reference exporter described in docs/reference-integration.md")
endif()
add_library(mcoimg_decoder STATIC
  src/decoder/v3_decoder.cpp src/decoder/v3_planes.cpp src/decoder/v3_rows.cpp
  src/decoder/v3_palette.cpp src/decoder/canvas_size.cpp src/decoder/v4_wire.cpp
  src/decoder/v4_document.cpp src/decoder/v4_extended.cpp src/decoder/v4_figures.cpp
  src/decoder/v4_raster.cpp src/decoder/mcotxt.cpp src/decoder/v4_text.cpp)
target_link_libraries(mcoimg_decoder PUBLIC mcoimg_support)
add_library(mcoimg_rendering STATIC src/rendering/v4_renderer.cpp src/rendering/v4_dot.cpp src/rendering/v4_dot_scan.cpp
  src/rendering/v4_axis_line.cpp src/rendering/v4_line.cpp src/rendering/v4_rectangle.cpp src/rendering/v4_miter.cpp src/rendering/v4_path.cpp src/rendering/v4_wave.cpp
  src/rendering/v4_ellipse.cpp src/rendering/v4_quad_stroke.cpp)
if(MSVC)
  target_compile_options(mcoimg_rendering PRIVATE /fp:strict)
else()
  target_compile_options(mcoimg_rendering PRIVATE -ffp-contract=off -fno-fast-math)
endif()
target_link_libraries(mcoimg_rendering PUBLIC mcoimg_decoder)
add_library(mcoimg_image_decoder STATIC src/decoder/image_decoder.cpp)
target_link_libraries(mcoimg_image_decoder PUBLIC mcoimg_rendering)
if(WIN32)
  enable_language(RC)
  set(MCOIMG_FONT_REFERENCE_FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Inter.ttf")
  set(MCOIMG_FONT_LICENSE_FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Inter-OFL.txt")
  file(SHA256 "${MCOIMG_FONT_REFERENCE_FILE}" MCOIMG_FONT_REFERENCE_HASH)
  if(NOT MCOIMG_FONT_REFERENCE_HASH STREQUAL "29160a80ff49ddcab2c97711247e08b1fab27a484a329ce8b813d820dc559031")
    message(FATAL_ERROR "Inter font differs from the accepted glyph baseline")
  endif()
  set(MCOIMG_RESOURCE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/mcoimg_resources.rc")
  configure_file(src/windows/resources.rc.in "${MCOIMG_RESOURCE_SCRIPT}" @ONLY)
  set(MCOIMG_SHELL_TWEAK 0)
  if(PROJECT_VERSION_TWEAK)
    set(MCOIMG_SHELL_TWEAK "${PROJECT_VERSION_TWEAK}")
  endif()
  set(MCOIMG_VERSION_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/mcoimg_version.rc")
  configure_file(src/windows/shell_version.rc.in "${MCOIMG_VERSION_SCRIPT}" @ONLY)
  add_library(mcoimg_windows_input STATIC src/windows/istream_source.cpp)
  target_link_libraries(mcoimg_windows_input PUBLIC mcoimg_support)
  target_compile_definitions(mcoimg_windows_input PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
  add_library(mcoimg_windows_font STATIC src/windows/memory_font.cpp src/windows/font_shape.cpp src/windows/font_breaks.cpp src/windows/font_raster.cpp src/windows/font_strut.cpp src/windows/font_line.cpp src/windows/font_color.cpp src/windows/font_paragraph.cpp src/windows/font_words.cpp src/windows/font_text_input.cpp)
  add_library(mcoimg_windows_rendering STATIC src/windows/v4_text_renderer.cpp src/windows/font_emoji.cpp src/windows/display_renderer.cpp
    src/windows/font_resource.cpp src/windows/image_loader.cpp)
  target_link_libraries(mcoimg_windows_rendering PUBLIC mcoimg_windows_font mcoimg_image_decoder mcoimg_windows_input d2d1 windowscodecs ole32)
  if(MSVC)
    target_compile_options(mcoimg_windows_rendering PRIVATE /fp:strict)
  endif()
  target_link_libraries(mcoimg_windows_font PUBLIC mcoimg_support dwrite)
  target_compile_definitions(mcoimg_windows_font PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
  if(MSVC)
    target_compile_options(mcoimg_windows_font PRIVATE /fp:strict)
  endif()
  add_library(mcoimg_windows_bitmap STATIC src/windows/bitmap.cpp)
  target_link_libraries(mcoimg_windows_bitmap PUBLIC mcoimg_support gdi32)
  target_compile_definitions(mcoimg_windows_bitmap PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
  add_library(mcoimg_registration STATIC src/windows/registration.cpp)
  target_include_directories(mcoimg_registration PUBLIC src)
  target_compile_definitions(mcoimg_registration PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(mcoimg_registration PUBLIC ole32)
  add_library(MCOimgShell SHARED src/windows/shell_module.cpp src/windows/module_state.cpp
    src/windows/class_factory.cpp src/windows/thumbnail_provider.cpp src/windows/preview_provider.cpp
    src/windows/preview_window.cpp src/windows/preview_job.cpp src/windows/registry_store.cpp
    src/windows/shell_exports.def "${MCOIMG_VERSION_SCRIPT}" "${MCOIMG_RESOURCE_SCRIPT}")
  target_link_libraries(MCOimgShell PRIVATE mcoimg_windows_rendering mcoimg_windows_bitmap mcoimg_registration ole32 user32 comctl32 advapi32 shell32)
  set_target_properties(MCOimgShell PROPERTIES PREFIX "" OUTPUT_NAME "MCOimgShell")
  target_compile_definitions(MCOimgShell PRIVATE $<$<CONFIG:Debug>:MCOIMG_DEBUG_BUILD>)
  if(MSVC)
    target_compile_options(MCOimgShell PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
  endif()
  add_custom_command(TARGET MCOimgShell POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${MCOIMG_FONT_LICENSE_FILE}" "$<TARGET_FILE_DIR:MCOimgShell>/Inter-OFL.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/third_party/skia/LICENSE" "$<TARGET_FILE_DIR:MCOimgShell>/Skia-LICENSE.txt"
    VERBATIM)
  install(TARGETS MCOimgShell RUNTIME DESTINATION . LIBRARY DESTINATION .)
  install(FILES "${MCOIMG_FONT_LICENSE_FILE}" installer/install.bat installer/uninstall.bat installer/status.bat
    installer/manage.ps1 installer/deployment.psm1 installer/shell_session.psm1 installer/shell_session.cs DESTINATION .)
  install(FILES README.md README.ru.md DESTINATION .)
  install(FILES docs/deployment.md DESTINATION docs)
  install(FILES third_party/skia/LICENSE DESTINATION . RENAME Skia-LICENSE.txt)
  add_executable(image_probe tools/image_probe.cpp)
  target_link_libraries(image_probe PRIVATE mcoimg_windows_rendering shlwapi ole32 gdi32)
endif()
include(CTest)
if(BUILD_TESTING)
  add_executable(image_decoder_test tests/image_decoder_test.cpp)
  target_link_libraries(image_decoder_test PRIVATE mcoimg_image_decoder)
  target_compile_definitions(image_decoder_test PRIVATE MCOIMG_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reference")
  add_test(NAME image_decoder COMMAND image_decoder_test)
  add_executable(scaling_test tests/scaling_test.cpp)
  target_link_libraries(scaling_test PRIVATE mcoimg_support)
  add_test(NAME scaling COMMAND scaling_test)
  add_executable(bounded_stream_test tests/bounded_stream_test.cpp)
  target_link_libraries(bounded_stream_test PRIVATE mcoimg_support)
  add_test(NAME bounded_stream COMMAND bounded_stream_test)
  add_executable(bit_reader_test tests/bit_reader_test.cpp)
  target_link_libraries(bit_reader_test PRIVATE mcoimg_support)
  add_test(NAME bit_reader COMMAND bit_reader_test)
  add_executable(v3_decoder_test tests/v3_decoder_test.cpp)
  target_link_libraries(v3_decoder_test PRIVATE mcoimg_decoder)
  target_compile_definitions(v3_decoder_test PRIVATE
    MCOIMG_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reference")
  add_test(NAME v3_decoder COMMAND v3_decoder_test)
  add_executable(v3_rows_test tests/v3_rows_test.cpp)
  target_link_libraries(v3_rows_test PRIVATE mcoimg_decoder)
  add_test(NAME v3_rows COMMAND v3_rows_test)
  add_executable(v3_palette_test tests/v3_palette_test.cpp)
  target_link_libraries(v3_palette_test PRIVATE mcoimg_decoder)
  target_compile_definitions(v3_palette_test PRIVATE
    MCOIMG_PALETTE_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/palettes")
  add_test(NAME v3_palette COMMAND v3_palette_test)
  add_executable(v3_matrix_test tests/v3_matrix_test.cpp)
  target_link_libraries(v3_matrix_test PRIVATE mcoimg_decoder)
  target_compile_definitions(v3_matrix_test PRIVATE
    MCOIMG_MATRIX_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v3-matrix")
  add_test(NAME v3_matrix COMMAND v3_matrix_test)
  add_executable(v4_wire_test tests/v4_wire_test.cpp)
  target_link_libraries(v4_wire_test PRIVATE mcoimg_decoder)
  target_compile_definitions(v4_wire_test PRIVATE
    MCOIMG_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reference")
  add_test(NAME v4_wire COMMAND v4_wire_test)
  add_executable(v4_document_test tests/v4_document_test.cpp)
  target_link_libraries(v4_document_test PRIVATE mcoimg_decoder)
  target_compile_definitions(v4_document_test PRIVATE
    MCOIMG_V4_COMMAND_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-commands")
  add_test(NAME v4_document COMMAND v4_document_test)
  add_executable(v4_extended_test tests/v4_document_test.cpp tests/v4_extended_cases.cpp)
  target_link_libraries(v4_extended_test PRIVATE mcoimg_decoder)
  target_compile_definitions(v4_extended_test PRIVATE
    MCOIMG_V4_EXTENDED_CASES
    MCOIMG_V4_CORPUS_MAGIC="MCOV4E01"
    MCOIMG_V4_COMMAND_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-extended")
  add_test(NAME v4_extended COMMAND v4_extended_test)
  add_executable(v4_groups_test tests/v4_document_test.cpp tests/v4_group_cases.cpp)
  target_link_libraries(v4_groups_test PRIVATE mcoimg_decoder)
  target_compile_definitions(v4_groups_test PRIVATE
    MCOIMG_V4_GROUP_CASES
    MCOIMG_V4_CORPUS_MAGIC="MCOV4G01"
    MCOIMG_V4_COMMAND_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-groups")
  add_test(NAME v4_groups COMMAND v4_groups_test)
  add_executable(v4_raster_test tests/v4_document_test.cpp tests/v4_raster_cases.cpp)
  target_link_libraries(v4_raster_test PRIVATE mcoimg_decoder)
  target_compile_definitions(v4_raster_test PRIVATE
    MCOIMG_V4_RASTER_CASES
    MCOIMG_V4_CORPUS_MAGIC="MCOV4R01"
    MCOIMG_V4_COMMAND_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-raster")
  add_test(NAME v4_raster COMMAND v4_raster_test)
  add_executable(mcotxt_test tests/mcotxt_test.cpp)
  target_link_libraries(mcotxt_test PRIVATE mcoimg_decoder)
  target_compile_definitions(mcotxt_test PRIVATE
    MCOIMG_V4_TEXT_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-text")
  add_test(NAME mcotxt COMMAND mcotxt_test)
  add_executable(v4_text_test tests/v4_document_test.cpp tests/v4_text_cases.cpp)
  target_link_libraries(v4_text_test PRIVATE mcoimg_decoder)
  target_compile_definitions(v4_text_test PRIVATE
    MCOIMG_V4_TEXT_CASES
    MCOIMG_V4_CORPUS_MAGIC="MCOV4T01"
    MCOIMG_V4_COMMAND_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-text")
  add_test(NAME v4_text COMMAND v4_text_test)
  add_executable(v4_render_test tests/v4_render_test.cpp)
  target_link_libraries(v4_render_test PRIVATE mcoimg_rendering)
  target_compile_definitions(v4_render_test PRIVATE
    MCOIMG_V4_RENDER_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-render")
  add_test(NAME v4_render COMMAND v4_render_test)
  add_executable(v4_strokes_test tests/v4_strokes_test.cpp)
  target_link_libraries(v4_strokes_test PRIVATE mcoimg_rendering)
  target_compile_definitions(v4_strokes_test PRIVATE
    MCOIMG_V4_STROKE_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-strokes")
  add_test(NAME v4_strokes COMMAND v4_strokes_test)
  add_executable(v4_rectangles_test tests/v4_rectangles_test.cpp)
  target_link_libraries(v4_rectangles_test PRIVATE mcoimg_rendering)
  target_compile_definitions(v4_rectangles_test PRIVATE
    MCOIMG_V4_ROW_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-rectangles")
  add_test(NAME v4_rectangles COMMAND v4_rectangles_test)
  add_executable(v4_paths_test tests/v4_rectangles_test.cpp)
  target_link_libraries(v4_paths_test PRIVATE mcoimg_rendering)
  target_compile_definitions(v4_paths_test PRIVATE
    MCOIMG_V4_PATH_CASES
    MCOIMG_V4_ROW_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-paths")
  add_test(NAME v4_paths COMMAND v4_paths_test)
  add_executable(v4_waves_test tests/v4_rectangles_test.cpp)
  target_link_libraries(v4_waves_test PRIVATE mcoimg_rendering)
  target_compile_definitions(v4_waves_test PRIVATE
    MCOIMG_V4_WAVE_FILL_CASES
    MCOIMG_V4_ROW_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-waves")
  add_test(NAME v4_waves COMMAND v4_waves_test)
  add_executable(v4_ellipses_test tests/v4_rectangles_test.cpp)
  target_link_libraries(v4_ellipses_test PRIVATE mcoimg_rendering)
  target_compile_definitions(v4_ellipses_test PRIVATE
    MCOIMG_V4_ELLIPSE_FILL_CASES
    MCOIMG_V4_ROW_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-ellipses")
  add_test(NAME v4_ellipses COMMAND v4_ellipses_test)
  if(WIN32)
    add_executable(registration_test tests/registration_test.cpp src/windows/registry_store.cpp src/windows/module_state.cpp)
    target_link_libraries(registration_test PRIVATE mcoimg_registration advapi32 shell32)
    add_test(NAME registration COMMAND registration_test)
    find_program(MCOIMG_WINDOWS_POWERSHELL powershell.exe PATHS "$ENV{SystemRoot}/System32/WindowsPowerShell/v1.0" NO_DEFAULT_PATH)
    if(MCOIMG_WINDOWS_POWERSHELL)
      add_test(NAME deployment COMMAND "${MCOIMG_WINDOWS_POWERSHELL}" -NoLogo -NoProfile -ExecutionPolicy Bypass
        -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/deployment_test.ps1")
      add_test(NAME cleanup COMMAND "${MCOIMG_WINDOWS_POWERSHELL}" -NoLogo -NoProfile -ExecutionPolicy Bypass
        -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/cleanup_test.ps1")
      add_test(NAME shell_session COMMAND "${MCOIMG_WINDOWS_POWERSHELL}" -NoLogo -NoProfile -ExecutionPolicy Bypass
        -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/shell_session_test.ps1")
    endif()
    add_executable(bitmap_test tests/bitmap_test.cpp)
    target_link_libraries(bitmap_test PRIVATE mcoimg_windows_bitmap)
    add_test(NAME bitmap COMMAND bitmap_test)
    add_executable(thumbnail_provider_test tests/thumbnail_provider_test.cpp)
    target_link_libraries(thumbnail_provider_test PRIVATE mcoimg_windows_font gdi32 user32 ole32)
    target_compile_definitions(thumbnail_provider_test PRIVATE
      MCOIMG_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reference"
      MCOIMG_COMPOSITION_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-composition")
    if(MSVC)
      target_compile_options(thumbnail_provider_test PRIVATE /utf-8)
    endif()
    add_dependencies(thumbnail_provider_test MCOimgShell)
    add_test(NAME thumbnail_provider COMMAND thumbnail_provider_test "$<TARGET_FILE:MCOimgShell>")
    add_executable(preview_provider_test tests/preview_provider_test.cpp)
    target_link_libraries(preview_provider_test PRIVATE mcoimg_windows_font user32 gdi32 ole32)
    target_compile_definitions(preview_provider_test PRIVATE
      MCOIMG_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reference"
      MCOIMG_COMPOSITION_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-composition")
    if(MSVC)
      target_compile_options(preview_provider_test PRIVATE /utf-8)
    endif()
    add_dependencies(preview_provider_test MCOimgShell)
    add_test(NAME preview_provider COMMAND preview_provider_test "$<TARGET_FILE:MCOimgShell>")
    set_tests_properties(preview_provider PROPERTIES TIMEOUT 60)
    add_executable(windows_image_loader_test tests/windows_image_loader_test.cpp "${MCOIMG_RESOURCE_SCRIPT}")
    target_link_libraries(windows_image_loader_test PRIVATE mcoimg_windows_rendering ole32)
    target_compile_definitions(windows_image_loader_test PRIVATE
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_FONT_LICENSE_FILE="${MCOIMG_FONT_LICENSE_FILE}"
      MCOIMG_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reference")
    if(MSVC)
      target_compile_options(windows_image_loader_test PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8> $<$<COMPILE_LANGUAGE:CXX>:/fp:strict>)
    endif()
    add_test(NAME windows_image_loader COMMAND windows_image_loader_test)
    add_executable(memory_font_test tests/memory_font_test.cpp)
    target_link_libraries(memory_font_test PRIVATE mcoimg_windows_font ole32)
    target_compile_definitions(memory_font_test PRIVATE MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}")
    if(MSVC)
      target_compile_options(memory_font_test PRIVATE /utf-8)
    endif()
    add_test(NAME memory_font COMMAND memory_font_test)
    add_executable(font_primitives_test tests/font_primitives_test.cpp)
    target_link_libraries(font_primitives_test PRIVATE mcoimg_windows_font ole32)
    target_compile_definitions(font_primitives_test PRIVATE MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}")
    if(MSVC)
      target_compile_options(font_primitives_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_primitives COMMAND font_primitives_test)
    add_executable(font_line_test tests/font_line_test.cpp)
    target_link_libraries(font_line_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_line_test PRIVATE
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_line_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_line COMMAND font_line_test)
    add_executable(font_ltr_test tests/font_ltr_test.cpp)
    target_link_libraries(font_ltr_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_ltr_test PRIVATE
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_ltr_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_ltr COMMAND font_ltr_test)
    add_executable(font_layout_test tests/font_ltr_test.cpp)
    target_link_libraries(font_layout_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_layout_test PRIVATE MCOIMG_FONT_LAYOUT=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_layout_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_layout COMMAND font_layout_test)
    add_executable(font_paragraph_test tests/font_ltr_test.cpp)
    target_link_libraries(font_paragraph_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_paragraph_test PRIVATE MCOIMG_FONT_PARAGRAPH=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_paragraph_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_paragraph COMMAND font_paragraph_test)
    add_executable(font_words_test tests/font_ltr_test.cpp)
    target_link_libraries(font_words_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_words_test PRIVATE MCOIMG_FONT_WORDS=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_words_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_words COMMAND font_words_test)
    add_executable(font_clusters_test tests/font_ltr_test.cpp)
    target_link_libraries(font_clusters_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_clusters_test PRIVATE MCOIMG_FONT_CLUSTERS=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_clusters_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_clusters COMMAND font_clusters_test)
    add_executable(font_overflow_test tests/font_ltr_test.cpp)
    target_link_libraries(font_overflow_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_overflow_test PRIVATE MCOIMG_FONT_OVERFLOW=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_overflow_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_overflow COMMAND font_overflow_test)
    add_executable(font_spaces_test tests/font_ltr_test.cpp)
    target_link_libraries(font_spaces_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_spaces_test PRIVATE MCOIMG_FONT_SPACES=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_spaces_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_spaces COMMAND font_spaces_test)
    add_executable(font_controls_test tests/font_ltr_test.cpp)
    target_link_libraries(font_controls_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_controls_test PRIVATE MCOIMG_FONT_CONTROLS=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_controls_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_controls COMMAND font_controls_test)
    add_executable(font_clipping_test tests/font_ltr_test.cpp)
    target_link_libraries(font_clipping_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_clipping_test PRIVATE MCOIMG_FONT_CLIPPING=1 MCOIMG_FONT_CONTROLS=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_clipping_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_clipping COMMAND font_clipping_test)
    add_executable(font_hard_breaks_test tests/font_ltr_test.cpp)
    target_link_libraries(font_hard_breaks_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_hard_breaks_test PRIVATE MCOIMG_FONT_HARD_BREAKS=1 MCOIMG_FONT_CLIPPING=1 MCOIMG_FONT_CONTROLS=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_hard_breaks_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_hard_breaks COMMAND font_hard_breaks_test)
    add_executable(font_panels_test tests/font_ltr_test.cpp)
    target_link_libraries(font_panels_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_panels_test PRIVATE MCOIMG_FONT_PANELS=1 MCOIMG_FONT_HARD_BREAKS=1 MCOIMG_FONT_CLIPPING=1 MCOIMG_FONT_CONTROLS=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_panels_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_panels COMMAND font_panels_test)
    add_executable(font_profiles_test tests/font_ltr_test.cpp)
    target_link_libraries(font_profiles_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_profiles_test PRIVATE MCOIMG_FONT_PROFILES=1 MCOIMG_FONT_PANELS=1 MCOIMG_FONT_HARD_BREAKS=1 MCOIMG_FONT_CLIPPING=1 MCOIMG_FONT_CONTROLS=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_profiles_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_profiles COMMAND font_profiles_test)
    add_executable(font_transparency_test tests/font_transparency_test.cpp)
    target_link_libraries(font_transparency_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_transparency_test PRIVATE
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_TEXT_EDGES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-text-edges")
    if(MSVC)
      target_compile_options(font_transparency_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_transparency COMMAND font_transparency_test)
    add_executable(font_overlap_test tests/font_transparency_test.cpp)
    target_link_libraries(font_overlap_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_overlap_test PRIVATE MCOIMG_TEXT_OVERLAP=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_TEXT_EDGES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-text-edges")
    if(MSVC)
      target_compile_options(font_overlap_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_overlap COMMAND font_overlap_test)
    add_executable(font_text_edges_test tests/font_transparency_test.cpp)
    target_link_libraries(font_text_edges_test PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_text_edges_test PRIVATE MCOIMG_TEXT_EDGES=1
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_TEXT_EDGES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-text-edges")
    if(MSVC)
      target_compile_options(font_text_edges_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME font_text_edges COMMAND font_text_edges_test)
    add_executable(v4_text_render_test tests/v4_text_render_test.cpp)
    set(MCOIMG_COMPOSITION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-composition/cases.bin")
    if(NOT EXISTS "${MCOIMG_COMPOSITION_FILE}")
      message(FATAL_ERROR "Capture the composition baseline with export_mcoimg_shell_v4_composition_test.dart before native text integration")
    endif()
    file(SHA256 "${MCOIMG_COMPOSITION_FILE}" MCOIMG_COMPOSITION_HASH)
    if(NOT MCOIMG_COMPOSITION_HASH STREQUAL "af05f2ce0aa93914f319e493b8108a5a7410f572639f54ef3a0de7bb5eec6672")
      message(FATAL_ERROR "Composition corpus differs from the accepted unchanged-Dart baseline")
    endif()
    target_link_libraries(v4_text_render_test PRIVATE mcoimg_windows_rendering ole32)
    target_compile_definitions(v4_text_render_test PRIVATE
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_COMPOSITION_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-composition"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs"
      MCOIMG_TEXT_EDGES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-text-edges")
    if(MSVC)
      target_compile_options(v4_text_render_test PRIVATE /utf-8 /fp:strict)
    endif()
    add_test(NAME v4_text_render COMMAND v4_text_render_test)
    set(MCOIMG_EMOJI_FILE "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-emoji-desktop/cases.bin")
    if(EXISTS "${MCOIMG_EMOJI_FILE}")
      file(SHA256 "${MCOIMG_EMOJI_FILE}" MCOIMG_EMOJI_HASH)
      if(NOT MCOIMG_EMOJI_HASH STREQUAL "c829a66544b29609a2e893f1964a9601925154b2c787064afcc173b2f953d79a")
        message(FATAL_ERROR "Desktop emoji corpus differs from the accepted unchanged-Dart baseline")
      endif()
      add_executable(emoji_render_test tests/emoji_render_test.cpp)
      target_link_libraries(emoji_render_test PRIVATE mcoimg_windows_rendering)
      target_compile_definitions(emoji_render_test PRIVATE
        MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
        MCOIMG_EMOJI_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-emoji-desktop")
      add_test(NAME emoji_render COMMAND emoji_render_test)
    endif()
    set(MCOIMG_SCALED_FILE "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-scaled-desktop/cases.bin")
    if(EXISTS "${MCOIMG_SCALED_FILE}")
      file(SHA256 "${MCOIMG_SCALED_FILE}" MCOIMG_SCALED_HASH)
      if(NOT MCOIMG_SCALED_HASH STREQUAL "2ca079e713a4bee97d551d92e642b93d941ffad3e3149ae69cb9607bc49fc588")
        message(FATAL_ERROR "Scaled corpus differs from the accepted unchanged-Dart baseline")
      endif()
      add_executable(display_render_test tests/display_render_test.cpp)
      target_link_libraries(display_render_test PRIVATE mcoimg_windows_rendering)
      target_compile_definitions(display_render_test PRIVATE
        MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
        MCOIMG_SCALED_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-scaled-desktop")
      foreach(MCOIMG_SCALED_TEST thumbnail_provider_test preview_provider_test)
        target_compile_definitions(${MCOIMG_SCALED_TEST} PRIVATE MCOIMG_SCALED_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-scaled-desktop")
      endforeach()
      add_test(NAME display_render COMMAND display_render_test)
    endif()
    # Read-only diagnostic; a completed report is not a conformance pass.
    add_executable(font_pixel_audit tests/font_pixel_audit.cpp)
    target_link_libraries(font_pixel_audit PRIVATE mcoimg_windows_font mcoimg_decoder ole32)
    target_compile_definitions(font_pixel_audit PRIVATE
      MCOIMG_FONT_REFERENCE_FILE="${MCOIMG_FONT_REFERENCE_FILE}"
      MCOIMG_GLYPH_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/v4-glyphs")
    if(MSVC)
      target_compile_options(font_pixel_audit PRIVATE /utf-8 /fp:strict)
    endif()
    add_executable(istream_source_test tests/istream_source_test.cpp)
    target_link_libraries(istream_source_test PRIVATE mcoimg_windows_input)
    add_test(NAME istream_source COMMAND istream_source_test)
  endif()
endif()
# Release installation/update packaging follows registration test acceptance.
