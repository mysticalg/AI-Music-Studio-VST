cmake_minimum_required(VERSION 3.22)

project(AdvancedVSTi VERSION 0.4.14)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The published pack and the Studio versions share plug-in IDs but have
# different parameter layouts. Build only one set per output directory.
option(AIMS_CLASSIC_PACK "Build the original catalog instruments and FX" OFF)
option(AIMS_BUILD_SCREENSHOT_EXPORTERS "Build UI screenshot exporters" OFF)
option(AIMS_BUILD_STANDALONE "Build standalone apps alongside VST3 modules" ON)
set(AIMS_FORMATS VST3)
if(AIMS_BUILD_STANDALONE)
  list(APPEND AIMS_FORMATS Standalone)
endif()

if(NOT DEFINED JUCE_DIR)
  message(FATAL_ERROR "Set -DJUCE_DIR=/path/to/JUCE")
endif()

add_subdirectory("${JUCE_DIR}" JUCE)

set(AIMS_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
get_filename_component(AIMS_REPO_ROOT "${AIMS_REPO_ROOT}" ABSOLUTE)
set(AIMS_HOST_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
get_filename_component(AIMS_HOST_REPO_ROOT "${AIMS_HOST_REPO_ROOT}" ABSOLUTE)
set(AIMS_REPO_PARENT "${AIMS_REPO_ROOT}/..")
get_filename_component(AIMS_REPO_PARENT "${AIMS_REPO_PARENT}" ABSOLUTE)

function(aims_resolve_cache_dir out_var folder_name)
  set(resolved_dir "")

  foreach(candidate
      "${AIMS_REPO_ROOT}/.cache/${folder_name}"
      "${AIMS_HOST_REPO_ROOT}/.cache/${folder_name}")
    if(EXISTS "${candidate}")
      set(resolved_dir "${candidate}")
      break()
    endif()
  endforeach()

  if(NOT resolved_dir)
    file(GLOB aims_repo_siblings LIST_DIRECTORIES true "${AIMS_REPO_PARENT}/*")
    foreach(sibling_dir ${aims_repo_siblings})
      if(EXISTS "${sibling_dir}/.cache/${folder_name}")
        set(resolved_dir "${sibling_dir}/.cache/${folder_name}")
        break()
      endif()
    endforeach()
  endif()

  set(${out_var} "${resolved_dir}" PARENT_SCOPE)
endfunction()

set(AIMS_BINARY_DATA_PLACEHOLDER "${CMAKE_CURRENT_SOURCE_DIR}/Source/BinaryDataPlaceholder.txt")
set(AIMS_ASSET_SOURCES "${AIMS_BINARY_DATA_PLACEHOLDER}")
set(AIMS_HAS_TR909_IMAGE 0)
set(AIMS_VEC1_LIBRARY_DIR "" CACHE PATH "Optional local pad library for private builds")
set(AIMS_PIANO_LIBRARY_DIR "" CACHE PATH "Optional Splendid Grand Piano library")
set(AIMS_OPEN_INSTRUMENT_SAMPLES_DIR "" CACHE PATH "Optional OpenInstrumentSamples library")
function(aims_resolve_library kind folder)
  set(resolved "${AIMS_${kind}_LIBRARY_DIR}")
  if(NOT resolved)
    aims_resolve_cache_dir(resolved "${folder}")
  endif()
  set(AIMS_${kind}_EFFECTIVE_LIBRARY_DIR "${resolved}" CACHE INTERNAL "Resolved ${folder} library" FORCE)
endfunction()
aims_resolve_library(PIANO SplendidGrandPiano)
aims_resolve_library(OPEN_INSTRUMENT_SAMPLES OpenInstrumentSamples)
# A personal pad library is an explicit opt-in, even if a cache is present.
set(AIMS_VEC1_EFFECTIVE_LIBRARY_DIR "${AIMS_VEC1_LIBRARY_DIR}" CACHE INTERNAL "Selected private pad library" FORCE)

set(AIMS_TR909_IMAGE "${AIMS_REPO_ROOT}/tr9092.jpg")
if(NOT EXISTS "${AIMS_TR909_IMAGE}" AND EXISTS "${AIMS_HOST_REPO_ROOT}/tr9092.jpg")
  set(AIMS_TR909_IMAGE "${AIMS_HOST_REPO_ROOT}/tr9092.jpg")
endif()
if(EXISTS "${AIMS_TR909_IMAGE}")
  list(APPEND AIMS_ASSET_SOURCES "${AIMS_TR909_IMAGE}")
  set(AIMS_HAS_TR909_IMAGE 1)
endif()
if(AIMS_CLASSIC_PACK)
  set(AIMS_SOURCE_DIR Source/Classic)
  set(AIMS_EXPORTER Source/Classic/ScreenshotExporterMain.cpp)
else()
  set(AIMS_SOURCE_DIR Source)
  set(AIMS_EXPORTER tools/ScreenshotExporterMain.cpp)
  list(APPEND AIMS_ASSET_SOURCES Source/Hardware.png)
  # Kits are built offline by RenderDrumMachines.py and concert_drums.py.
  # Neither sample acquisition nor Python is required by the VST.
  juce_add_binary_data(MutagenMachineAssets HEADER_NAME MutagenMachines.h
      NAMESPACE MutagenMachines SOURCES Source/DrumMachines.mtg Source/ConcertDrums.mtg)
  set_target_properties(MutagenMachineAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
  juce_add_binary_data(MutagenSessionAssets HEADER_NAME MutagenSessionBank.h
      NAMESPACE MutagenSessionBank SOURCES Source/SessionTones.mtg)
  set_target_properties(MutagenSessionAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
endif()
juce_add_binary_data(AIMusicStudioVirusAssets SOURCES ${AIMS_ASSET_SOURCES})
set_target_properties(AIMusicStudioVirusAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# Link a separate, self-contained set of recorded keys into each acoustic
# instrument. Targets without a recording set have no additional dependencies.
function(mutagen_recordings destination variant)
  set(bank "${CMAKE_CURRENT_SOURCE_DIR}/Source/Recitals/${variant}/Recital.mtg")
  if(EXISTS "${bank}")
    set(asset "${variant}Recitals")
    if(NOT TARGET ${asset})
      set(recordings "${bank}")
      if("${variant}" STREQUAL "AIStrings")
        foreach(section IN ITEMS Violins Violas Cellos)
          list(APPEND recordings "${CMAKE_CURRENT_SOURCE_DIR}/Source/Recitals/AIStrings/${section}.mtg")
        endforeach()
      elseif("${variant}" STREQUAL "AIViolin")
        list(APPEND recordings "${CMAKE_CURRENT_SOURCE_DIR}/Source/Recitals/AIViolin/Soloist.mtg")
      endif()
      juce_add_binary_data(${asset} HEADER_NAME MutagenRecitals.h
          NAMESPACE MutagenRecitals SOURCES ${recordings})
      set_target_properties(${asset} PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
    endif()
    target_compile_definitions(${destination} PRIVATE MUTAGEN_RECORDED_VOICES=1)
    target_link_libraries(${destination} PRIVATE ${asset})
  endif()
endfunction()

function(aims_configure_processor target_name instrument flavor_code)
  target_sources(${target_name} PRIVATE
      ${AIMS_SOURCE_DIR}/PluginProcessor.cpp
      ${AIMS_SOURCE_DIR}/PluginProcessor.h
      ${AIMS_SOURCE_DIR}/PluginEditor.cpp
      ${AIMS_SOURCE_DIR}/PluginEditor.h)
  target_compile_definitions(${target_name} PRIVATE
      AIMS_INSTRUMENT_FLAVOR=${flavor_code}
      AIMS_HAS_TR909_IMAGE=${AIMS_HAS_TR909_IMAGE}
      AIMS_OPEN_INSTRUMENT_SAMPLES_PATH="${AIMS_OPEN_INSTRUMENT_SAMPLES_EFFECTIVE_LIBRARY_DIR}"
      AIMS_PIANO_LIBRARY_PATH="${AIMS_PIANO_EFFECTIVE_LIBRARY_DIR}"
      AIMS_REPO_ROOT_PATH="${AIMS_REPO_ROOT}"
    PUBLIC
      JUCE_WEB_BROWSER=0
      JUCE_USE_CURL=0
      JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(${target_name}
      PRIVATE AIMusicStudioVirusAssets juce::juce_audio_utils juce::juce_dsp
      PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
             juce::juce_recommended_warning_flags)
  if(AIMS_CLASSIC_PACK)
    target_compile_definitions(${target_name} PRIVATE AIMS_VEC1_LIBRARY_PATH="${AIMS_VEC1_EFFECTIVE_LIBRARY_DIR}")
  else()
    mutagen_recordings(${target_name} ${instrument})
    if(instrument STREQUAL "AISampler")
      target_link_libraries(${target_name} PRIVATE MutagenSessionAssets)
    elseif(instrument STREQUAL "AIVEC1DrumPads")
      target_link_libraries(${target_name} PRIVATE MutagenMachineAssets)
    endif()
  endif()
endfunction()

# JUCE 8.0.15 registers only the icon as a dependency of the Windows
# resource. Reuse of a Visual Studio build tree after a version bump would
# otherwise leave Explorer and the installer reporting the previous version.
function(mutagen_resource_version target)
    if(NOT WIN32 OR NOT TARGET ${target}_rc_lib)
        return()
    endif()
    get_target_property(mutagen_code_dir ${target} JUCE_GENERATED_SOURCES_DIRECTORY)
    get_target_property(mutagen_info_file ${target} JUCE_INFO_FILE)
    add_custom_command(
        OUTPUT "${mutagen_code_dir}/${target}_resources.rc"
        APPEND DEPENDS "${mutagen_info_file}"
    )
endfunction()

function(aims_plugin target_name product_name plugin_code flavor_code bundle_id synth)
  juce_add_plugin(${target_name}
      COMPANY_NAME "AI Music Studio"
      BUNDLE_ID ${bundle_id}
      IS_SYNTH ${synth}
      NEEDS_MIDI_INPUT ${synth}
      NEEDS_MIDI_OUTPUT FALSE
      IS_MIDI_EFFECT FALSE
      EDITOR_WANTS_KEYBOARD_FOCUS FALSE
      COPY_PLUGIN_AFTER_BUILD FALSE
      PLUGIN_MANUFACTURER_CODE AIms
      PLUGIN_CODE ${plugin_code}
      FORMATS ${AIMS_FORMATS}
      PRODUCT_NAME "${product_name}")

  mutagen_resource_version(${target_name})
  juce_generate_juce_header(${target_name})
  aims_configure_processor(${target_name} ${target_name} ${flavor_code})
  if(MSVC AND TARGET ${target_name}_Standalone)
    target_compile_options(${target_name}_Standalone PRIVATE /wd4702)
  endif()

  if(AIMS_BUILD_SCREENSHOT_EXPORTERS AND synth)
    set(exporter "${target_name}ScreenshotExporter")
    juce_add_console_app(${exporter} PRODUCT_NAME "${product_name} Screenshot Exporter")
    mutagen_resource_version(${exporter})
    juce_generate_juce_header(${exporter})
    target_sources(${exporter} PRIVATE ${AIMS_EXPORTER})
    target_compile_definitions(${exporter} PRIVATE JucePlugin_Name="${product_name}")
    target_link_libraries(${exporter} PRIVATE juce::juce_audio_processors)
    aims_configure_processor(${exporter} ${target_name} ${flavor_code})
  endif()
endfunction()

function(add_ai_music_vst3 target_name product_name plugin_code flavor_code bundle_id)
  aims_plugin(${target_name} "${product_name}" ${plugin_code} ${flavor_code} ${bundle_id} TRUE)
endfunction()

if(AIMS_CLASSIC_PACK)
  include(cmake/ClassicPack.cmake)
else()
# Mutagen's host and installer tools read these declarations to build the roster.
add_ai_music_vst3(VirusSynth "Virus Synth" AdvS 0 com.aimusicstudio.virussynth)
add_ai_music_vst3(AIDrumMachine "AI Drum Machine" ADrm 1 com.aimusicstudio.aidrummachine)
add_ai_music_vst3(AIBassSynth "AI Bass Synth" ABas 2 com.aimusicstudio.aibasssynth)
add_ai_music_vst3(AIStringSynth "AI String Synth" AStr 3 com.aimusicstudio.aistringsynth)
add_ai_music_vst3(AILeadSynth "AI Lead Synth" ALed 4 com.aimusicstudio.aileadsynth)
add_ai_music_vst3(AIPadSynth "AI Pad Synth" APad 5 com.aimusicstudio.aipadsynth)
add_ai_music_vst3(AIPluckSynth "AI Pluck Synth" APlk 6 com.aimusicstudio.aiplucksynth)
add_ai_music_vst3(AISampler "AI Sampler" ASmp 7 com.aimusicstudio.aisampler)
add_ai_music_vst3(AI808Machine "AI 808 Machine" A808 8 com.aimusicstudio.ai808machine)
add_ai_music_vst3(AITB303 "AI TB303" ATB3 9 com.aimusicstudio.aitb303)
add_ai_music_vst3(AIVEC1DrumPads "AI VEC1 Drum Pads" AVPD 10 com.aimusicstudio.aivec1drumpads)
add_ai_music_vst3(AIPiano "AI Piano" AIPn 11 com.aimusicstudio.aipiano)
add_ai_music_vst3(AIStrings "AI Strings" AISe 12 com.aimusicstudio.aistrings)
add_ai_music_vst3(AIViolin "AI Violin" AIVl 13 com.aimusicstudio.aiviolin)
add_ai_music_vst3(AIFlute "AI Flute" AIFt 14 com.aimusicstudio.aiflute)
add_ai_music_vst3(AISaxophone "AI Saxophone" AISx 15 com.aimusicstudio.aisaxophone)
add_ai_music_vst3(AIBassGuitar "AI Bass Guitar" AIBG 16 com.aimusicstudio.aibassguitar)
add_ai_music_vst3(AIOrgan "AI Organ" AIOr 17 com.aimusicstudio.aiorgan)
add_ai_music_vst3(AIBrass "AI Brass" AIBr 18 com.aimusicstudio.aibrass)
add_ai_music_vst3(AIMallets "AI Mallets" AIMl 19 com.aimusicstudio.aimallets)
add_ai_music_vst3(AIChoir "AI Choir" AICh 20 com.aimusicstudio.aichoir)
add_ai_music_vst3(AIReeds "AI Reeds" AIRd 21 com.aimusicstudio.aireeds)
add_ai_music_vst3(AIHarp "AI Harp" AIHp 22 com.aimusicstudio.aiharp)
add_ai_music_vst3(AIElectricPiano "AI Electric Piano" AIEp 23 com.aimusicstudio.aielectricpiano)
add_ai_music_vst3(AIUprightBass "AI Upright Bass" AIUb 24 com.aimusicstudio.aiuprightbass)
endif()

if(EXISTS "${AIMS_VEC1_LIBRARY_DIR}")
  add_custom_command(TARGET AIVEC1DrumPads_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E echo "Bundling VEC1 sample library into AI VEC1 Drum Pads.vst3"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:AIVEC1DrumPads_VST3>/../Resources/VEC1"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${AIMS_VEC1_LIBRARY_DIR}"
            "$<TARGET_FILE_DIR:AIVEC1DrumPads_VST3>/../Resources/VEC1"
    VERBATIM)
endif()

if(EXISTS "${AIMS_PIANO_EFFECTIVE_LIBRARY_DIR}")
  add_custom_command(TARGET AIPiano_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E echo "Bundling Splendid Grand Piano into AI Piano.vst3"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:AIPiano_VST3>/../Resources/Piano"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${AIMS_PIANO_EFFECTIVE_LIBRARY_DIR}"
            "$<TARGET_FILE_DIR:AIPiano_VST3>/../Resources/Piano"
    VERBATIM)
endif()
