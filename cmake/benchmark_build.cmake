# Writes OUT, the header that tells what was built: the version, the commit of the source tree (with
# "-dirty" where the tree has changes, "unknown" where git cannot say) and the configuration. Run at
# each build, and the file is left as it is when nothing has changed.
#   cmake -DSOURCE_DIR=... -DOUT=... -DVERSION=... -DCONFIG=... -P benchmark_build.cmake
set(commit "unknown")
find_program(GIT_PROGRAM git)
if(GIT_PROGRAM)
  # (git may otherwise rewrite the index as it looks, under whatever else is using the tree.)
  set(ENV{GIT_OPTIONAL_LOCKS} 0)
  execute_process(COMMAND ${GIT_PROGRAM} -C ${SOURCE_DIR} describe --always --dirty --abbrev=8 --exclude=*
                  OUTPUT_VARIABLE described OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE status)
  if(status EQUAL 0 AND described MATCHES "^[0-9a-f]+(-dirty)?$")
    set(commit "${described}")
  endif()
endif()
file(CONFIGURE OUTPUT ${OUT} CONTENT "// Written at each build by cmake/benchmark_build.cmake.
#pragma once
#define STARSPEED_BUILD_VERSION \"${VERSION}\"
#define STARSPEED_BUILD_COMMIT \"${commit}\"
#define STARSPEED_BUILD_CONFIG \"${CONFIG}\"
")
