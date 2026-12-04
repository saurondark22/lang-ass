set(root "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/libexec/lang-ass/speech")
set(ENV{UV_PYTHON_INSTALL_DIR} "${root}/python")
set(ENV{UV_PYTHON_BIN_DIR} "${root}/bin")
set(ENV{UV_NO_CONFIG} 1)
find_program(UV uv REQUIRED)
execute_process(COMMAND "${UV}" python install 3.12.12 --no-bin --no-registry
    COMMAND_ERROR_IS_FATAL ANY)
# The interpreter is managed and relocatable; make the launcher relative for DESTDIR installs.
file(GLOB interpreters LIST_DIRECTORIES true "${root}/python/cpython-3.12.12-*")
list(LENGTH interpreters count)
if(NOT count EQUAL 1)
    message(FATAL_ERROR "Expected one app-private CPython 3.12.12 installation")
endif()
list(GET interpreters 0 python)
get_filename_component(directory "${python}" NAME)
file(REMOVE "${root}/bin/python3")
file(MAKE_DIRECTORY "${root}/bin")
file(CREATE_LINK "../python/${directory}/bin/python3" "${root}/bin/python3" SYMBOLIC)
execute_process(COMMAND "${UV}" pip install --python "${python}/bin/python3"
    --target "${python}/lib/python3.12/site-packages" --only-binary=:all: --no-deps
    certifi==2026.11.20 cffi==2.1.1 charset-normalizer==3.5.3 coloredlogs==15.0.1
    filelock==4.3.2 flatbuffers==25.12.19 fsspec==2026.9.0 hf-xet==1.8.0
    huggingface-hub==0.36.0 humanfriendly==10.0 idna==3.21 mpmath==1.3.0
    numpy==2.2.6 onnxruntime==1.23.2 packaging==26.4 protobuf==7.36.2 pycparser==3.12
    pyyaml==6.0.4 requests==2.34.2 soundfile==0.13.1 sympy==1.14.0 tokenizers==0.22.1
    tqdm==4.70.1 typing-extensions==4.16.0 urllib3==2.8.0
    COMMAND_ERROR_IS_FATAL ANY)
set(libra 1d390a8e0412b4879010c9432121821107363f60)
set(archive "${root}/libra.tar.gz")
file(DOWNLOAD "https://codeload.github.com/ekambrar100/Libra-TTS/tar.gz/${libra}" "${archive}"
    TLS_VERIFY ON STATUS downloaded)
list(GET downloaded 0 code)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "Could not download pinned Libra source")
endif()
file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${root}")
file(COPY "${root}/Libra-TTS-${libra}/libra_tts" DESTINATION "${python}/lib/python3.12/site-packages")
file(MAKE_DIRECTORY "${root}/licenses")
configure_file("${root}/Libra-TTS-${libra}/LICENSE" "${root}/licenses/Libra-TTS-LICENSE" COPYONLY)
file(REMOVE_RECURSE "${root}/Libra-TTS-${libra}" "${archive}")
