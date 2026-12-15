# header only: the include directory makes <signalsmith-stretch.h> and <signalsmith-linear/*.h> visible to src/audio/fx/stretch.cpp
list(APPEND NUE_AUDIO_TP_INCLUDES "${CMAKE_CURRENT_LIST_DIR}")
