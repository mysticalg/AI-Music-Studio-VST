cmake_minimum_required(VERSION 3.22)

project(AdvancedVSTi VERSION 0.4.10)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT DEFINED JUCE_DIR)
  message(FATAL_ERROR "Set -DJUCE_DIR=/path/to/JUCE")
endif()

add_subdirectory(${JUCE_DIR} JUCE)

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
aims_resolve_cache_dir(AIMS_PIANO_LIBRARY_DIR "SplendidGrandPiano")
aims_resolve_cache_dir(AIMS_OPEN_INSTRUMENT_SAMPLES_DIR "OpenInstrumentSamples")
set(AIMS_TR909_IMAGE "${AIMS_REPO_ROOT}/tr9092.jpg")
if(NOT EXISTS "${AIMS_TR909_IMAGE}" AND EXISTS "${AIMS_HOST_REPO_ROOT}/tr9092.jpg")
  set(AIMS_TR909_IMAGE "${AIMS_HOST_REPO_ROOT}/tr9092.jpg")
endif()
if(EXISTS "${AIMS_TR909_IMAGE}")
  list(APPEND AIMS_ASSET_SOURCES "${AIMS_TR909_IMAGE}")
  set(AIMS_HAS_TR909_IMAGE 1)
endif()
juce_add_binary_data(AIMusicStudioVirusAssets SOURCES ${AIMS_ASSET_SOURCES} Source/Hardware.png)

# Kits are built offline by RenderDrumMachines.py and concert_drums.py.
# Neither sample acquisition nor Python is required by the VST.
juce_add_binary_data(MutagenMachineAssets HEADER_NAME MutagenMachines.h
    NAMESPACE MutagenMachines SOURCES Source/DrumMachines.mtg Source/ConcertDrums.mtg)
set_target_properties(MutagenMachineAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
juce_add_binary_data(MutagenSessionAssets HEADER_NAME MutagenSessionBank.h
    NAMESPACE MutagenSessionBank SOURCES Source/SessionTones.mtg)
set_target_properties(MutagenSessionAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

option(AIMS_BUILD_SCREENSHOT_EXPORTERS "Build helper executables that render UI screenshots for the GitHub Pages catalog." OFF)

# Link a separate, self-contained set of recorded keys into each acoustic
# instrument. Targets without a recording set have no additional dependencies.
function(mutagen_recordings destination variant)
  set(bank "${CMAKE_CURRENT_SOURCE_DIR}/Source/Recitals/${variant}/Recital.mtg")
  if(EXISTS "${bank}")
    set(asset "${variant}Recitals")
    if(NOT TARGET ${asset})
      juce_add_binary_data(${asset} HEADER_NAME MutagenRecitals.h
          NAMESPACE MutagenRecitals SOURCES "${bank}")
      set_target_properties(${asset} PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
    endif()
    target_compile_definitions(${destination} PRIVATE MUTAGEN_RECORDED_VOICES=1)
    target_link_libraries(${destination} PRIVATE ${asset})
  endif()
endfunction()

function(add_ai_music_vst3 target_name product_name plugin_code flavor_code bundle_id)
  juce_add_plugin(${target_name}
      COMPANY_NAME "AI Music Studio"
      BUNDLE_ID ${bundle_id}
      IS_SYNTH TRUE
      NEEDS_MIDI_INPUT TRUE
      NEEDS_MIDI_OUTPUT FALSE
      IS_MIDI_EFFECT FALSE
      EDITOR_WANTS_KEYBOARD_FOCUS FALSE
      COPY_PLUGIN_AFTER_BUILD FALSE
      PLUGIN_MANUFACTURER_CODE AIms
      PLUGIN_CODE ${plugin_code}
      FORMATS VST3 Standalone
      PRODUCT_NAME "${product_name}")

  juce_generate_juce_header(${target_name})
  mutagen_recordings(${target_name} ${target_name})

  target_sources(${target_name}
      PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h)

  target_compile_definitions(${target_name}
    PRIVATE
      AIMS_INSTRUMENT_FLAVOR=${flavor_code}
      AIMS_HAS_TR909_IMAGE=${AIMS_HAS_TR909_IMAGE}
      AIMS_OPEN_INSTRUMENT_SAMPLES_PATH="${AIMS_OPEN_INSTRUMENT_SAMPLES_DIR}"
      AIMS_PIANO_LIBRARY_PATH="${AIMS_PIANO_LIBRARY_DIR}"
      AIMS_REPO_ROOT_PATH="${AIMS_REPO_ROOT}"
    PUBLIC
      JUCE_WEB_BROWSER=0
      JUCE_USE_CURL=0
      JUCE_VST3_CAN_REPLACE_VST2=0)

  target_link_libraries(${target_name}
      PRIVATE
        AIMusicStudioVirusAssets
        juce::juce_audio_utils
        juce::juce_dsp
      PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

  if(MSVC AND TARGET ${target_name}_Standalone)
    # MSVC emits a standalone-only false positive from JUCE sources for C4702.
    target_compile_options(${target_name}_Standalone PRIVATE /wd4702)
  endif()
endfunction()

function(add_ai_music_screenshot_exporter target_name product_name flavor_code)
  set(exporter_target "${target_name}ScreenshotExporter")

  juce_add_console_app(${exporter_target}
      PRODUCT_NAME "${product_name} Screenshot Exporter")

  juce_generate_juce_header(${exporter_target})
  mutagen_recordings(${exporter_target} ${target_name})

  target_sources(${exporter_target}
      PRIVATE
        tools/ScreenshotExporterMain.cpp
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h)

  target_compile_definitions(${exporter_target}
    PRIVATE
      AIMS_INSTRUMENT_FLAVOR=${flavor_code}
      AIMS_HAS_TR909_IMAGE=${AIMS_HAS_TR909_IMAGE}
      AIMS_OPEN_INSTRUMENT_SAMPLES_PATH="${AIMS_OPEN_INSTRUMENT_SAMPLES_DIR}"
      AIMS_PIANO_LIBRARY_PATH="${AIMS_PIANO_LIBRARY_DIR}"
      AIMS_REPO_ROOT_PATH="${AIMS_REPO_ROOT}"
      JucePlugin_Name="${product_name}"
      JUCE_WEB_BROWSER=0
      JUCE_USE_CURL=0)

  target_link_libraries(${exporter_target}
      PRIVATE
        AIMusicStudioVirusAssets
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_dsp
      PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
endfunction()

add_ai_music_vst3(VirusSynth "Virus Synth" AdvS 0 com.aimusicstudio.virussynth)
add_ai_music_vst3(AIDrumMachine "AI Drum Machine" ADrm 1 com.aimusicstudio.aidrummachine)
add_ai_music_vst3(AIBassSynth "AI Bass Synth" ABas 2 com.aimusicstudio.aibasssynth)
add_ai_music_vst3(AIStringSynth "AI String Synth" AStr 3 com.aimusicstudio.aistringsynth)
add_ai_music_vst3(AILeadSynth "AI Lead Synth" ALed 4 com.aimusicstudio.aileadsynth)
add_ai_music_vst3(AIPadSynth "AI Pad Synth" APad 5 com.aimusicstudio.aipadsynth)
add_ai_music_vst3(AIPluckSynth "AI Pluck Synth" APlk 6 com.aimusicstudio.aiplucksynth)
add_ai_music_vst3(AISampler "AI Sampler" ASmp 7 com.aimusicstudio.aisampler)
target_link_libraries(AISampler PRIVATE MutagenSessionAssets)
add_ai_music_vst3(AI808Machine "AI 808 Machine" A808 8 com.aimusicstudio.ai808machine)
add_ai_music_vst3(AITB303 "AI TB303" ATB3 9 com.aimusicstudio.aitb303)
add_ai_music_vst3(AIVEC1DrumPads "AI VEC1 Drum Pads" AVPD 10 com.aimusicstudio.aivec1drumpads)
target_link_libraries(AIVEC1DrumPads PRIVATE MutagenMachineAssets)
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

if(AIMS_BUILD_SCREENSHOT_EXPORTERS)
  add_ai_music_screenshot_exporter(VirusSynth "Virus Synth" 0)
  add_ai_music_screenshot_exporter(AIDrumMachine "AI Drum Machine" 1)
  add_ai_music_screenshot_exporter(AIBassSynth "AI Bass Synth" 2)
  add_ai_music_screenshot_exporter(AIStringSynth "AI String Synth" 3)
  add_ai_music_screenshot_exporter(AILeadSynth "AI Lead Synth" 4)
  add_ai_music_screenshot_exporter(AIPadSynth "AI Pad Synth" 5)
  add_ai_music_screenshot_exporter(AIPluckSynth "AI Pluck Synth" 6)
  add_ai_music_screenshot_exporter(AISampler "AI Sampler" 7)
  target_link_libraries(AISamplerScreenshotExporter PRIVATE MutagenSessionAssets)
  add_ai_music_screenshot_exporter(AI808Machine "AI 808 Machine" 8)
  add_ai_music_screenshot_exporter(AITB303 "AI TB303" 9)
  add_ai_music_screenshot_exporter(AIVEC1DrumPads "AI VEC1 Drum Pads" 10)
  target_link_libraries(AIVEC1DrumPadsScreenshotExporter PRIVATE MutagenMachineAssets)
  add_ai_music_screenshot_exporter(AIPiano "AI Piano" 11)
  add_ai_music_screenshot_exporter(AIStrings "AI Strings" 12)
  add_ai_music_screenshot_exporter(AIViolin "AI Violin" 13)
  add_ai_music_screenshot_exporter(AIFlute "AI Flute" 14)
  add_ai_music_screenshot_exporter(AISaxophone "AI Saxophone" 15)
  add_ai_music_screenshot_exporter(AIBassGuitar "AI Bass Guitar" 16)
  add_ai_music_screenshot_exporter(AIOrgan "AI Organ" 17)
  add_ai_music_screenshot_exporter(AIBrass "AI Brass" 18)
  add_ai_music_screenshot_exporter(AIMallets "AI Mallets" 19)
  add_ai_music_screenshot_exporter(AIChoir "AI Choir" 20)
  add_ai_music_screenshot_exporter(AIReeds "AI Reeds" 21)
  add_ai_music_screenshot_exporter(AIHarp "AI Harp" 22)
  add_ai_music_screenshot_exporter(AIElectricPiano "AI Electric Piano" 23)
  add_ai_music_screenshot_exporter(AIUprightBass "AI Upright Bass" 24)
endif()

if(EXISTS "${AIMS_VEC1_LIBRARY_DIR}")
  add_custom_command(TARGET AIVEC1DrumPads_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E echo "Bundling VEC1 sample library into AI VEC1 Drum Pads.vst3"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:AIVEC1DrumPads_VST3>/../../Resources"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:AIVEC1DrumPads_VST3>/../Resources/VEC1"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${AIMS_VEC1_LIBRARY_DIR}"
            "$<TARGET_FILE_DIR:AIVEC1DrumPads_VST3>/../Resources/VEC1"
    VERBATIM)
endif()

if(EXISTS "${AIMS_PIANO_LIBRARY_DIR}")
  add_custom_command(TARGET AIPiano_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E echo "Bundling Splendid Grand Piano into AI Piano.vst3"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:AIPiano_VST3>/../Resources/Piano"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${AIMS_PIANO_LIBRARY_DIR}"
            "$<TARGET_FILE_DIR:AIPiano_VST3>/../Resources/Piano"
    VERBATIM)
endif()
