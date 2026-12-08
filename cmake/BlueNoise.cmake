# Build-time blue noise texture factory.
#
#   include(BlueNoise)
#   set(BLUE_NOISE_TEXTURES_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/assets/textures/bluenoise")
#   blue_noise_texture(<name>
#       [SIZE <n>]                    # default 64
#       [GENERATION_FORMAT <format>]  # gray8 (default) | gray16 | gray16f | gray32f
#       [EXPORT_FORMAT <format>]      # rgba8 (default) | rgba16 | rgba16f | rgba32f
#       [SEED <96 hex digits>]        # default: random 384 bit, see below
#       [OUTPUT_DIRECTORY <dir>]      # default: ${BLUE_NOISE_TEXTURES_DIRECTORY}
#       [EMBED_IN <target>])          # qt_add_resources into <target>, prefix /bluenoise
#
# Output: <OUTPUT_DIRECTORY>/<name>.png (rgba8, rgba16) or .ktx (rgba16f, rgba32f); with
# EMBED_IN it is reachable as qrc:/bluenoise/<name>.<ext>. Also sets <name>_BLUE_NOISE_FILE.
#
# Seed: a random one is drawn on the first configure and kept in the cache variable
# BLUE_NOISE_SEED_<name>, so reconfiguring does not change the texture. To reproduce a
# build, pass -DBLUE_NOISE_SEED_<name>=<seed>. With EMBED_IN, the seed is readable from
# the final binary: strings <binary> | grep bluenoisetexture

find_package(CLI11 REQUIRED)

if(NOT TARGET bluenoise_gen)
    add_executable(bluenoise_gen "${CMAKE_CURRENT_LIST_DIR}/../src/buildtime/bluenoise/main.cpp")
    target_link_libraries(bluenoise_gen PRIVATE CLI11::CLI11)
    target_include_directories(bluenoise_gen PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/buildtime/bluenoise")
    set_target_properties(bluenoise_gen PROPERTIES AUTOMOC OFF)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        # the generator is O(n^3): keep it fast in Debug builds too
        target_compile_options(bluenoise_gen PRIVATE $<$<CONFIG:Debug>:-O2>)
    endif()
endif()

if(NOT DEFINED BLUE_NOISE_TEXTURES_DIRECTORY)
    set(BLUE_NOISE_TEXTURES_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/assets/textures/bluenoise")
endif()

function(blue_noise_texture name)
    cmake_parse_arguments(PARSE_ARGV 1 BN ""
        "SIZE;GENERATION_FORMAT;EXPORT_FORMAT;SEED;OUTPUT_DIRECTORY;EMBED_IN" "")

    if(BN_UNPARSED_ARGUMENTS OR BN_KEYWORDS_MISSING_VALUES)
        message(FATAL_ERROR "blue_noise_texture(${name}): bad arguments: ${BN_UNPARSED_ARGUMENTS} ${BN_KEYWORDS_MISSING_VALUES}")
    endif()
    if(NOT name MATCHES "^[A-Za-z0-9_-]+$")
        message(FATAL_ERROR "blue_noise_texture: invalid name '${name}'")
    endif()

    if(NOT DEFINED BN_SIZE)
        set(BN_SIZE 64)
    endif()
    if(NOT BN_SIZE MATCHES "^[0-9]+$" OR BN_SIZE LESS 8 OR BN_SIZE GREATER 1024)
        message(FATAL_ERROR "blue_noise_texture(${name}): SIZE must be an integer in [8, 1024]")
    endif()
    if(BN_SIZE GREATER 512)
        message(WARNING "blue_noise_texture(${name}): SIZE ${BN_SIZE} is slow to generate (O(n^3), ~5 s at 512)")
    endif()

    if(NOT DEFINED BN_GENERATION_FORMAT)
        set(BN_GENERATION_FORMAT gray8)
    endif()
    string(TOLOWER "${BN_GENERATION_FORMAT}" BN_GENERATION_FORMAT)
    set(_generationFormats gray8 gray16 gray16f gray32f)
    if(NOT BN_GENERATION_FORMAT IN_LIST _generationFormats)
        message(FATAL_ERROR "blue_noise_texture(${name}): GENERATION_FORMAT must be gray8, gray16, gray16f or gray32f")
    endif()

    if(NOT DEFINED BN_EXPORT_FORMAT)
        set(BN_EXPORT_FORMAT rgba8)
    endif()
    string(TOLOWER "${BN_EXPORT_FORMAT}" BN_EXPORT_FORMAT)
    if(BN_EXPORT_FORMAT STREQUAL "rgba8" OR BN_EXPORT_FORMAT STREQUAL "rgba16")
        set(_ext png)
    elseif(BN_EXPORT_FORMAT STREQUAL "rgba16f" OR BN_EXPORT_FORMAT STREQUAL "rgba32f")
        set(_ext ktx)
    else()
        message(FATAL_ERROR "blue_noise_texture(${name}): EXPORT_FORMAT must be rgba8, rgba16, rgba16f or rgba32f")
    endif()

    if(NOT DEFINED BN_OUTPUT_DIRECTORY)
        set(BN_OUTPUT_DIRECTORY "${BLUE_NOISE_TEXTURES_DIRECTORY}")
    endif()
    string(FIND "${BN_OUTPUT_DIRECTORY}/" "${CMAKE_BINARY_DIR}/" _inBuildTree)
    if(NOT _inBuildTree EQUAL 0)
        message(FATAL_ERROR "blue_noise_texture(${name}): OUTPUT_DIRECTORY must be inside the build tree (${CMAKE_BINARY_DIR}), got '${BN_OUTPUT_DIRECTORY}'")
    endif()

    # Seed: explicit argument > cache (-DBLUE_NOISE_SEED_<name>=...) > fresh random, then cached
    set(_seedVar BLUE_NOISE_SEED_${name})
    if(DEFINED BN_SEED)
        set(_seed "${BN_SEED}")
    elseif(NOT "${${_seedVar}}" STREQUAL "")
        set(_seed "${${_seedVar}}")
    else()
        if(EXISTS /dev/urandom)
            file(READ /dev/urandom _seed HEX LIMIT 48)
        else()
            string(RANDOM LENGTH 96 ALPHABET 0123456789abcdef _seed)
        endif()
        set(${_seedVar} "${_seed}" CACHE STRING "Blue noise seed of '${name}' (96 hex digits), see blue_noise_texture()")
    endif()
    string(TOLOWER "${_seed}" _seed)
    string(LENGTH "${_seed}" _seedLength)
    if(NOT _seedLength EQUAL 96 OR _seed MATCHES "[^0-9a-f]")
        message(FATAL_ERROR "blue_noise_texture(${name}): the seed must be exactly 96 hex digits (384 bit), got '${_seed}'")
    endif()
    message(STATUS "Blue noise '${name}': ${BN_SIZE}x${BN_SIZE} ${BN_GENERATION_FORMAT}->${BN_EXPORT_FORMAT}, seed ${_seed}")

    set(_out "${BN_OUTPUT_DIRECTORY}/${name}.${_ext}")
    set(_args --name "${name}" --size ${BN_SIZE}
        --generation-format ${BN_GENERATION_FORMAT} --export-format ${BN_EXPORT_FORMAT}
        --seed ${_seed})

    # add_custom_command only reruns on timestamps; this stamp makes every parameter a dependency
    set(_stamp "${BN_OUTPUT_DIRECTORY}/${name}.params")
    set(_stampContent "${_args}\n")
    if(EXISTS "${_stamp}")
        file(READ "${_stamp}" _stampOld)
    endif()
    if(NOT "${_stampOld}" STREQUAL "${_stampContent}")
        file(MAKE_DIRECTORY "${BN_OUTPUT_DIRECTORY}")
        file(WRITE "${_stamp}" "${_stampContent}")
    endif()

    add_custom_command(
        OUTPUT "${_out}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${BN_OUTPUT_DIRECTORY}"
        COMMAND bluenoise_gen ${_args} --output "${_out}"
        DEPENDS bluenoise_gen "${_stamp}"
        COMMENT "Generating blue noise texture ${name}.${_ext}"
        VERBATIM
    )

    if(BN_EMBED_IN)
        # -no-compress: keeps the seed line greppable with `strings` in the binary
        qt_add_resources(${BN_EMBED_IN} "bluenoise_${name}"
            PREFIX "/bluenoise"
            BASE "${BN_OUTPUT_DIRECTORY}"
            OPTIONS -no-compress
            FILES "${_out}"
        )
    else()
        add_custom_target(${name}_bluenoise ALL DEPENDS "${_out}")
    endif()

    set(${name}_BLUE_NOISE_FILE "${_out}" PARENT_SCOPE)
endfunction()
