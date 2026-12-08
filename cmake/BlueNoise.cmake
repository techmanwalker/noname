# Build-time blue noise texture factory.
#
#   include(BlueNoise)
#   set(BLUE_NOISE_TEXTURES_DIRECTORY
#       "${CMAKE_CURRENT_BINARY_DIR}/assets/textures/bluenoise")
#   blue_noise_texture(<name>
#       [SIZE <n>]                    # default 64
#       [GENERATION_FORMAT <format>]  # gray8 (default), gray16, gray16f,
#                                     # gray32f
#       [EXPORT_FORMAT <format>]      # rgba8 (default), rgba16, rgba16f,
#                                     # rgba32f
#       [SEED <96 hex digits>]        # default: random 384 bit, see below
#       [OUTPUT_DIRECTORY <dir>]      # default: BLUE_NOISE_TEXTURES_DIRECTORY
#       [EMBED_IN <target>])          # qt_add_resources into <target>,
#                                     # prefix /bluenoise
#
# Output: <OUTPUT_DIRECTORY>/<name>.png (rgba8, rgba16) or .ktx (rgba16f,
# rgba32f). With EMBED_IN it is reachable as qrc:/bluenoise/<name>.<ext>.
# Also sets <name>_BLUE_NOISE_FILE.
#
# Seed: a random one is drawn on the first configure and kept in the cache
# variable BLUE_NOISE_SEED_<name>, so reconfiguring does not change the
# texture. To reproduce a build, pass -DBLUE_NOISE_SEED_<name>=<seed>. An
# explicit SEED argument wins over the cache. With EMBED_IN, the seed is
# readable from the final binary:
#
#   strings <binary> | grep noname-bluenoise

find_package(CLI11 REQUIRED)

set(_BN_TOOL_DIR "${CMAKE_CURRENT_LIST_DIR}/../src/buildtime/bluenoise")

if(NOT TARGET bluenoise_gen)
    add_executable(bluenoise_gen "${_BN_TOOL_DIR}/main.cpp")
    target_include_directories(bluenoise_gen PRIVATE "${_BN_TOOL_DIR}")
    target_link_libraries(bluenoise_gen PRIVATE CLI11::CLI11)
    set_target_properties(bluenoise_gen PROPERTIES AUTOMOC OFF)

    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        # keep generation fast in Debug builds too
        target_compile_options(bluenoise_gen
            PRIVATE $<$<CONFIG:Debug>:-O2>)
    endif()
endif()

if(NOT DEFINED BLUE_NOISE_TEXTURES_DIRECTORY)
    set(BLUE_NOISE_TEXTURES_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/assets/textures/bluenoise")
endif()


# Seed used when the caller did not pass one: the cache entry if there is one
# (this is what -DBLUE_NOISE_SEED_<name>=... sets), otherwise a fresh random
# one, which is then cached so that reconfiguring keeps the same texture.
function(_bn_default_seed name out_var)
    set(cache_var BLUE_NOISE_SEED_${name})

    if(NOT "${${cache_var}}" STREQUAL "")
        set(seed "${${cache_var}}")
    else()
        if(EXISTS /dev/urandom)
            file(READ /dev/urandom seed HEX LIMIT 48)
        else()
            string(RANDOM LENGTH 96 ALPHABET 0123456789abcdef seed)
        endif()

        string(CONCAT description
            "Blue noise seed of '${name}' (96 hex digits), "
            "see blue_noise_texture()")
        set(${cache_var} "${seed}" CACHE STRING "${description}")
    endif()

    set(${out_var} "${seed}" PARENT_SCOPE)
endfunction()


# add_custom_command only reruns on timestamps. Keeping every parameter in a
# file that is rewritten only when its content changes makes them dependencies.
function(_bn_write_if_changed path content)
    set(current "")
    if(EXISTS "${path}")
        file(READ "${path}" current)
    endif()

    if(NOT "${current}" STREQUAL "${content}")
        get_filename_component(directory "${path}" DIRECTORY)
        file(MAKE_DIRECTORY "${directory}")
        file(WRITE "${path}" "${content}")
    endif()
endfunction()


function(blue_noise_texture name)
    cmake_parse_arguments(PARSE_ARGV 1 BN ""
        "SIZE;GENERATION_FORMAT;EXPORT_FORMAT;SEED;OUTPUT_DIRECTORY;EMBED_IN"
        "")

    set(who "blue_noise_texture(${name})")

    if(BN_UNPARSED_ARGUMENTS OR BN_KEYWORDS_MISSING_VALUES)
        message(FATAL_ERROR "${who}: bad arguments: "
            "${BN_UNPARSED_ARGUMENTS} ${BN_KEYWORDS_MISSING_VALUES}")
    endif()
    if(NOT name MATCHES "^[A-Za-z0-9_-]+$")
        message(FATAL_ERROR "${who}: invalid name")
    endif()

    # --- size -------------------------------------------------------------

    if(NOT DEFINED BN_SIZE)
        set(BN_SIZE 64)
    endif()
    if(NOT BN_SIZE MATCHES "^[0-9]+$" OR BN_SIZE LESS 8 OR BN_SIZE GREATER 1024)
        message(FATAL_ERROR "${who}: SIZE must be an integer in [8, 1024]")
    endif()

    # --- formats ----------------------------------------------------------

    set(generation_formats gray8 gray16 gray16f gray32f)
    if(NOT DEFINED BN_GENERATION_FORMAT)
        set(BN_GENERATION_FORMAT gray8)
    endif()
    string(TOLOWER "${BN_GENERATION_FORMAT}" BN_GENERATION_FORMAT)
    if(NOT BN_GENERATION_FORMAT IN_LIST generation_formats)
        list(JOIN generation_formats ", " choices)
        message(FATAL_ERROR
            "${who}: GENERATION_FORMAT must be one of: ${choices}")
    endif()

    # The container follows from the export format
    set(png_formats rgba8 rgba16)
    set(ktx_formats rgba16f rgba32f)
    if(NOT DEFINED BN_EXPORT_FORMAT)
        set(BN_EXPORT_FORMAT rgba8)
    endif()
    string(TOLOWER "${BN_EXPORT_FORMAT}" BN_EXPORT_FORMAT)
    if(BN_EXPORT_FORMAT IN_LIST png_formats)
        set(extension png)
    elseif(BN_EXPORT_FORMAT IN_LIST ktx_formats)
        set(extension ktx)
    else()
        list(JOIN png_formats ", " choices)
        list(JOIN ktx_formats ", " ktx_choices)
        message(FATAL_ERROR
            "${who}: EXPORT_FORMAT must be one of: ${choices}, ${ktx_choices}")
    endif()

    # --- output location --------------------------------------------------

    if(NOT DEFINED BN_OUTPUT_DIRECTORY)
        set(BN_OUTPUT_DIRECTORY "${BLUE_NOISE_TEXTURES_DIRECTORY}")
    endif()
    string(FIND "${BN_OUTPUT_DIRECTORY}/" "${CMAKE_BINARY_DIR}/" in_build_tree)
    if(NOT in_build_tree EQUAL 0)
        message(FATAL_ERROR "${who}: OUTPUT_DIRECTORY must be inside the "
            "build tree (${CMAKE_BINARY_DIR}), got '${BN_OUTPUT_DIRECTORY}'")
    endif()

    # --- seed -------------------------------------------------------------

    # explicit argument > cache (-DBLUE_NOISE_SEED_<name>=...) > random
    if(DEFINED BN_SEED)
        set(seed "${BN_SEED}")
    else()
        _bn_default_seed(${name} seed)
    endif()

    string(TOLOWER "${seed}" seed)
    string(LENGTH "${seed}" seed_length)
    if(NOT seed_length EQUAL 96 OR seed MATCHES "[^0-9a-f]")
        message(FATAL_ERROR "${who}: the seed must be exactly 96 hex digits "
            "(384 bit), got '${seed}'")
    endif()

    message(STATUS "Blue noise '${name}': ${BN_SIZE}x${BN_SIZE} "
        "${BN_GENERATION_FORMAT}->${BN_EXPORT_FORMAT}, seed ${seed}")

    # --- generation -------------------------------------------------------

    set(output_file "${BN_OUTPUT_DIRECTORY}/${name}.${extension}")
    set(params_file "${BN_OUTPUT_DIRECTORY}/${name}.params")
    set(generator_args
        --name "${name}"
        --size ${BN_SIZE}
        --generation-format ${BN_GENERATION_FORMAT}
        --export-format ${BN_EXPORT_FORMAT}
        --seed ${seed}
    )

    _bn_write_if_changed("${params_file}" "${generator_args}\n")

    add_custom_command(
        OUTPUT "${output_file}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${BN_OUTPUT_DIRECTORY}"
        COMMAND bluenoise_gen ${generator_args} --output "${output_file}"
        DEPENDS bluenoise_gen "${params_file}"
        COMMENT "Generating blue noise texture ${name}.${extension}"
        VERBATIM
    )

    # --- embedding --------------------------------------------------------

    if(BN_EMBED_IN)
        # -no-compress keeps the seed line greppable with `strings` in the
        # binary
        qt_add_resources(${BN_EMBED_IN} "bluenoise_${name}"
            PREFIX "/bluenoise"
            BASE "${BN_OUTPUT_DIRECTORY}"
            OPTIONS -no-compress
            FILES "${output_file}"
        )
    else()
        add_custom_target(${name}_bluenoise ALL DEPENDS "${output_file}")
    endif()

    set(${name}_BLUE_NOISE_FILE "${output_file}" PARENT_SCOPE)
endfunction()
